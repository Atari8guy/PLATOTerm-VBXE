/**
 * PLATOTERM for Atari Cartridges
 *
 * Author: Thomas Cherryhomes <thom.cherryhomes at gmail dot com>
 *
 * Keyboard functions
 */

#include <stdint.h>
#include <stdbool.h>
#include <peekpoke.h>
#include <conio.h>
#include <serial.h>
#include "keyboard.h"
#include "protocol.h"
#include "plato_key.h"
#include "key.h"
#include "io.h"
#include "help.h"
#include "vbxe.h"
#include "touch.h"

extern padBool TTY;
extern void click();
extern padPt TTYLoc;
extern bool running;

static uint8_t lastkey,key;
static uint8_t tty_ch;
static uint8_t lastcon,t;

/**
 * keyboard_out - If platoKey < 0x7f, pass off to protocol
 * directly. Otherwise, platoKey is an access key, and the
 * ACCESS key must be sent, followed by the particular
 * access key from PTAT_ACCESS.
 */
void keyboard_out(uint8_t platoKey)
{
  if (platoKey==0xff)
    return;
  
  if (platoKey>0x7F)
    {
      Key(ACCESS);
      Key(ACCESS_KEYS[platoKey-0x80]);
      return;
    }
  Key(platoKey);
  return;
}

/**
 * keyboard_main - Handle the keyboard presses
 */
void keyboard_main(void)
{
  key=PEEK(764);
  if (PEEK(0xD01F)==5 && key != lastkey && key != 255)
    {
      switch (key)
	{
	case 45:                /* SELECT+T: TTY mode */
	  ShowPLATO("TTY Mode",8);
	  TTY=true;
	  TTYLoc.y-=16;
	  break;
	case 10:                /* SELECT+P: PLATO mode */
	  ShowPLATO("PLATO Mode",10);
	  TTY=false;
	  TTYLoc.y-=16;
	  break;
	case 12:                /* SELECT+RETURN: CR/LF */
	  keyboard_out_tty(0x0D);
	  keyboard_out_tty(0x0A);
	  break;
	case 22:                /* SELECT+X: exit */
	  running=false;
	  break;
	case 16:                /* SELECT+V: overview <-> zoom */
	  screen_view_toggle();
	  break;
	case 14:                /* SELECT+-: scroll zoom up */
	  screen_view_scroll(-1);
	  break;
	case 15:                /* SELECT+=: scroll zoom down */
	  screen_view_scroll(1);
	  break;
	case 37:                /* SELECT+M: next pointing device */
	  touch_next_driver();
	  break;
	}
      POKE(764,255);
    }
  else if (PEEK(0xD01F)==3 && PEEK(0xD01F) != lastcon)
    {
      t = !t;
      screen_overlay(!t);       /* help is an ANTIC screen under the overlay */
      help(t);
    }
  else if (TTY)
    {
      if (kbhit())
	{
	  tty_ch=cgetc();
	  if (tty_ch==0x9B) // ATASCII EOL, send CR/LF
	    {
	      keyboard_out_tty(0x0D);
	    }
	  else if (tty_ch==0x7E) // ATASCII BS, send ASCII BS
	    {
	      keyboard_out_tty(0x08);
	    }
	  else
	    {
	      keyboard_out_tty(tty_ch);
	    }
	}
    }
  else if (key!=lastkey)
    {
      click();
      keyboard_out(key_to_pkey[key]);
      POKE(764,255);
    }
  lastkey=key;
  lastcon=PEEK(0xD01F);
}

/**
 * keyboard_out_tty - keyboard output to serial I/O in TTY mode
 */
void keyboard_out_tty(char ch)
{
  io_send_byte(ch);
}
