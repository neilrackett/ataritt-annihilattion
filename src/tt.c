/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * The machine through STDL (see tt.h): its 640x480 screen in 16
 * colours (STDL_RESPONSIVE_WIDE: TT Medium on a TT, its own 640x480 on
 * a Falcon), three pages flipped by STDL_Flip, its keyboard and mouse
 * as events, and DMA sound looping the mixer's ring. The films' mode
 * alone is set here, on STDL's front page, and put back after.
 */
#include <string.h>
#include <mint/osbind.h>
#include <mint/cookie.h>
#include <mint/falcon.h>
#include <stdl/stdl.h>
#include <stdl/stdl_responsive.h>
#include "tt.h"

#define TT_SHIFT (*(volatile uint16_t*)0xFFFF8262UL)
#define TT_PALETTE ((volatile uint16_t*)0xFFFF8400UL)
#define TT_MODE_LOW 0x0700
#define FALCON_PALETTE ((volatile uint32_t*)0xFFFF9800UL)
/* Where a Falcon's VIDEL begins and ends its vertical blank, and its
 * picture's first line and the line after its last */
#define VIDEL_VBB (*(volatile uint16_t*)0xFFFF82A4UL)
#define VIDEL_VBE (*(volatile uint16_t*)0xFFFF82A6UL)
#define VIDEL_VDB (*(volatile uint16_t*)0xFFFF82A8UL)
#define VIDEL_VDE (*(volatile uint16_t*)0xFFFF82AAUL)

/* The megabytes a Falcon must have free in one block at start: the three
 * screens, the data and mission 3, as measured, with room to spare */
#define FALCON_MEGABYTES 6
#define STR_(x) #x
#define STR(x) STR_(x)

int16_t mouse_x, mouse_y;
uint8_t mouse_buttons;
uint8_t *tt_back, *tt_front;
uint8_t* tt_screens[NSCREENS];
static STDL_Surface* screen;
static int falcon;
static uint32_t old_cacr;
static uint16_t shown_palette[16]; /* the colours on show */
static uint16_t next_palette[16];  /* tt_set_palette()'s, for the next tt_flip() */
static int palette_waits;

/* Keys pressed since the game last asked, as tt_key() gives them */
#define KEYS 16
static uint16_t keys[KEYS];
static unsigned key_in, key_out;

void tt_sorry(const char* why) {
    /* a 40-column console cuts long lines off: they wrap while this writes */
    (void)Cconws("\033v\r\nSorry, AnnihilaTTion ");
    (void)Cconws(why);
    (void)Cconws(".\r\nPress a key.\r\n\033w");
    (void)Cnecin();
}

/* TOS gives blocks on any even address, so a block is taken 16 bytes
 * longer and moved up to the next 16: its longs never straddle two of the
 * bus's, nor its rows the cache's lines. The byte before it says how far it
 * was moved. */
static void* aligned_block(long p) {
    uint8_t* a;
    if (p <= 0)
        return 0;
    a = (uint8_t*)((p + 16) & ~15L);
    a[-1] = (uint8_t)(a - (uint8_t*)p);
    return a;
}

void* tt_alloc_st(int32_t bytes) {
    return aligned_block((long)Mxalloc(bytes + 16, 0));
}

void* tt_alloc_any(int32_t bytes) {
    return aligned_block((long)Mxalloc(bytes + 16, 3));
}

void tt_free(void* p) {
    if (p)
        (void)Mfree((uint8_t*)p - ((uint8_t*)p)[-1]);
}

/* Rounds the stack pointer down to 16 bytes, keeping the old one on the
 * new stack, calls the function, and puts the old one back */
__asm__("    .text\n"
        "    .globl tt_call_aligned\n"
        "tt_call_aligned:\n"
        "    move.l 4(%sp),%a0\n"
        "    move.l %sp,%a1\n"
        "    move.l %sp,%d0\n"
        "    and.l #-16,%d0\n"
        "    move.l %d0,%sp\n"
        "    move.l %a1,-(%sp)\n"
        "    jsr (%a0)\n"
        "    move.l (%sp),%sp\n"
        "    rts\n");

/* What STDL has seen of the keyboard and the mouse: keys into keys[], the
 * pointer and its buttons into mouse_x, mouse_y and mouse_buttons */
static void pump(void) {
    STDL_Event e;
    int x, y;
    uint8_t b;
    while (STDL_PollEvent(&e))
        if (e.type == STDL_KEYDOWN && key_in - key_out < KEYS)
            keys[key_in++ % KEYS] =
                (uint16_t)(e.key.keysym.scancode << 8 | (e.key.keysym.unicode & 0xFF));
    b = STDL_GetMouseState(&x, &y);
    mouse_x = (int16_t)x;
    mouse_y = (int16_t)y;
    mouse_buttons = (uint8_t)((b & 1 << (STDL_BUTTON_LEFT - 1) ? 1 : 0) |
                              (b & 1 << (STDL_BUTTON_RIGHT - 1) ? 2 : 0));
}

