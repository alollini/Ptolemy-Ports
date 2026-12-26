# SPDX-License-Identifier: GPL-2.0-or-later
# profthr.py SAMPLES PROGRAM N: what prof.h measured with PP_PROF_ALL=1, thread by thread: the libraries, then N functions
import struct,sys,collections,subprocess,bisect,os
data=open(sys.argv[1],'rb').read(); prog=sys.argv[2]; top=int(sys.argv[3])
host=[];rng=[]
def nm(t,p):
    r=subprocess.run([*t,p],capture_output=True,text=True,errors='replace').stdout
    for l in r.splitlines():
        f=l.split(None,2)
        if len(f)==3 and f[1] in 'tTsSwWiI': yield int(f[0],16),f[2]
for l in open(sys.argv[1]+'.maps'):
    f=l.split(); a,b=(int(x,16) for x in f[0].split('-'))
    if len(f)>5: rng.append((a,b,os.path.basename(f[5])))
    if f[2]=='00000000' and len(f)>5 and f[5][0]=='/':
        own=os.path.basename(f[5])=='ptolemy-ports'
        host+=[(a+x,s.split('@')[0]) for x,s in nm(['nm','-nC'] if own else ['nm','-nDC'],prog if own else f[5])]
host.sort(); ha=[h[0] for h in host]; rng.sort(); ra=[r[0] for r in rng]
thr=collections.defaultdict(collections.Counter); lib=collections.defaultdict(collections.Counter); tot=collections.Counter()
n=len(data)//24
for i in range(n):
    rip,pc,msr,tid,off=struct.unpack_from('<QIIII',data,i*24); tot[tid]+=1
    if not rip: thr[tid]['(translated code)']+=1; lib[tid]['translated']+=1; continue
    k=bisect.bisect_right(ra,rip)-1; L=rng[k][2] if k>=0 and rip<rng[k][1] else '?'
    h=bisect.bisect_right(ha,rip)-1; s=host[h][1][:70]
    lib[tid][L]+=1; thr[tid][(s if 'gallium' not in L else 'driver')+' ['+L[:18]+']']+=1
for t,c in tot.most_common(5):
    print(f'thread {t}: {c} samples ({100*c/n:.0f} %)'); print('   by library:',', '.join(f'{k} {100*v/c:.0f}%' for k,v in lib[t].most_common(6)))
    for k,v in thr[t].most_common(top): print(f'   {100*v/c:5.1f} %  {k}')
