# Development notes

Milestone notes kept while building PLATOTerm VBXE. Some details describe earlier versions.


## Contents

| Path | What it is |
|---|---|
| `platoterm/` | The FujiNet PLATOTerm 1.5 source (from `fujinet-apps/platoterm/atari`). It is unchanged except for one fix in `src/crt0.s`: the deprecated `sp` is renamed to `c_sp` for cc65 2.19. |
| `platoterm/plato-baseline.atr` | Baseline build (Milestone 0). It connects to `N:TCP://irata.online:8005/`, which is hard-coded in `src/io.c`. |
| `spike/vbxespike.xex` | VBXE hardware spike (Milestone 1). |
| `spike/src/` | Spike source: `main.c` (tests), `vbxe.s` (fast HR plot), `vbxe.h` (registers, XDL flags, VRAM layout). |

## Building

You need cc65 2.19 or later on your PATH.

```
cd platoterm && make        # -> plato.atr
cd spike && make            # -> vbxespike.xex
```

## Milestone 0: baseline check

1. In Altirra, enable FujiNet-PC (the netsio device) and boot `plato-baseline.atr`.
2. It should connect to IRATA.ONLINE and show the PLATO sign-on page.
3. To try your local server before the connection screen exists, edit `hostname` in `platoterm/src/io.c` (for example `N:TCP://192.168.1.50:8005/`) and run `make`.

## Milestone 1: spike checklist

Run `vbxespike.xex` on a 64K XL/XE with VBXE FX 1.24 or later. In Altirra, add VBXE under System > Configure System > Peripherals > Devices. Record the answers in the project plan.

**Menu screen**
- [ ] The core version and register page are shown (FX 1.2x at $D600 or $D700).

**1: Line-count ruler.** The ruler numbers each row by its XDL line.
- [ ] First fully visible number at the top: ____
- [ ] Last fully visible number at the bottom: ____
- [ ] Are the yellow edge lines at x = 0 and 511 both visible? This confirms the full 512-pixel width shows.

**2: 512×512 page.** It opens in zoom view (1:1).
- [ ] The diagonals are smooth. If they zig-zag in pairs, the nibble order is swapped (left pixel = low nibble). Report this, because the plot routine assumes left = high nibble.
- [ ] There are 15 coloured swatches in two rows. Any missing swatches mean the blitter chain (NEXT bit) isn't working.
- [ ] Use `[` `]` and `-` `=` to find the largest top margin and line count that are fully visible. The menu shows the final values. Top: ____ Lines: ____
- [ ] Press SPACE for the overview, which shows every second line. Check how readable the row labels are. In the thin-line block (left, near row 392), half the yellow and cyan lines should disappear. The double-height green lines (right) should all survive.
- [ ] Check that the single-pixel checker near row 440 looks crisp.

**3: Benchmarks.** Write down all five lines:

| Test | Frames | Rate |
|---|---|---|
| Blit clear 128K ×10 | | |
| Blit rect 32×32 ×512 | | |
| CPU dots ×10000 | | |
| CPU lines 256px ×128 | | |
| Text row (dot est.) | | |

## Assumptions the spike tests

These come from the FX core docs and forum examples. They are not yet confirmed on hardware:

- Blitter mode 0 with AND = 0 and XOR = colour gives a solid fill, and bit 3 of the control byte chains to the next BCB.
- VIDEO_CONTROL bit 2 (`no_trans`) makes colour 0 opaque black.
- In HR mode the high nibble is the left pixel.
- OVATT byte 1 = `$10` selects narrow width (512 HR pixels) with overlay palette 1.

## Milestone 2: VBXE renderer

| File | What it is |
|---|---|
| `platoterm/plato-vbxe.atr` | PLATOTerm with the VBXE renderer. Connects to IRATA.ONLINE through FujiNet (host still hard-coded in `src/io.c`). |
| `platoterm/plato-vbxe-demo.atr` | Same renderer with no networking: it draws a built-in PLATO test page (`tools/make_demo.py`). |
| `platoterm/src/vbxe_gfx.s` | Assembly primitives: dual-buffer plot, Bresenham lines, blitter queue, glyph blits, glyph expansion. |
| `platoterm/src/screen.c` | The `screen.c` interface rewritten for VBXE (init, fonts, blocks, text modes, views). |
| `platoterm/src/font_full.c` | 8x16 PLATO font (from the Atari ST PLATOTerm) used in the master/zoom buffer. |
| `tools/sim/` | 6502 + VBXE simulator used to check the renderer before hardware tests. |

Keys: **SELECT+V** overview/zoom, **SELECT+-** / **SELECT+=** scroll the zoom view or, in the overview, move the picture up/down, **OPTION** help.

Rebuild the demo with `make clean && make DEMO=1`.

Known limits in this milestone:
- Bold text is drawn at normal size with double spacing.
- SELECT+- / SELECT+= in the overview move the picture up/down a line (default 7 blank lines on top).
- REWRITE/INVERSE text at an odd x also paints one pixel column either side of the cell.
- Text whose cell would start above the top line (y > 496) is skipped.
- Mouse touch still uses the stock 320x192 scaling (Milestone 5).
- Boot with BASIC disabled: with BASIC on, the demo build's memory gets tight.

## Milestone 5 (part): connection screen (v0.3)

`plato-vbxe.atr` now starts on a connection screen (normal Atari text screen):

- Up to 8 servers. The defaults are IRATA.ONLINE and CYBER1 (port 8005).
- **1-8** or **UP/DOWN** + **RETURN** to connect. **A** add, **E** edit, **D** delete. ESC cancels an edit.
- The server list, the last server used and the VBXE vertical position are saved in FujiNet
  AppKeys on the SD card, so they survive a reboot: creator $A8A8 (Atari8guy), app $01, keys 0-8
  (`/FujiNet/A8A8010k.key`). Up to 0.8 the creator was a made-up $5650; 0.9 copies those
  settings over once.
- If the connection fails, the error number is shown and you return to the list.
- SELECT+X (or a dropped connection) disconnects and reboots back to the list.
- The 8x16 font's memory is reused as the network receive buffer once VBXE has copied the
  font into VRAM (2.5 KB, instead of a separate 4 KB buffer).
- With BASIC enabled the program now ends 6 bytes below the 2 KB stack reservation; actual
  stack use is far smaller, but booting with BASIC off is still recommended.

## Milestone 5: mouse / touch (v0.6)

- Touch now maps to the VBXE picture in both views. Mouse x 32-287 -> PLATO x 0-510;
  mouse y = the XDL line under the cursor (touchcb.s shifts cc65's cursor 24 scanlines up),
  minus the top margin = picture row. Overview: master row = row*16/7. Zoom: zoom top + row.
- The cursor is boxed to the picture and follows SELECT+-/= position changes.
- Zoom view: hold the cursor against the top or bottom edge to pan (8 rows every 6 frames).
- Pointer devices: joystick, ST mouse, Amiga mouse, trackball, touch tablet. Choose with **M** on
  the connection screen or **SELECT+M** in a session; saved in AppKey 0 ("1;last;margin;mouse").
- Demo build: every click draws a small white cross where the touch landed.
- Startup switches BASIC off on XL/XE (RAMTOP to $C0, E: reopened). If it can't (400/800 with a
  cartridge), PLATOTerm stops with "NOT ENOUGH MEMORY. TURN BASIC OFF".
- Memory: the loaded image stays within the 255-sector boot limit; the row table and paint stack
  live in HIBSS at $8686 (not loaded, not zeroed).