uint16_t tt_key(void) {
    pump();
    return key_in == key_out ? 0 : keys[key_out++ % KEYS];
}

int tt_shift(void) {
    uint16_t m = STDL_GetModState();
    return (m & STDL_KMOD_SHIFT ? 1 : 0) | (m & STDL_KMOD_CTRL ? 2 : 0) | (m & STDL_KMOD_ALT ? 4 : 0);
}

/* A gun of a 0x0RGB colour (shift 8, 4 or 0) at 8 bits: n * 17 gives the
 * same four back on a TT and the converter's six on a Falcon */
static uint8_t gun(uint16_t c, int shift) {
    return (uint8_t)((c >> shift & 15) * 17);
}

/* The 16 colours (0x0RGB), or black for null, as STDL sets them */
static void set_colours(const uint16_t* pal) {
    STDL_Colour c[16];
    int i;
    for (i = 0; i < 16; i++) {
        uint16_t v = pal ? pal[i] : 0;
        c[i].r = gun(v, 8);
        c[i].g = gun(v, 4);
        c[i].b = gun(v, 0);
        c[i].unused = 0;
    }
    STDL_SetColours(screen, c, 0, 16);
}

void tt_set_palette(const uint16_t* pal) {
    memcpy(next_palette, pal, sizeof next_palette);
    palette_waits = 1;
}

void tt_get_palette(uint16_t* pal) {
    memcpy(pal, shown_palette, sizeof shown_palette);
}

void tt_flip(void) {
    tt_front = tt_back;
    if (palette_waits) {
        /* new colours come with the page drawn for them: black from one
         * blank, as the page is asked for, and the colours from the next,
         * which shows it, so that neither page shows in the other's
         * colours */
        STDL_WaitVBL();
        set_colours(0);
        STDL_Flip();
        STDL_WaitVBL();
        set_colours(next_palette);
        memcpy(shown_palette, next_palette, sizeof shown_palette);
        palette_waits = 0;
    } else {
        /* STDL's third page: it waits only for the last page asked for to
         * be shown, so every page drawn is seen, in turn */
        STDL_Flip();
    }
    tt_back = (uint8_t*)screen->pixels;
    pump();
}

/* ------------------------------------------------------------ the films' mode */

static uint16_t film_had_shift;          /* a TT's mode and bank before a film */
static int16_t film_had_mode;            /* a Falcon's */
static uint16_t film_had_vdb, film_had_vde; /* and its picture's lines, as STDL opened them */

/* A Falcon's picture on RGB or a TV opened 40 half-lines at each end, as its
 * overscan modes have it: 320x200 made 240 lines tall. NTSC has too few lines
 * below the picture, and there it moves up into the lines above instead.
 * 0 when a mode leaves no room for it. */
static int open_window(void) {
    int vdb = (VIDEL_VDB & 0x7FF) - 40, vde = (VIDEL_VDE & 0x7FF) + 40;
    int vbb = VIDEL_VBB & 0x7FF, vbe = VIDEL_VBE & 0x7FF;
    if (vde > vbb) {
        vdb -= vde - vbb;
        vde = vbb;
    }
    if (vdb < vbe)
        return 0;
    VIDEL_VDB = (uint16_t)vdb;
    VIDEL_VDE = (uint16_t)vde;
    return 1;
}

/* The films play in 256 colours on STDL's front page, which is the size of
 * TT medium's: in 320x480, the TT's own TT low or a Falcon's on VGA, a film
 * line on every other line; on a Falcon's RGB or TV in 320x240, its 200 lines
 * opened to 240, a film line on each */
int tt_film_mode(void) {
    int rgb = falcon && VgetMonitor() != MON_VGA;
    memset(tt_front, 0, SCREEN_BYTES);
    STDL_WaitVBL();
    tt_film_palette(0);
    if (!falcon) {
        film_had_shift = TT_SHIFT;
        TT_SHIFT = TT_MODE_LOW;
        return 2;
    }
    film_had_mode = VsetMode(-1);
    film_had_vdb = VIDEL_VDB;
    film_had_vde = VIDEL_VDE;
    (void)VsetScreen(tt_front, tt_front, 3, rgb ? COL40 | BPS8 | (film_had_mode & PAL) : VGA | COL40 | BPS8);
    STDL_WaitVBL();
    if (rgb && !open_window()) {
        tt_film_end();
        return 0;
    }
    return rgb ? 1 : 2;
}

void tt_film_palette(const uint16_t* pal) {
    int i;
    for (i = 0; i < 256; i++) {
        uint16_t c = pal ? pal[i] : 0;
        if (falcon) {
            /* 6 bits a gun, 0xRRGG00BB */
            FALCON_PALETTE[i] = (uint32_t)(gun(c, 8) & 0xFC) << 24 | (uint32_t)(gun(c, 4) & 0xFC) << 16 | (gun(c, 0) & 0xFC);
        } else {
            TT_PALETTE[i] = c;
        }
    }
}

