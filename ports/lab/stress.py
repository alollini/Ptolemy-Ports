# SPDX-License-Identifier: GPL-2.0-or-later
# lab.sh stress: in Tiger (Python 2.3). Processes that check what they compute, pipes, threads that hand over, forks, the disk.
import os, sys, time, md5, zlib, thread, math
T = float(sys.argv[1])
end = time.time() + T
def digest(seed, n):
    m = md5.new(); s = str(seed)
    for i in xrange(n):
        s = zlib.compress(s * 40 + str(i)); m.update(s); s = m.hexdigest()
    return m.hexdigest()
def fl(n):
    x = 0.5; y = 0.0
    for i in xrange(n): x = math.sin(x) * 1.1 + 0.3; y += math.sqrt(x * x + i)
    return repr(y)
def work(w, out):
    a, b, n = digest(7, 200), fl(20000), 0
    while time.time() < end:
        if digest(7, 200) != a: os.write(out, 'BAD md5\n')
        if fl(20000) != b: os.write(out, 'BAD float\n')
        n += 1
    os.write(out, 'sum %d\n' % n)
def disk(w, out):
    n = 0; name = '/tmp/smp.%d' % os.getpid(); data = ''.join([chr(i * 7 & 255) for i in xrange(65536)])
    while time.time() < end:
        f = open(name, 'w')
        for i in xrange(64): f.write(data)
        f.close(); f = open(name)
        for i in xrange(64):
            if f.read(65536) != data: os.write(out, 'BAD disk\n')
        f.close(); n += 1
    os.unlink(name); os.write(out, 'disk %d\n' % n)
def forks(w, out):
    n = 0
    while time.time() < end:
        r, q = os.pipe(); p = os.fork()
        if not p: os.write(q, 'hello %d' % n); os._exit(3)
        os.close(q); s = os.read(r, 100); os.close(r); st = os.waitpid(p, 0)[1] >> 8
        if s != 'hello %d' % n or st != 3: os.write(out, 'BAD fork\n')
        n += 1
        if n % 5 == 0:
            q = os.popen('/bin/echo $((6*7)) 2>&1'); s = q.read(); st = q.close()
            if s != '42\n' or st: os.write(out, 'BAD exec %r %r\n' % (s, st))
    os.write(out, 'forks %d\n' % n)
def threads(w, out):
    a = thread.allocate_lock(); b = thread.allocate_lock(); b.acquire(); a.acquire(); box = [0]
    def other():
        while 1: b.acquire(); box[0] += 1; a.release()
    thread.start_new_thread(other, ()); n = 0
    while time.time() < end:
        for i in xrange(500): b.release(); a.acquire(); n += 1
        if box[0] != n: os.write(out, 'BAD thread\n')
    os.write(out, 'hand-overs %d\n' % n)
r, w = os.pipe(); kids = []
for f in (work, work, disk, forks, threads):
    p = os.fork()
    if not p:
        try: f(0, w)
        except: os.write(w, 'BAD ' + str(sys.exc_info()[1]) + '\n')
        os._exit(0)
    kids.append(p)
os.close(w); s = ''
while 1:
    t = os.read(r, 1000)
    if not t: break
    s += t
print s.replace('\n', ', ')
