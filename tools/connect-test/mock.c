#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "atari.h"
struct os_t OS; uint8_t vbxe_top_margin=7; uint8_t touch_driver=1;
const char *touch_driver_name(unsigned char d){return "ST mouse";}
static char store[2][9][65]; static int present[2][9]; static int curkey, curmode, cur; int sd=1;
static const char *keys; static int kp; static char screen[8192]; static int sp;
void siov(void){
  uint8_t *b=OS.dcb.dbuf;
  if(!sd){OS.dcb.dstats=138;return;}
  switch(OS.dcb.dcomnd){
  case 0xDC: { unsigned cr=b[0]|b[1]<<8; cur = cr==0xA8A8?0:(cr==0x5650?1:-1); if(cur<0||b[2]!=1){printf("BAD OPEN %04X\n",cr);cur=0;} curkey=b[3]; curmode=b[4]; OS.dcb.dstats= (curmode==0 && !present[cur][curkey])?144:1; break; }
  case 0xDD: { int n=strlen(store[cur][curkey]); b[0]=n; b[1]=0; memcpy(b+2,store[cur][curkey],n); OS.dcb.dstats=1; break; }
  case 0xDE: { memcpy(store[cur][curkey],b,64); store[cur][curkey][OS.dcb.daux]=0; present[cur][curkey]=1; OS.dcb.dstats=1; break; }
  }
}
uint8_t io_init(const char*url){ printf("[io_init %s]\n",url); return 1; }
void clrscr(void){sp=0;} void cputs(const char*s){sp+=sprintf(screen+sp,"%s",s);} void cputc(char c){screen[sp++]=c;screen[sp]=0;}
char cgetc(void){ return keys[kp]?keys[kp++]:0x9B; }
void revers(int r){cputs(r?"<":">");} void gotoxy(int x,int y){cputs("\n");} void gotox(int x){} int wherex(void){return 0;} void cclear(int n){while(n-->0)cputc(' ');} void cursor(int c){}
void connect_menu(void); void connect_save_settings(void);
int main(void){
  /* an SD card written by v0.3-0.8 (old creator $5650) */
  strcpy(store[1][0],"1;2;9;0"); present[1][0]=1;
  strcpy(store[1][1],"IRATA.ONLINE|irata.online|8005"); present[1][1]=1;
  strcpy(store[1][2],"CYBER1|cyberserv.org|8005"); present[1][2]=1;
  strcpy(store[1][3],"Home|192.168.1.50|8005"); present[1][3]=1;
  for(int k=4;k<=8;k++){store[1][k][0]=0;present[1][k]=1;}
  keys="\x9b"; kp=0;
  connect_menu(); screen[sp]=0; puts(screen);
  printf("margin=%u mouse=%u\n",vbxe_top_margin,touch_driver);
  for(int k=0;k<9;k++) if(present[0][k]) printf("new key %d = '%s'\n",k,store[0][k]);
  /* second boot: reads the new ID only */
  memset(present[1],0,sizeof present[1]);
  vbxe_top_margin=7; keys="\x9b"; kp=0; connect_menu();
  printf("second boot margin=%u\n",vbxe_top_margin);
  return 0;
}
