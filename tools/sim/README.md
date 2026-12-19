# Renderer simulator

Runs the real renderer (screen.c, vbxe_gfx.s, protocol.c, terminal.c and the demo stream),
compiled for a bare 6502, in py65 with a model of VBXE's MEMAC A window and blitter.
Writes `sim_master.png` and `sim_overview.png`. The blitter model follows the FX 1.26
manual, so it checks our code, not the hardware.

    pip install py65 pillow
    bash build_sim.sh          # edit the S= path at the top first
    python3 vbxesim.py sim     # renders the PNGs
    python3 timing.py          # cycles for init and drawing
    python3 prof.py            # cycles per function

`stubs.c` is a separate host (gcc) harness that logs every screen_* call the protocol
decoder makes for a given stream: gcc -D__fastcall__= -I../../platoterm/src -o harness
stubs.c ../../platoterm/src/protocol.c ../../platoterm/src/terminal.c
