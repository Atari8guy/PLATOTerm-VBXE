/**
 * PLATOTERM for Atari Cartridges
 *
 * Author: Thomas Cherryhomes <thom.cherryhomes at gmail dot com>
 *
 * I/O Functions
 */

#include <serial.h>
#include <stdbool.h>
#include <atari.h>
#include <stdlib.h>
#include "io.h"
#include "protocol.h"
#include "sio.h"
#include "connect.h"
#include <string.h>

extern bool running;

/* The 8x16 font is copied into VRAM by screen_init() and never read again,
   so its 2560 bytes double as the receive buffer (see font_full.c). */
extern uint8_t font_full[];
#define recv_buffer font_full
#define RECV_BUFFER_SIZE 2560
static uint8_t xmit_buffer[64];
static uint8_t xmit_buffer_len=0;
static uint8_t status[4];

extern padPt TTYLoc;

static unsigned char hostname[256];
static unsigned short bw=0;
static uint8_t more=0;

unsigned char trip=0;
extern void ih(void);

uint8_t xoff_enabled=false;

/**
 * io_init(url) - Open the N: device to url, returns SIO status (1 = OK)
 */
uint8_t io_init(const char *url)
{
  memset(hostname,0,sizeof(hostname));
  strncpy((char *)hostname,url,sizeof(hostname)-1);
  OS.vprced=ih;
  PIA.pactl |= 1;
  // Establish connection
  OS.dcb.ddevic=0x71;
  OS.dcb.dunit=1;
  OS.dcb.dcomnd='O';
  OS.dcb.dstats=0x80;
  OS.dcb.dbuf=&hostname;
  OS.dcb.dtimlo=0x0f;
  OS.dcb.dbyt=256;
  OS.dcb.daux=0;
  siov();
  return OS.dcb.dstats;
}

/**
 * io_send_byte(b) - Send specified byte out
 */
void io_send_byte(uint8_t b)
{
  if (xmit_buffer_len<sizeof(xmit_buffer))
    xmit_buffer[xmit_buffer_len++]=b;
}

/**
 * io_main() - The IO main loop
 */
void io_main(void)
{
  if (xmit_buffer_len>0)
    {
      OS.dcb.ddevic=0x71;
      OS.dcb.dunit=1;
      OS.dcb.dcomnd='W';
      OS.dcb.dstats=0x80;
      OS.dcb.dbuf=&xmit_buffer;
      OS.dcb.dtimlo=0x0f;
      OS.dcb.dbyt=xmit_buffer_len;
      OS.dcb.daux1=xmit_buffer_len;
      OS.dcb.daux2=0;
      siov();
      
      xmit_buffer_len=0;
      return;
    }
  
  if (trip==0)
    return;
  
  // Get # of bytes waiting
  OS.dcb.ddevic=0x71;
  OS.dcb.dunit=1;
  OS.dcb.dcomnd='S';
  OS.dcb.dstats=0x40;
  OS.dcb.dbuf=&status;
  OS.dcb.dtimlo=0x0f;
  OS.dcb.dbyt=4;
  OS.dcb.daux=0;
  siov();

  bw=(status[1]<<8)+status[0];
  more=0;
  if (bw>RECV_BUFFER_SIZE)
    {
      bw=RECV_BUFFER_SIZE;        // read the rest on the next pass
      more=1;
    }
  running=status[2];
  
  // These functions are all I needed to change to port over to the N: device.
  
  if (bw>0)
    {
      // Do a read into into recv buffer and ShowPLATO
      OS.dcb.ddevic=0x71;
      OS.dcb.dunit=1;
      OS.dcb.dcomnd='R';
      OS.dcb.dstats=0x40;
      OS.dcb.dbuf=recv_buffer;
      OS.dcb.dbyt=bw;
      OS.dcb.daux=bw;
      siov();
      ShowPLATO((padByte *)recv_buffer, bw);
      bw=0;
      trip=more;                  // keep polling if data is still waiting
    }
  
  PIA.pactl |= 1;
}

/**
 * io_done() - Called to close I/O
 */
void io_done(void)
{
  ShowPLATO("\r\nDISCONNECTED.\r\n",17);
  OS.dcb.ddevic=0x71;
  OS.dcb.dunit=1;
  OS.dcb.dcomnd='C';
  OS.dcb.dstats=0x00;
  OS.dcb.dbuf=0;
  OS.dcb.dbyt=0;
  OS.dcb.daux=0;
  siov();

  // Reset FujiNet
  OS.dcb.ddevic=0x70;
  OS.dcb.dunit=1;
  OS.dcb.dcomnd=0xFF;
  OS.dcb.dstats=0x00;
  OS.dcb.dbuf=0;
  OS.dcb.dtimlo=0x0f;
  OS.dcb.dbyt=0;
  OS.dcb.daux=0;
  siov();

  // Remember the server and the VBXE position for next time
#ifndef DEMO
  connect_save_settings();
#endif

  // Wait a few seconds.
  OS.rtclok[0]=OS.rtclok[1]=OS.rtclok[2]=0;
  while (OS.rtclok[1]<2) { }

  asm("JMP $E477"); // Do coldstart.
}
