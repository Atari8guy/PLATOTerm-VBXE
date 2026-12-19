#!/usr/bin/env python3
"""Run the PLATOTerm VBXE renderer in py65 with a VBXE model.

Model (from the FX core manual): MEMAC A 4K window with CPU access,
bank register, blitter BCB chain with AND/XOR transform and modes
0 copy, 1 overlay, 3 or, 4 and, 5 xor, 6 HR overlay (nibble-wise).
"""
import sys, time
from py65.devices.mpu6502 import MPU
from py65.memory import ObservableMemory
from PIL import Image

vram = bytearray(512 * 1024)
reg = {}
state = {"memac_ctrl": 0, "bank": 0, "blits": 0, "bcbs": 0, "busy_reads": 0}
palette = [[(0,0,0)]*256 for _ in range(4)]
pal_rgb = [0, 0, 0]

base = sys.argv[1] if len(sys.argv) > 1 else "sim"
prog = open(base + ".bin", "rb").read()
mem = ObservableMemory()
for i, b in enumerate(prog):
    mem[0x0800 + i] = b
# OS variables used by screen_init
mem[0x0E] = 0x1F; mem[0x0F] = 0x9C          # APPMHI = $9C1F
mem[0x2E5] = 0x1F; mem[0x2E6] = 0xBC        # MEMTOP = $BC1F

def window():
    c = state["memac_ctrl"]
    if not (c & 0x08) or not (state["bank"] & 0x80):
        return None
    return c & 0xF0

shadow = bytearray(0x4000)          # real RAM behind $8000-$BFFF

def win_read(addr):
    w = window()
    if w is None or (addr >> 8) & 0xF0 != w:
        return shadow[addr - 0x8000]
    return vram[((state["bank"] & 0x7F) << 12) | (addr & 0xFFF)]

def win_write(addr, value):
    w = window()
    if w is None or (addr >> 8) & 0xF0 != w:
        shadow[addr - 0x8000] = value
    else:
        vram[((state["bank"] & 0x7F) << 12) | (addr & 0xFFF)] = value
    return None

def s16(v, bits):
    v &= (1 << bits) - 1
    return v - (1 << bits) if v & (1 << (bits - 1)) else v

def run_blitter():
    a = reg.get(0x50, 0) | reg.get(0x51, 0) << 8 | reg.get(0x52, 0) << 16
    state["blits"] += 1
    while True:
        b = vram[a:a + 21]
        src = (b[0] | b[1] << 8 | b[2] << 16) & 0x7FFFF
        ssy = s16(b[3] | b[4] << 8, 13); ssx = s16(b[5], 8)
        dst = (b[6] | b[7] << 8 | b[8] << 16) & 0x7FFFF
        dsy = s16(b[9] | b[10] << 8, 13); dsx = s16(b[11], 8)
        w = ((b[12] | b[13] << 8) & 0x1FF) + 1
        h = b[14] + 1
        andm, xorm, ctl = b[15], b[16], b[20]
        mode = ctl & 7
        state["bcbs"] += 1
        for y in range(h):
            for x in range(w):
                s = vram[(src + y * ssy + x * ssx) & 0x7FFFF]
                s2 = (s & andm) ^ xorm
                da = (dst + y * dsy + x * dsx) & 0x7FFFF
                d = vram[da]
                if mode == 0: d = s2
                elif mode == 1: d = s2 if s2 else d
                elif mode == 2: d = (d + s2) & 0xFF
                elif mode == 3: d |= s2
                elif mode == 4: d &= s2
                elif mode == 5: d ^= s2
                elif mode == 6 and False:
                    hi = s2 & 0xF0 if s2 & 0xF0 else d & 0xF0
                    lo = s2 & 0x0F if s2 & 0x0F else d & 0x0F
                    d = hi | lo
                else:
                    raise Exception("blitter mode 7")
                vram[da] = d
        if not (ctl & 0x08):
            break
        a += 21

def reg_write(addr, value):
    r = addr & 0xFF
    reg[r] = value
    if r == 0x46: pal_rgb[0] = value
    elif r == 0x47: pal_rgb[1] = value
    elif r == 0x48:
        palette[reg.get(0x45, 0) & 3][reg.get(0x44, 0)] = (pal_rgb[0], pal_rgb[1], value)
        reg[0x44] = (reg.get(0x44, 0) + 1) & 0xFF
    if r == 0x5E: state["memac_ctrl"] = value
    elif r == 0x5F: state["bank"] = value
    elif r == 0x53 and value & 1: run_blitter()
    return value

def reg_read(addr):
    r = addr & 0xFF
    if addr >> 8 == 0xD7: return 0xFF
    if r == 0x40: return 0x10
    if r == 0x41: return 0x26
    if r == 0x53: state["busy_reads"] += 1; return 0
    return 0xFF

mem.subscribe_to_write(range(0xD600, 0xD800), reg_write)
mem.subscribe_to_read(range(0xD600, 0xD800), reg_read)
mem.subscribe_to_write(range(0x8000, 0xC000), win_write)
mem.subscribe_to_read(range(0x8000, 0xC000), win_read)

mpu = MPU(memory=mem, pc=0x0800)
t0 = time.time(); steps = 0
while True:
    if mem._subject[mpu.pc] == 0x00:
        break
    mpu.step(); steps += 1
    if steps > 400_000_000:
        print("timeout"); break
print(f"done: {steps} instructions, {mpu.processorCycles} cycles, {time.time()-t0:.0f}s, "
      f"blitter starts {state['blits']}, BCBs {state['bcbs']}")

PAL = [(0,0,0),(255,160,0),(255,255,255),(80,80,80),(255,48,48),(48,224,48),(64,96,255),(255,255,64),
       (64,255,255),(255,64,255),(160,160,160),(128,64,0),(0,128,128),(128,0,128),(255,192,192),(32,32,96)]
def dump(addr, h, name):
    im = Image.new("RGB", (512, h))
    px = im.load()
    for y in range(h):
        row = addr + y * 256
        for xb in range(256):
            v = vram[row + xb]
            px[xb * 2, y] = palette[1][v >> 4]
            px[xb * 2 + 1, y] = palette[1][v & 15]
    im.save(name)
    return im
m = dump(0x00000, 512, base + "_master.png")
o = dump(0x20000, 224, base + "_overview.png")
# overview at roughly the TV aspect (HR pixels are narrow): 512 x 224 -> 512 x 512 visual
o.resize((1024, 1030), Image.NEAREST).save(base + "_overview_tv.png")
m.resize((1024, 2356), Image.NEAREST).crop((0, 0, 1024, 1200)).save(base + "_zoom_tv_top.png")
