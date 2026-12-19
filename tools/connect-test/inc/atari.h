#include <stdint.h>
struct dcb_t { uint8_t ddevic,dunit,dcomnd,dstats; void*dbuf; uint8_t dtimlo; uint16_t dbyt; union{uint16_t daux; struct{uint8_t daux1,daux2;};}; };
struct os_t { struct dcb_t dcb; };
extern struct os_t OS;
