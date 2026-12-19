# PLATOTerm VBXE - hardware spike (Milestone 1). Needs cc65 2.19+ on PATH.
vbxespike.xex: src/main.c src/vbxe.s src/vbxe.h
	cl65 -t atari -Oris -m spike.map -o $@ src/main.c src/vbxe.s
clean:
	rm -f vbxespike.xex spike.map src/*.o
