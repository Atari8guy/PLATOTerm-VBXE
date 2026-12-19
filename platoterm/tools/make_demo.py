#!/usr/bin/env python3
"""Build src/demo.c: an offline PLATO test page for PLATOTerm VBXE.

The stream exercises every renderer path: text in all four write modes,
M0/M1/M2 character memories, even and odd x, right-edge clipping, bold,
lines, dots and blocks with odd/even edges. Encoding follows the PLATO
ASCII protocol as decoded by protocol.c.
"""
import math, pathlib

ESC = 0x1B
out = bytearray()

def esc(c): out.extend([ESC, c])
def coord(x, y): out.extend([0x20 | (y >> 5), 0x60 | (y & 31), 0x20 | (x >> 5), 0x40 | (x & 31)])
def word(w): out.extend([0x40 | (w & 63), 0x40 | ((w >> 6) & 63), 0x40 | ((w >> 12) & 63)])
def at(x, y): esc(0x32); coord(x, y)
def text(x, y, s):
    out.append(0x1F)            # alpha mode
    at(x, y)
    out.extend(s.encode('ascii'))
def write(): esc(0x12)
def erase(): esc(0x13)
def rewrite(): esc(0x14)
def inverse(): esc(0x11)
def mem(n): esc(0x42 + n)
def lines(*pts):
    out.append(0x1D)
    for x, y in pts: coord(x, y)
def dot(x, y): out.append(0x1C); coord(x, y)
def block(x1, y1, x2, y2): out.append(0x19); coord(x1, y1); coord(x2, y2)

def load_chars(first, glyphs):
    """glyphs: list of 16 strings of 8 chars ('#' = on), row 0 = top."""
    esc(0x57); word(0x3000 + first * 16)
    esc(0x50)
    for g in glyphs:
        for col in range(8):
            w = 0
            for row in range(16):
                if g[row][col] == '#':
                    w |= 1 << (15 - row)
            word(w)
    out.append(0x1F)

SMILE = ["........", "........", "..####..", ".#....#.", "#......#", "#.#..#.#", "#......#", "#......#",
         "#.#..#.#", "#..##..#", ".#....#.", "..####..", "........", "........", "........", "........"]
CHECK = ["#.#.#.#.", ".#.#.#.#"] * 8
FRAME = ["########"] + ["#......#"] * 14 + ["########"]
ARROW = ["........", "...#....", "...##...", "...###..", "########", "########", "...###..", "...##...",
         "...#....", "........", "........", "........", "........", "........", "........", "........"]

# --- enter PLATO mode (clears the screen) ---
esc(0x02)
mem(0); rewrite()
text(8, 496, "PLATOTERM VBXE - MILESTONE 2 RENDER TEST")
write()
lines((0, 0), (511, 0), (511, 511), (0, 511), (0, 0))
lines((0, 490), (511, 490))

# character sets
text(0, 464, "".join(chr(c) for c in range(0x20, 0x60)))
text(0, 448, "".join(chr(c) for c in range(0x60, 0x7F)))
mem(1)
text(0, 432, "".join(chr(c) for c in range(0x20, 0x60)))
mem(0)

# write modes over a half-filled area
write()
block(200, 296, 440, 399)
write();   text(16, 376, "WRITE:   fg on set pixels only")
rewrite(); text(16, 352, "REWRITE: fg on bg cell")
erase();   text(16, 328, "ERASE:   bg on set pixels only")
inverse(); text(16, 304, "INVERSE: bg on fg cell")
write()

# even vs odd x
text(16, 272, "EVEN X=16: THE QUICK BROWN FOX 0123456789")
text(17, 256, "ODD  X=17: THE QUICK BROWN FOX 0123456789")

# downloadable characters in M2
load_chars(0, [SMILE, CHECK, FRAME, ARROW])
text(16, 224, "M2:")
mem(2)
text(56, 224, " !\"# !\"# !\"#")
mem(0)

# bold (drawn normal size, double spacing, for now)
esc(0x4F); text(256, 224, "BOLD"); esc(0x4E)

# blocks with odd/even edges: erase notches into a filled bar
write(); block(16, 150, 240, 200)
erase()
for i, x in enumerate(range(21, 230, 24)):
    block(x, 160 + (i & 1) * 10, x + 9 + (i & 1), 190 - (i & 1) * 10)
write()
text(16, 128, "BLOCKS: ODD AND EVEN EDGES")

# thin lines on consecutive rows (all must survive in the overview)
for i in range(8):
    lines((16, 100 - i), (120, 100 - i))
# dot grid
for y in range(40, 92, 6):
    for x in range(136, 240, 6):
        dot(x, y)

# star burst
cx, cy, r = 400, 88, 56
for k in range(24):
    a = 2 * math.pi * k / 24
    lines((cx, cy), (cx + round(r * math.cos(a)), cy + round(r * math.sin(a))))

# colour (-color-): ESC a = foreground, ESC b = background, 24-bit RGB
def colour(cmd, r, g, b):
    esc(cmd)
    out.extend([0x40 | (b & 0x3F),
                0x40 | ((b >> 6) & 3) | ((g & 0x0F) << 2),
                0x40 | ((g >> 4) & 0x0F) | ((r & 3) << 4),
                0x40 | ((r >> 2) & 0x3F)])
def fore(r, g, b): colour(0x61, r, g, b)
def back(r, g, b): colour(0x62, r, g, b)
write()
for i, (r, g, b, name) in enumerate([(255, 64, 64, "RED"), (64, 220, 64, "GREEN"), (80, 120, 255, "BLUE"),
                                     (255, 255, 80, "YELLOW"), (80, 255, 255, "CYAN"), (255, 80, 255, "MAGENTA")]):
    fore(r, g, b)
    text(256 + (i % 3) * 80, 200 - (i // 3) * 16, name)
fore(255, 255, 255); back(32, 32, 160); rewrite()
text(256, 160, "WHITE ON BLUE")
back(0, 0, 0); write()
fore(64, 220, 64); lines((256, 150), (500, 150))

# paint (flood fill): blue circle, white line across it, paint inside with blue
fore(40, 90, 230)
pcx, pcy, pr = 300, 90, 36
pts = [(pcx + round(pr * math.cos(2 * math.pi * k / 40)), pcy + round(pr * math.sin(2 * math.pi * k / 40))) for k in range(41)]
lines(*pts)
fore(255, 255, 255); lines((276, 78), (324, 102))
fore(40, 90, 230)
at(300, 112); esc(0x63); out.extend([0x40, 0x40])      # paint at the current point
fore(255, 160, 0)

# clipping at the right edge, bottom row
text(456, 256, "CLIPPED>>>>")
text(8, 8, "SELECT+V ZOOM  SELECT+-/= SCROLL  OPTION HELP")

src = ["/* Generated by tools/make_demo.py - offline PLATO test page */",
       "#ifdef DEMO",
       f"const unsigned int demo_len = {len(out)};",
       f"const unsigned char demo_stream[{len(out)}] = {{"]
for i in range(0, len(out), 16):
    src.append("  " + ",".join("0x%02X" % b for b in out[i:i + 16]) + ",")
src += ["};", "#endif", ""]
here = pathlib.Path(__file__).resolve().parent.parent
(here / "src" / "demo.c").write_text("\n".join(src))
(here / "tools" / "demo.bin").write_bytes(bytes(out))
print(f"demo stream: {len(out)} bytes")