void tt_film_end(void) {
    int i;
    STDL_WaitVBL();
    tt_film_palette(0);
    if (falcon) {
        /* the mode, then the picture's lines as STDL had opened them on RGB
         * or a TV, after the blank that takes the mode */
        (void)VsetScreen(tt_front, tt_front, 3, film_had_mode);
        STDL_WaitVBL();
        VIDEL_VDB = film_had_vdb;
        VIDEL_VDE = film_had_vde;
    } else {
        TT_SHIFT = film_had_shift;
    }
    for (i = 0; i < NSCREENS; i++)
        memset(tt_screens[i], 0, SCREEN_BYTES);
    STDL_WaitVBL();
    /* the colours as they were, which the next tt_set_palette() replaces */
    set_colours(shown_palette);
}

static long cookie(long id) {
    long v = 0;
    if (Getcookie(id, &v) != C_FOUND)
        return 0;
    return v;
}

/* mintlib's start-up calls _checkcpu() before main(). Its 68020-60 library's
 * own also stops the program where there is no FPU, as on a stock Falcon;
 * the game uses no floating point, so this one, which the linker takes in
 * its place, asks only for the 68030 the game is made for. */
void _checkcpu(void);

void _checkcpu(void) {
    if (cookie(C__CPU) < 30) {
        tt_sorry("needs a 68030");
        Pterm(1);
    }
}

/* What the machine lacks for the game, as words for tt_sorry(), or null */
static const char* missing(long video) {
    if (video == 2)
        return 0;
    if (video != 3)
        return "needs a TT or a Falcon";
    if (VgetMonitor() == MON_MONO)
        return "needs a colour monitor on a Falcon";
    if ((long)Mxalloc(-1, 0) < (long)FALCON_MEGABYTES << 20)
        return "needs " STR(FALCON_MEGABYTES) "MB free RAM on a Falcon";
    return 0;
}

int tt_init(void) {
    int i;
    long video = cookie(C__VDO) >> 16;
    const char* why = missing(video);
    /* TOS's key repeat, in 50ths of a second, before STDL takes the keyboard */
    long rate = Kbrate(-1, -1);
    if (why) {
        tt_sorry(why);
        return 0;
    }
    falcon = video == 3;
    /* supervisor mode from here, until STDL_Quit() */
    if (STDL_Init(STDL_INIT_VIDEO | STDL_INIT_AUDIO) < 0) {
        tt_sorry(STDL_GetError());
        return 0;
    }
    /* keys with their characters, and repeated while held, as TOS's were */
    STDL_EnableUNICODE(1);
    STDL_EnableKeyRepeat((int)(rate >> 8 & 0xFF) * 20, (int)(rate & 0xFF) * 20);
    __asm__ __volatile__("movec %%cacr,%0" : "=d"(old_cacr));
    /* the caches on, with burst fill on a TT, whose memory does it */
    if (falcon)
        __asm__ __volatile__("move.l #0x3111,%%d0\n\tmovec %%d0,%%cacr" ::: "d0");
    else
        __asm__ __volatile__("move.l #0x3919,%%d0\n\tmovec %%d0,%%cacr" ::: "d0");
    STDL_UseResponsive(STDL_RESPONSIVE_WIDE);
    screen = STDL_SetVideoMode(SCREEN_W, SCREEN_H, 4, STDL_TRIPLEBUF);
    if (!screen || screen->w != SCREEN_W || screen->h != SCREEN_H ||
        !(screen->flags & STDL_TRIPLEBUF)) {
        tt_exit();
        tt_sorry(screen && screen->h != SCREEN_H ? "needs a 640x480 screen" : "needs more free ST-RAM");
        return 0;
    }
    /* the three pages, as the flips go round them: all black, each shown
     * once before the game draws */
    for (i = 0; i < NSCREENS; i++) {
        tt_screens[i] = (uint8_t*)screen->pixels;
        STDL_Flip();
    }
    tt_back = (uint8_t*)screen->pixels;
    tt_front = tt_screens[NSCREENS - 1];
    STDL_WarpMouse(SCREEN_W / 2, SCREEN_H / 2);
    pump();
    return 1;
}

void tt_exit(void) {
    tt_sound_stop();
    __asm__ __volatile__("movec %0,%%cacr" ::"d"(old_cacr | 0x0808UL));
    STDL_Quit();
    while (Cconis())
        (void)Cnecin();
}

/* ------------------------------------------------------------ sound */

void tt_sound_loop(const int8_t* start, int32_t len, int hz) {
    (void)STDL_PlaySampleLoop(start, (uint32_t)len, hz);
}

int32_t tt_sound_pos(void) {
    int32_t at = STDL_SamplePosition();
    return at < 0 ? 0 : at;
}

void tt_sound_stop(void) {
    STDL_StopSample();
}
