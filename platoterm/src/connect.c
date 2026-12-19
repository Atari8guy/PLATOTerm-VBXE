/**
 * PLATOTerm VBXE - connection screen
 *
 * Runs on the normal ANTIC text screen before VBXE starts.
 * Up to 8 servers (name, host, port) plus the last one used and the
 * VBXE vertical position are kept in FujiNet AppKeys on the SD card:
 *   key 0     settings  "1;<last>;<margin>;<mouse>"
 *   keys 1-8  servers   "<name>|<host>|<port>"   (empty = unused)
 * Without an SD card the defaults are used and nothing is saved.
 */

#ifndef DEMO     /* the offline demo has no connection screen */
#include <atari.h>
#include <conio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include "connect.h"
#include "io.h"
#include "sio.h"
#include "touch.h"

/* FujiNet AppKey creator ID: Atari8guy, $A8A8 ("A8"), app $01 = PLATOTerm
   VBXE. Builds up to 0.8 used the made-up $5650; settings saved there are
   copied over once (see load). */
#define CREATOR     0xA8A8u
#define CREATOR_OLD 0x5650u
#define APP_ID      0x01
static uint16_t creator = CREATOR;
#define MAXFAV    8
#define NAME_LEN  15
#define HOST_LEN  40
#define PORT_LEN  5

typedef struct {
    char name[NAME_LEN + 1];
    char host[HOST_LEN + 1];
    char port[PORT_LEN + 1];
} fav_t;

static fav_t fav[MAXFAV];
static uint8_t nfav, sel;
static uint8_t sd_state;          /* 0 unknown, 1 saving works, 2 saving failed */
extern uint8_t vbxe_top_margin;

static char url[64];
const char *connect_name;

/* ------------------------------------------------------------------ */
/* FujiNet AppKeys                                                     */
/* ------------------------------------------------------------------ */

static union {
    struct { uint16_t creator; uint8_t app, key, mode, reserved; } open;
    struct { uint16_t length; uint8_t value[64]; } read;
    struct { unsigned char value[64]; } write;
} ak;

static uint8_t ak_open(uint8_t mode, uint8_t key)
{
    ak.open.creator = creator;
    ak.open.app = APP_ID;
    ak.open.key = key;
    ak.open.mode = mode;
    ak.open.reserved = 0;
    OS.dcb.ddevic = 0x70;
    OS.dcb.dunit = 1;
    OS.dcb.dtimlo = 0x09;
    OS.dcb.dcomnd = 0xDC;
    OS.dcb.dstats = 0x80;
    OS.dcb.dbuf = &ak;
    OS.dcb.dbyt = sizeof(ak.open);
    OS.dcb.daux = 0;
    siov();
    return OS.dcb.dstats;
}

/* returns 1 and fills out (NUL-terminated) on success */
static uint8_t ak_read(uint8_t key, char *out)
{
    uint16_t len;
    if (ak_open(0, key) != 1) return 0;
    OS.dcb.ddevic = 0x70;
    OS.dcb.dunit = 1;
    OS.dcb.dtimlo = 0x09;
    OS.dcb.dcomnd = 0xDD;
    OS.dcb.dstats = 0x40;
    OS.dcb.dbuf = &ak;
    OS.dcb.dbyt = sizeof(ak.read);
    OS.dcb.daux = 0;
    siov();
    if (OS.dcb.dstats != 1) return 0;
    len = ak.read.length;
    if (len > 63) len = 63;
    memcpy(out, ak.read.value, len);
    out[len] = 0;
    return 1;
}

static void ak_write(uint8_t key, const char *s)
{
    if (sd_state == 2) return;          /* already failed: don't retry each key */
    if (ak_open(1, key) != 1) { sd_state = 2; return; }
    memset(ak.write.value, 0, sizeof(ak.write.value));
    strncpy((char *)ak.write.value, s, 63);
    OS.dcb.ddevic = 0x70;
    OS.dcb.dunit = 1;
    OS.dcb.dtimlo = 0x09;
    OS.dcb.dcomnd = 0xDE;
    OS.dcb.dstats = 0x80;
    OS.dcb.dbuf = &ak.write;
    OS.dcb.dbyt = sizeof(ak.write);
    OS.dcb.daux = strlen(s);
    siov();
    sd_state = (OS.dcb.dstats == 1) ? 1 : 2;
}

