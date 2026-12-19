# PLATOTerm VBXE

A PLATO terminal for Atari 8-bit computers with a VBXE graphics card, connecting through FujiNet.

It is a fork of Thomas Cherryhomes' FujiNet PLATOTerm for the Atari (`fujinet-apps/platoterm/atari`). The stock version squeezes PLATO's 512×512 screen into 320×192. This version draws it at full 512-pixel width with the VBXE blitter, in colour.

## Features

- **Full-width PLATO graphics.** Two pictures are kept in VBXE memory: a 512×512 page shown 1:1 in the zoom view, and a 512×224 overview of the whole page.
- **Colour.** 24-bit colour from the server (as Pterm shows it) is mapped onto 16 palette slots.
- **The real 8×16 PLATO font**, plus downloaded character sets (M2/M3) and bold text.
- **Paint (flood fill)**, lines, blocks, and all four write modes.
- **Mouse or touch** on PLATO touch panels: ST or Amiga mouse, trackball, touch tablet or joystick in port 1.
- **Connection screen** with up to 8 servers (IRATA.ONLINE and CYBER1 included, or add your own PLATO server). Servers and settings are saved on the FujiNet SD card.

## Requirements

- Atari 800XL/130XE or compatible with 64K
- VBXE with the FX 1.2x core
- FujiNet (or FujiNet-PC with Altirra)
- Optional: ST mouse, Amiga mouse, trackball or touch tablet in port 1

BASIC is switched off automatically at startup on XL/XE machines.

## Getting started

1. Put `platoterm/plato-vbxe.atr` on your FujiNet and boot it.
2. Pick a server with **1-8** or **UP/DOWN** and **RETURN**. Use **A** to add a server, **E** to edit and **D** to delete. **M** picks the pointer device.
3. Sign on to PLATO as usual.

`platoterm/plato-vbxe-demo.atr` needs no network: it draws a built-in PLATO test page, for checking VBXE.

## Keys in a session

| Key | Action |
|---|---|
| OPTION | Help screen |
| SELECT+V | Switch between overview and zoom |
| SELECT+- / SELECT+= | Scroll the zoom view, or move the picture up/down in the overview |
| SELECT+M | Choose the pointer device |
| SELECT+T | TTY mode |
| SELECT+X | Hang up and return to the connection screen |

PLATO's own keys (NEXT, BACK, HELP, LAB, DATA and so on) are mapped as in the stock PLATOTerm. Press OPTION for the full list.

## Building

You need cc65 2.19 or later on your PATH.

```
cd platoterm
make            # plato.atr, connects through FujiNet
make DEMO=1     # demo build with the built-in test page
```

## Layout

| Path | What it is |
|---|---|
| `platoterm/src/` | Terminal source. The VBXE parts are `screen.c`, `vbxe_gfx.s`, `vbxe_paint.s`, `connect.c` and `touch.c`. |
| `platoterm/*.atr` | Ready-to-boot builds: `plato-vbxe.atr`, the demo, and the unmodified baseline. |
| `spike/` | The VBXE hardware test used early in development. |
| `tools/sim/` | A 6502 + VBXE simulator used to check the renderer and time it. |
| `tools/connect-test/` | A PC test for the connection screen and its saved settings. |
| `docs/DEVELOPMENT.md` | Milestone notes. |

## FujiNet AppKeys

Settings are saved as FujiNet AppKeys with creator ID `$A8A8` and app `$01`, keys 0-8. They're listed on the FujiNet wiki's [AppKey Registry](https://github.com/FujiNetWIFI/fujinet-firmware/wiki/AppKey-Registry-Page).

## Known limits

- REWRITE/INVERSE text at an odd x paints one extra pixel column.
- Text whose cell would start above the top line of the PLATO screen is skipped.

## Credits

- PLATOTerm by Thomas Cherryhomes, from [fujinet-apps](https://github.com/FujiNetWIFI/fujinet-apps).
- PLATO protocol decoder by Steve Peltz (from PAD), used with permission.
- 8×16 PLATO font from the Atari ST PLATOTerm.
- VBXE version by Atari8guy, coded with Claude Opus 5.5.

## License

GPL-3.0, the same as fujinet-apps. See `LICENSE`.
