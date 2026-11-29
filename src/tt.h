/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * The machine as the game uses it, through STDL (extern/stdl): 640x480 in
 * 16 colours, 4 interleaved planes (TT Medium on a TT, the same picture on
 * a Falcon), three screens flipped in turn, the 200 Hz system clock, the
 * keyboard and the mouse, and DMA sound looping the mixer's ring. The films'
 * mode alone is set here, not through STDL. The whole program runs in
 * supervisor mode from tt_init(), which STDL_Init() enters. A Falcon is an
 * experiment: STDL sets its mode and routes its sound, and the rest of the
 * game does not know which machine it is on.
 */
#ifndef TT_H
#define TT_H

#include <stdint.h>

#define SCREEN_W 640
#define SCREEN_H 480
#define LINE_BYTES 320
#define SCREEN_BYTES (LINE_BYTES * SCREEN_H)

/* The 200 Hz clock TOS keeps at 0x4BA */
#define HZ200 (*(volatile uint32_t*)0x4BAUL)

/* The mouse as STDL last reported it: the pointer is kept on the screen */
extern int16_t mouse_x, mouse_y;
extern uint8_t mouse_buttons; /* bit 0 left, bit 1 right */

/// Takes the machine over: checks it is a TT (or a Falcon with a colour
/// monitor and the memory), starts STDL, which enters supervisor mode and
/// takes the keyboard and mouse, switches the caches on, and sets 640x480 in
/// 16 colours on three screens; tells the player why and waits for a key
/// when the machine cannot run it.
///
/// @return 1 when the machine is ready, 0 when the program should end
int tt_init(void);

/// Gives the machine back as tt_init() found it: resolution, palette,
/// screen, caches, mouse and supervisor mode.
void tt_exit(void);

/// Takes the next key press from the keyboard, without waiting.
///
/// @return (scan code << 8) | ASCII, or 0 when no key was pressed
uint16_t tt_key(void);

/// Reads the keys held down that change others.
///
/// @return bit 0 either Shift, bit 1 Control, bit 2 Alternate
int tt_shift(void);

/* Three screens in ST-RAM, STDL's pages: draw into tt_back, then tt_flip()
 * shows it from the next vertical blank and hands back the page shown two
 * flips ago, waiting only when frames are quicker than the display. The
 * screens come round in turn. */
#define NSCREENS 3
extern uint8_t *tt_back, *tt_front;
extern uint8_t* tt_screens[NSCREENS];

/// Shows tt_back from the next vertical blank, makes it tt_front, sets
/// tt_back to the next page, and reads what the keyboard and mouse did.
void tt_flip(void);

/// Sets the 16 colours, from the next tt_flip(): they change with the
/// screen drawn for them, a black frame between the two.
///
/// @param pal 16 colours, 4 bits a gun: 0x0RGB
void tt_set_palette(const uint16_t* pal);

/// Reads the 16 colours shown.
///
/// @param[out] pal 16 colours, 4 bits a gun: 0x0RGB
void tt_get_palette(uint16_t* pal);

/// Allocates ST-RAM, the only memory the video and DMA sound can read.
///
/// @param bytes the size wanted
/// @return the block, on a 16-byte boundary, or null when there is not enough
void* tt_alloc_st(int32_t bytes);

/// Allocates memory, TT-RAM when there is enough of it, else ST-RAM.
///
/// @param bytes the size wanted
/// @return the block, on a 16-byte boundary, or null when there is not enough
void* tt_alloc_any(int32_t bytes);

/// Frees a block from tt_alloc_st() or tt_alloc_any().
///
/// @param p the block; null does nothing
void tt_free(void* p);

/// Calls a function on a stack whose pointer is on a 16-byte boundary. TOS
/// may start the program with it on any even address, and a long pushed or
/// saved there would straddle two of the bus's.
///
/// @param fn the function
/// @return what it returns
int tt_call_aligned(int (*fn)(void));

/// Plays signed 8-bit mono samples through DMA sound over and over, until
/// stopped, stopping whatever played (STDL_PlaySampleLoop).
///
/// @param start the first sample, in ST-RAM
/// @param len the number of samples, even
/// @param hz a DMA rate a Falcon has too: 12517
void tt_sound_loop(const int8_t* start, int32_t len, int hz);

/// Tells where DMA sound plays (STDL_SamplePosition).
///
/// @return the sample it reads, from the start; 0 when it plays nothing
int32_t tt_sound_pos(void);

/// Stops DMA sound.
void tt_sound_stop(void);

/// Shows the films' mode, 256 colours in 8 interleaved planes on the front
/// screen, cleared to black: TT low resolution (320x480), or the same on a
/// Falcon's VGA monitor; on a Falcon's RGB monitor or TV, 320x240. It is set
/// here, not through STDL, and put back by tt_film_end().
///
/// @return the screen's lines for each of a film's: 2 in 320x480, 1 in
/// 320x240; 0 when the mode cannot be set
int tt_film_mode(void);

/// Sets the films' 256 colours.
///
/// @param pal 256 colours, 4 bits a gun: 0x0RGB; null for black
void tt_film_palette(const uint16_t* pal);

/// Goes back from the films' mode to 640x480 in 16 colours, black.
void tt_film_end(void);

/// Tells the player on the console why the game stops, before or after its
/// screens, and waits for a key.
///
/// @param why words to follow "Sorry, AnnihilaTTion ", such as "needs a 68030"
void tt_sorry(const char* why);

#endif
