#include <stdint.h>
#include "protocol.h"
#include "screen.h"
extern const unsigned char demo_stream[]; extern const unsigned int demo_len;
void *sdlst_save; uint8_t running=1;
void touch_allow(padBool a){(void)a;}
void io_send_byte(uint8_t b){(void)b;}
int main(void){ screen_init(); InitPAD(); screen_splash(); ShowPLATO((padByte*)demo_stream, demo_len); return 0; }
