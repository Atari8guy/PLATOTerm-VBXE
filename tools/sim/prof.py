import sys,bisect
sys.argv=[sys.argv[0],"sim"]
exec(open("vbxesim.py").read().split("mpu = MPU")[0])
lbl={}
for l in open('sim.lbl'):
    p=l.split(); n=p[2]
    if n.startswith('._') or n.startswith('.') and not n.startswith('.L') and not n.startswith('.__'):
        lbl[int(p[1],16)]=n
addrs=sorted(lbl)
mpu = MPU(memory=mem, pc=0x0800)
from collections import Counter
ci=Counter(); cd=Counter(); phase=ci
initpad=[a for a in lbl if lbl[a]=='._InitPAD'][0]
while mem._subject[mpu.pc]!=0:
    if mpu.pc==initpad: phase=cd
    c0=mpu.processorCycles; pc=mpu.pc; mpu.step()
    i=bisect.bisect_right(addrs,pc)-1
    phase[lbl[addrs[i]]]+=mpu.processorCycles-c0
for nm,c in (("INIT",ci),("DRAW",cd)):
    tot=sum(c.values()); print(nm,tot)
    for k,v in c.most_common(12): print(f"  {k:28s}{v:10d} {100*v/tot:5.1f}%")
