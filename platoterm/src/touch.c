/**
 * PLATOTerm VBXE - touch (mouse) handling
 * Based on PLATOTERM for Atari by Thomas Cherryhomes
 *
 * Mapping. cc65's Atari mouse drivers place the cursor on the standard
 * 320-pixel playfield: colour clock = x/2 + 48. The VBXE picture is the
 * narrow playfield (256 px = 512 HR px) starting at colour clock 64, so
 *     PLATO x = 2 * (mouse x - 32)          for mouse x 32..287
 * Vertically our callbacks (touchcb.s) put the cursor at scanline y + 8,
 * which is XDL line y. The picture starts after vbxe_top_margin XDL lines:
 *     picture row = mouse y - top margin    (0..223)
 * Overview: master row = row * 16 / 7.  Zoom: master row = zoom top + row.
 * PLATO y = 511 - master row.
 */

#include <mouse.h>
#include <stdbool.h>
#include <atari.h>
#include "protocol.h"
#include "touch.h"
#include "vbxe.h"

/* touchcb.s: movey wrapper, jumps on to the address patched in here */
extern void __fastcall__ touch_movey(int y);
extern void *touch_movey_next;
static struct mouse_callbacks vbxe_mouse_callbacks;
extern uint8_t vbxe_top_margin;

uint8_t touch_driver = 1;               /* default: ST mouse (saved) */

static void * const drivers[TOUCH_DRIVERS] = {
    atrjoy_mou, atrst_mou, atrami_mou, atrtrk_mou, atrtt_mou
};
static const char * const driver_names[TOUCH_DRIVERS] = {
    "Joystick", "ST mouse", "Amiga mouse", "Trackball", "Touch tablet"
};

static struct mouse_info mouse_data;
static padBool touch_allowed = false;
static uint8_t installed = 0;
static uint8_t lastbuttons;
static uint8_t edge_clock;

const char *touch_driver_name(unsigned char driver)
{
    return driver < TOUCH_DRIVERS ? driver_names[driver] : "?";
}

/* keep the cursor inside the VBXE picture */
void touch_update_box(void)
{
    struct mouse_box box;
    if (!installed) return;
    box.minx = 32;
    box.maxx = 287;
    box.miny = vbxe_top_margin;
    box.maxy = vbxe_top_margin + OVERVIEW_LINES - 1;
    mouse_setbox(&box);
}

void touch_init(void)
{
    vbxe_mouse_callbacks = mouse_def_callbacks;
    touch_movey_next = (void *)mouse_def_callbacks.movey;
    vbxe_mouse_callbacks.movey = touch_movey;
    if (touch_driver >= TOUCH_DRIVERS) touch_driver = 0;
    if (mouse_install(&vbxe_mouse_callbacks, drivers[touch_driver]) == MOUSE_ERR_OK) {
        installed = 1;
        touch_update_box();
        mouse_move(160, vbxe_top_margin + OVERVIEW_LINES / 2);
        mouse_show();                   /* as stock PLATOTerm: always shown */
        if (touch_allowed) mouse_show(); /* keep the show/hide count in step */
    }
}

/* SELECT+M: next pointing device */
void touch_next_driver(void)
{
    touch_done();
    if (++touch_driver >= TOUCH_DRIVERS) touch_driver = 0;
    touch_init();
}

void touch_translate(padPt *Coord)
{
    int16_t x = (Coord->x - 32) * 2;
    int16_t r = Coord->y - vbxe_top_margin;
    uint16_t m;
    if (x < 0) x = 0;
    if (x > 511) x = 511;
    if (r < 0) r = 0;
    if (r > OVERVIEW_LINES - 1) r = OVERVIEW_LINES - 1;
    if (screen_view_is_zoom())
        m = screen_view_zoom_top() + r;
    else
        m = ((uint16_t)r * 16 + 8) / 7;
    if (m > 511) m = 511;
    Coord->x = x;
    Coord->y = 511 - m;
}

void touch_main(void)
{
    padPt coord;
    uint8_t now;

    if (!installed) return;
    mouse_info(&mouse_data);

    /* zoom view: hold the cursor against the top/bottom edge to scroll */
    if (screen_view_is_zoom()) {
        now = OS.rtclok[2];
        if ((uint8_t)(now - edge_clock) >= 6) {
            if (mouse_data.pos.y <= vbxe_top_margin) {
                screen_view_pan(-8); edge_clock = now;
            }
            else if (mouse_data.pos.y >= vbxe_top_margin + OVERVIEW_LINES - 1) {
                screen_view_pan(8); edge_clock = now;
            }
        }
    }

    if (mouse_data.buttons == lastbuttons)
        return;                         /* only act on a change */
    lastbuttons = mouse_data.buttons;
    if (!(mouse_data.buttons & MOUSE_BTN_LEFT))
        return;
    coord.x = mouse_data.pos.x;
    coord.y = mouse_data.pos.y;
    touch_translate(&coord);
#ifdef DEMO
    screen_touch_mark(&coord);          /* show where the touch landed */
#endif
    Touch(&coord);                      /* as stock PLATOTerm */
}

void touch_allow(padBool allow)
{
    if (touch_allowed == false && allow == true) {
        touch_allowed = true;
        if (installed) mouse_show();
    }
    else if (touch_allowed == true && allow == false) {
        touch_allowed = false;
        if (installed) mouse_hide();
    }
}

void touch_hide(void)
{
    if (installed) mouse_hide();
}

void touch_done(void)
{
    if (installed) {
        mouse_uninstall();
        installed = 0;
    }
}
