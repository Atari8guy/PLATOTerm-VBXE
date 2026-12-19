#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "protocol.h"
padPt TTYLoc; unsigned char CharWide=8, CharHigh=16;
unsigned char fontm23[768];
static const char *mn[]={"W","E","R","I"};
void screen_clear(void){printf("CLEAR\n");}
void screen_wait(void){}
void screen_beep(void){}
void screen_block_draw(padPt*a,padPt*b){printf("BLOCK %s %d %d %d %d\n",mn[CurMode],a->x,a->y,b->x,b->y);}
void screen_dot_draw(padPt*a){printf("DOT %s %d %d\n",mn[CurMode],a->x,a->y);}
void screen_line_draw(padPt*a,padPt*b){printf("LINE %s %d %d %d %d\n",mn[CurMode],a->x,a->y,b->x,b->y);}
void screen_char_draw(padPt*c,unsigned char*ch,unsigned char n){printf("TEXT %s M%d B%d %d %d %d ",mn[CurMode],CurMem,ModeBold,c->x,c->y,n);for(int i=0;i<n;i++)printf("%02X",ch[i]);printf("\n");}
void screen_tty_char(padByte c){printf("TTY %02X\n",c);}
void screen_char_loaded(uint8_t n,const uint8_t*r){printf("CHARLOAD %d",n);for(int i=0;i<16;i++)printf(" %02X",r[i]);printf("\n");}
void touch_allow(padBool a){}
void io_send_byte(uint8_t b){}
int main(int c,char**v){FILE*f=fopen(v[1],"rb");static unsigned char b[65536];int n=fread(b,1,sizeof b,f);InitPAD();ShowPLATO(b,n);return 0;}