/* ------------------------------------------------------------------ */
/* Load / save                                                         */
/* ------------------------------------------------------------------ */

static char line[64];

static void set_fav(fav_t *f, const char *n, const char *h, const char *p)
{
    strncpy(f->name, n, NAME_LEN); f->name[NAME_LEN] = 0;
    strncpy(f->host, h, HOST_LEN); f->host[HOST_LEN] = 0;
    strncpy(f->port, p, PORT_LEN); f->port[PORT_LEN] = 0;
}

/* "name|host|port" -> fav; returns 1 if valid */
static uint8_t parse_fav(char *s, fav_t *f)
{
    char *h, *p;
    h = strchr(s, '|');
    if (!h) return 0;
    *h++ = 0;
    p = strchr(h, '|');
    if (!p) return 0;
    *p++ = 0;
    if (!*h) return 0;
    set_fav(f, s, h, p);
    return 1;
}

static void save_list(void);

static void load(void)
{
    uint8_t k, n;
    char *p;

    nfav = 0; sel = 0;
    if (!ak_read(0, line)) {
        /* nothing under the current ID: try the old one, then move it over */
        creator = CREATOR_OLD;
        if (!ak_read(0, line)) line[0] = 0;
    }
    if (line[0] == '1') {
        sd_state = 1;
        p = strchr(line, ';');
        if (p) {
            sel = (uint8_t)atoi(p + 1);
            p = strchr(p + 1, ';');
            if (p) {
                n = (uint8_t)atoi(p + 1);
                if (n <= 24) vbxe_top_margin = n;
                p = strchr(p + 1, ';');
                if (p) {
                    n = (uint8_t)atoi(p + 1);
                    if (n < TOUCH_DRIVERS) touch_driver = n;
                }
            }
        }
        for (k = 1; k <= MAXFAV; ++k)
            if (ak_read(k, line) && parse_fav(line, &fav[nfav])) ++nfav;
    }
    if (creator != CREATOR) {
        creator = CREATOR;
        if (nfav) { save_list(); connect_save_settings(); }
    }
    if (nfav == 0) {
        set_fav(&fav[0], "IRATA.ONLINE", "irata.online", "8005");
        set_fav(&fav[1], "CYBER1", "cyberserv.org", "8005");
        nfav = 2;
    }
    if (sel >= nfav) sel = 0;
}

static void save_list(void)
{
    uint8_t k;
    for (k = 0; k < MAXFAV; ++k) {
        line[0] = 0;
        if (k < nfav) {
            strcpy(line, fav[k].name); strcat(line, "|");
            strcat(line, fav[k].host); strcat(line, "|");
            strcat(line, fav[k].port);
        }
        ak_write(k + 1, line);
    }
}

void connect_save_settings(void)
{
    line[0] = '1'; line[1] = ';';
    utoa(sel, line + 2, 10);
    strcat(line, ";");
    utoa(vbxe_top_margin, line + strlen(line), 10);
    strcat(line, ";");
    utoa(touch_driver, line + strlen(line), 10);
    ak_write(0, line);
}

/* ------------------------------------------------------------------ */
/* UI                                                                  */
/* ------------------------------------------------------------------ */

static void draw(const char *msg)
{
    uint8_t k;
    clrscr();
    cputs("PLATOTERM VBXE 0.9        CONNECT\r\n");
    cputs("--------------------------------------\r\n\r\n");
    for (k = 0; k < nfav; ++k) {
        if (k == sel) revers(1);
        cputc('1' + k); cputc(' ');
        cputs(fav[k].name);
        cclear(NAME_LEN + 1 - (uint8_t)strlen(fav[k].name));
        cputs(fav[k].host); cputc(':'); cputs(fav[k].port);
        revers(0);
        cputs("\r\n");
    }
    for (; k < MAXFAV; ++k) cputs("\r\n");
    cputs("\r\nRETURN connect  1-8 connect  UP/DOWN\r\n");
    cputs("A add  E edit  D delete  M pointer\r\n");
    cputs("Pointer: "); cputs(touch_driver_name(touch_driver)); cputs("\r\n");
    if (sd_state == 1) cputs("Saved on the FujiNet SD card.\r\n");
    else if (sd_state == 2) cputs("Could not save: is there an SD card?\r\n");
    else cputs("\r\n");
    cputs("\r\nIn a session: SELECT+X to disconnect.\r\n");
    if (msg) { cputs("\r\n"); cputs(msg); }
}

