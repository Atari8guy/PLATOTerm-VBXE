/**
 * PLATOTERM for Atari Cartridges
 *
 * Author: Thomas Cherryhomes <thom.cherryhomes at gmail dot com>
 *
 * Touch Routines
 */


#ifndef TOUCH_H
#define TOUCH_H

#include "protocol.h"

#define TOUCH_DRIVERS 5

/* pointing device: 0 joystick, 1 ST mouse, 2 Amiga mouse, 3 trackball,
   4 touch tablet (saved with the settings) */
extern uint8_t touch_driver;

/**
 * touch_init() - Set up touch screen
 */
void touch_init(void);

/* SELECT+M: switch to the next pointing device */
void touch_next_driver(void);

/* keep the cursor inside the VBXE picture (after a position change) */
void touch_update_box(void);

/**
 * touch_main() - Main loop for touch screen
 */
void touch_main(void);

/**
 * touch_allow - Set whether touchpanel is active or not.
 */
void touch_allow(padBool allow);

/**
 * touch_translate - Translate coordinates from native system to PLATO
 */
void touch_translate(padPt* Coord);

/**
 * handle_mouse - Process mouse events and turn into scaled touch events
 */
void handle_mouse(void);

/**
 * touch_hide() - hide the mouse cursor
 */
void touch_hide(void);

/**
 * touch_driver_name() - Get the driver name for the given driver #
 */
const char* touch_driver_name(unsigned char driver);

/**
 * touch_done() - Stop the mouse driver
 */
void touch_done(void);

#endif /* TOUCH_H */
