import sys
sys.argv=[sys.argv[0],"sim"]
src=open("vbxesim.py").read().split("mpu = MPU")[0]
exec(src)
mpu = MPU(memory=mem, pc=0x0800)
marks={0x1F28:"InitPAD (init done)"}
lbl={}
for l in open('sim.lbl'):
    p=l.split(); lbl[p[2]]=int(p[1],16)
marks={lbl['._InitPAD']:'init done', lbl['._ShowPLATO']:'ShowPLATO'}
seen=set(); t={}
while mem._subject[mpu.pc]!=0:
    if mpu.pc in marks and marks[mpu.pc] not in seen:
        seen.add(marks[mpu.pc]); t[marks[mpu.pc]]=mpu.processorCycles; print(marks[mpu.pc], mpu.processorCycles)
    mpu.step()
print("end", mpu.processorCycles)