/* line input at the bottom; returns 0 if ESC */
static uint8_t input(const char *label, char *buf, uint8_t max)
{
    uint8_t n = (uint8_t)strlen(buf);
    char c;
    gotoxy(0, 21); cclear(40);
    gotoxy(0, 21); cputs(label); cputs(buf);
    cursor(1);
    for (;;) {
        c = cgetc();
        if (c == CH_ENTER) break;
        if (c == CH_ESC) { cursor(0); return 0; }
        if (c == CH_DEL) {
            if (n) { buf[--n] = 0; gotox(wherex() - 1); cputc(' '); gotox(wherex() - 1); }
        }
        else if (c > ' ' && c < 0x7B && c != '|' && n < max) {
            buf[n++] = c; buf[n] = 0; cputc(c);
        }
    }
    cursor(0);
    return 1;
}

static void edit(uint8_t k, uint8_t is_new)
{
    static fav_t f;
    if (is_new) set_fav(&f, "", "", "8005");
    else f = fav[k];
    draw(is_new ? "Add server (ESC cancels)" : "Edit server (ESC cancels)");
    if (!input("Name: ", f.name, NAME_LEN)) return;
    if (!input("Host: ", f.host, HOST_LEN)) return;
    if (!f.host[0]) return;
    if (!input("Port: ", f.port, PORT_LEN)) return;
    if (atoi(f.port) <= 0) strcpy(f.port, "8005");
    if (!f.name[0]) strncpy(f.name, f.host, NAME_LEN);
    fav[k] = f;
    if (is_new) ++nfav;
    sel = k;
    save_list();
}

static uint8_t try_connect(void)
{
    uint8_t st;
    strcpy(url, "N:TCP://");
    strcat(url, fav[sel].host);
    strcat(url, ":");
    strcat(url, fav[sel].port);
    strcat(url, "/");
    connect_name = fav[sel].name;
    draw(0);
    cputs("\r\nConnecting to "); cputs(fav[sel].name); cputs("...");
    st = io_init(url);
    if (st == 1) {
        connect_save_settings();
        return 1;
    }
    utoa(st, line, 10);
    draw(0);
    cputs("\r\nCould not connect (error "); cputs(line);
    cputs(").\r\nCheck FujiNet's network and the host.");
    cgetc();
    return 0;
}

void connect_menu(void)
{
    char c;
    uint8_t k;

    load();
    for (;;) {
        draw(0);
        c = cgetc();
        if (c >= '1' && c < '1' + nfav) {
            sel = c - '1';
            if (try_connect()) return;
        }
        else if (c == CH_ENTER) {
            if (try_connect()) return;
        }
        else if (c == CH_CURS_UP) { if (sel) --sel; }
        else if (c == CH_CURS_DOWN) { if (sel + 1 < nfav) ++sel; }
        else if (c == 'a' || c == 'A') {
            if (nfav < MAXFAV) edit(nfav, 1);
        }
        else if (c == 'e' || c == 'E') edit(sel, 0);
        else if (c == 'm' || c == 'M') {
            if (++touch_driver >= TOUCH_DRIVERS) touch_driver = 0;
            connect_save_settings();
        }
        else if (c == 'd' || c == 'D') {
            if (nfav > 1) {
                draw("Delete this server? (Y/N)");
                c = cgetc();
                if (c == 'y' || c == 'Y') {
                    for (k = sel; k + 1 < nfav; ++k) fav[k] = fav[k + 1];
                    --nfav;
                    if (sel >= nfav) sel = nfav - 1;
                    save_list();
                }
            }
        }
    }
}
#endif /* DEMO */
