/* SPDX-License-Identifier: GPL-2.0-or-later */
/* macOS's priority classes of threads: the other systems' schedulers do without. */
#pragma once
#include <pthread.h>
typedef int qos_class_t;
enum { QOS_CLASS_USER_INITIATED = 0x19, QOS_CLASS_USER_INTERACTIVE = 0x21 };
#define qos_class_self() QOS_CLASS_USER_INTERACTIVE
#define pthread_set_qos_class_self_np(c, p) ((void)(c), 0)
#define pthread_attr_set_qos_class_np(a, c, p) ((void)(a), (void)(c), 0)
