#define CH_ENTER 0x9B
#define CH_ESC 0x1B
#define CH_DEL 0x7E
#define CH_CURS_UP 0x1C
#define CH_CURS_DOWN 0x1D
void clrscr(void); void cputs(const char*); void cputc(char); char cgetc(void);
void revers(int); void gotoxy(int,int); void gotox(int); int wherex(void); void cclear(int); void cursor(int);
#define utoa(v,b,r) (sprintf(b,"%u",(unsigned)(v)),b)
#include <stdio.h>
