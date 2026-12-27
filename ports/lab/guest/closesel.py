# SPDX-License-Identifier: GPL-2.0-or-later
# closesel.py SECONDS: one thread sleeps in select(), another closes what it looks at. A close that takes long: the first was not told (Tiger's
# fileproc_drain). Python 2.3
import os, select, socket, sys, thread, time
live, stop = [], []
def look():
    while not stop:
        try: select.select(live[:], [], [], 1.0)
        except (select.error, ValueError, socket.error): pass
thread.start_new_thread(look, ())
end, n, late, worst = time.time() + float(sys.argv[1]), 0, 0, 0
while time.time() < end:
    s = [socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for i in range(8)]
    f = [os.dup(x.fileno()) for x in s]
    live[:] = f
    time.sleep(.004)
    for x in f:
        live.remove(x)
        t = time.time(); os.close(x); t = time.time() - t
        n += 1; late += t > .2; worst = max(worst, t)
print '%d closes, %d late, worst %.3f s' % (n, late, worst)
