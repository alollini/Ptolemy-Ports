/* SPDX-License-Identifier: GPL-2.0-or-later */
/* aba.c: two threads take and put back the elements of one list, by lwarx and stwcx., as Tiger's kernel does. An element taken twice is
 * a reservation that held when it should not. Two processors: PT_CPUS=2.
 * SYMBOLS: getuid pthread_create sched_yield */
#include "guest.h"
typedef struct Node { struct Node *next; volatile u32 owner; u32 pad[6]; } Node;
static Node node[4] __attribute__((aligned(32)));
static Node *volatile head __attribute__((aligned(32)));
static volatile u32 stop, twice, rounds[2], done;
static Node *pop(void) {
    Node *n, *x;
    __asm__ volatile("1: lwarx %0,0,%2\n cmpwi %0,0\n beq 2f\n lwz %1,0(%0)\n stwcx. %1,0,%2\n bne- 1b\n2: isync"
                     : "=&b"(n), "=&r"(x) : "r"(&head) : "cr0", "memory");
    return n;
}
static void push(Node *n) {
    Node *x;
    __asm__ volatile("1: lwarx %0,0,%1\n stw %0,0(%2)\n sync\n stwcx. %2,0,%1\n bne- 1b" : "=&r"(x) : "r"(&head), "b"(n) : "cr0", "memory");
}
static void mine(Node *n, u32 me) {
    u32 o;
    __asm__ volatile("1: lwarx %0,0,%1\n stwcx. %2,0,%1\n bne- 1b" : "=&r"(o) : "r"(&n->owner), "r"(me) : "cr0", "memory");
    twice += o != 0;
}
void second(void) {
    while (!stop && !twice) {
        Node *a = pop(), *b = pop();
        if (a)
            mine(a, 1);
        if (b)
            mine(b, 1);
        if (a)
            a->owner = 0, push(a);
        if (b)
            b->owner = 0, push(b);
        rounds[1]++;
    }
    done++;
}
__asm__(".globl w_entry\nw_entry: mflr 0\n stwu 1,-512(1)\n stw 0,300(1)\n stmw 13,200(1)\n bl second\n lmw 13,200(1)\n lwz 0,300(1)\n mtlr 0\n addi 1,1,512\n blr\n");
extern void w_entry(void);
void run_all(void) {
    static u32 th;
    u32 bad = 0;
    u64 total = 0;
    calibrate();
    for (int k = 0; k < 20; k++) {
        for (int i = 0; i < 4; i++)
            node[i].next = i < 3 ? &node[i + 1] : 0, node[i].owner = 0;
        head = node, stop = twice = done = rounds[0] = rounds[1] = 0;
        F(1, &th, 0, w_entry, 0);
        for (u64 s = tb(); !twice && ((rounds[0] & 1023) || ns(s) < 5e8); rounds[0]++) {
            Node *a = pop(), *b = pop();
            if (a)
                push(a);
            if (b)
                push(b);
        }
        for (stop = 1; !done;)
            F(2);
        u32 n = 0;
        for (Node *p = head; p && n < 10; p = p->next)
            n++;
        bad += n != 4 || twice, total += rounds[0] + rounds[1];
    }
    ps("lists broken, of 20: ", 0), pu(bad, 0), ps("; rounds ", 0), pu(total, 0), ps("\n", 0), flush();
}
