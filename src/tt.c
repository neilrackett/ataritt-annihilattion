/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * The machine through STDL (see tt.h): its 640x480 screen in 16
 * colours (STDL_RESPONSIVE_WIDE: TT Medium on a TT, its own 640x480 on
 * a Falcon), three pages flipped by STDL_Flip, its keyboard and mouse
 * as events, and DMA sound as STDL plays it.
 */
#include <string.h>
#include <mint/osbind.h>
#include <mint/cookie.h>
#include <mint/falcon.h>
#include <stdl/stdl.h>
#include <stdl/stdl_responsive.h>
#include "tt.h"

/* The megabytes a Falcon must have free in one block at start: the three
 * screens, the data and mission 3, as measured, with room to spare */
#define FALCON_MEGABYTES 6
#define STR_(x) #x
#define STR(x) STR_(x)

volatile int16_t mouse_x = 320, mouse_y = 240;
volatile uint8_t mouse_buttons;
uint8_t *tt_back, *tt_front;
uint8_t* tt_screens[NSCREENS];
int tt_plays_6258;
static STDL_Surface* screen;
static int falcon;
static uint32_t old_cacr;
static int cacr_set;               /* old_cacr to put back at the end */
static uint16_t shown_palette[16]; /* the colours tt_set_palette() last set */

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

void* tt_alloc_st(int32_t bytes) {
    long p = (long)Mxalloc(bytes, 0);
    return p > 0 ? (void*)p : 0;
}

void* tt_alloc_any(int32_t bytes) {
    long p = (long)Mxalloc(bytes, 3);
    return p > 0 ? (void*)p : 0;
}

void tt_free(void* p) {
    if (p)
        (void)Mfree(p);
}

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
    return ((m & (STDL_KMOD_LSHIFT | STDL_KMOD_RSHIFT)) ? 1 : 0) |
           ((m & (STDL_KMOD_LCTRL | STDL_KMOD_RCTRL)) ? 2 : 0) |
           ((m & (STDL_KMOD_LALT | STDL_KMOD_RALT)) ? 4 : 0);
}

void tt_set_palette(const uint16_t* pal) {
    STDL_Colour c[16];
    int i;
    memcpy(shown_palette, pal, sizeof shown_palette);
    /* 0x0RGB, four bits a gun, as STDL's eight: n * 17 gives the same
     * four back on a TT and the converter's six on a Falcon */
    for (i = 0; i < 16; i++) {
        c[i].r = (uint8_t)((pal[i] >> 8 & 15) * 17);
        c[i].g = (uint8_t)((pal[i] >> 4 & 15) * 17);
        c[i].b = (uint8_t)((pal[i] & 15) * 17);
        c[i].unused = 0;
    }
    STDL_SetColours(screen, c, 0, 16);
}

void tt_get_palette(uint16_t* pal) {
    memcpy(pal, shown_palette, sizeof shown_palette);
}

void tt_flip(void) {
    tt_front = tt_back;
    STDL_Flip();
    tt_back = (uint8_t*)screen->pixels;
    pump();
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
    tt_plays_6258 = !falcon;
    /* supervisor mode from here, until STDL_Quit() */
    if (STDL_Init(STDL_INIT_VIDEO | STDL_INIT_AUDIO) < 0) {
        tt_sorry(STDL_GetError());
        return 0;
    }
    /* keys with their characters, and repeated while held, as TOS's were */
    STDL_EnableUNICODE(1);
    STDL_EnableKeyRepeat((int)(rate >> 8 & 0xFF) * 20, (int)(rate & 0xFF) * 20);
    __asm__ __volatile__("movec %%cacr,%0" : "=d"(old_cacr));
    cacr_set = 1;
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
    if (cacr_set)
        __asm__ __volatile__("movec %0,%%cacr" ::"d"(old_cacr | 0x0808UL));
    cacr_set = 0;
    STDL_Quit();
    screen = 0;
    while (Cconis())
        (void)Cnecin();
}

/* ------------------------------------------------------------ sound */

static const int rates[4] = {6258, 12517, 25033, 50066};

void tt_sound_play(const int8_t* start, int32_t len, int rate) {
    (void)STDL_PlaySample(start, (uint32_t)len, rates[rate & 3]);
}

void tt_sound_stop(void) {
    STDL_StopSample();
}

int tt_sound_busy(void) {
    /* a sample, or the narration through the ring (snd.c) */
    return STDL_SamplePlaying() || STDL_GetAudioStatus() == STDL_AUDIO_PLAYING;
}
