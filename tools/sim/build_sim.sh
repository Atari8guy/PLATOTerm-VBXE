set -e
S=/home/claude/platoterm-vbxe/platoterm/src
rm -f *.o
for f in hmain.c $S/screen.c $S/protocol.c terminal.c $S/font_full.c $S/demo.c; do cl65 -t atari -c -O -DDEMO -I$S -o $(basename $f .c).o $f 2>&1 | grep -iv warning || true; done
ca65 -t atari -o vbxe_gfx.o $S/vbxe_gfx.s; ca65 -t atari -o vbxe_paint.o $S/vbxe_paint.s; ca65 -t atari -o crt.o crt.s; ca65 -o hstub.o hstub.s
ld65 -C sim.cfg --define __HIBSS_DUMMY__=0 -m sim.map -Ln sim.lbl -o sim.bin crt.o hmain.o hstub.o screen.o vbxe_gfx.o vbxe_paint.o protocol.o terminal.o font_full.o demo.o none.lib
