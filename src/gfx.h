/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * Drawing on the 640x480 screen in 16 colours and on the engine's own
 * buffers: 4 interleaved planes, 16-pixel groups of four words, drawn
 * through STDL surfaces over each (gfx.c), but the units' sprites and the
 * text, which are the engine's own routines. Sprites are the converter's
 * masked format (data.h); every routine clips to the current clip
 * rectangle, whose left and right edges fall on 16-pixel group boundaries.
 */
#ifndef GFX_H
#define GFX_H

#include <stdint.h>

/* Palette entries the engine names (the converter fixes them) */
enum {
    C_BLACK = 0,
    C_BLUE = 1,
    C_RED = 2,
    C_YELLOW = 3,
    C_GREEN = 4,
    C_LGREY = 12,
    C_GREY = 13,
    C_SILVER = 14,
    C_WHITE = 15
};

/// Sets the rectangle drawing keeps to.
///
/// @param x0 the left edge, a multiple of 16
/// @param y0 the top edge
/// @param x1 the right edge, inclusive; x1 + 1 a multiple of 16
/// @param y1 the bottom edge, inclusive
void gfx_clip(int x0, int y0, int x1, int y1);

/// Sets the clip rectangle to the whole screen.
void gfx_clip_full(void);

/// Draws a masked sprite.
///
/// @param scr what is drawn on: a screen, or a buffer gfx_target() named
/// @param spr the sprite, in the converter's format (data.h)
/// @param x where the sprite's origin goes, pixels
/// @param y where the sprite's origin goes, pixels
void gfx_sprite(uint8_t* scr, const int16_t* spr, int x, int y);

/// Draws a unit being built: the part not yet built as a green nanolathe
/// frame through a checker, the rest as the sprite.
///
/// @param scr what is drawn on
/// @param spr the sprite
/// @param x where its origin goes, pixels
/// @param y where its origin goes, pixels
/// @param built256 how much is built, 0 to 256, from the bottom up
void gfx_sprite_nano(uint8_t* scr, const int16_t* spr, int x, int y, int built256);

/// Draws a sprite's shape in one colour through a checker, for placing buildings
/// and the flash of a paralyzed unit.
///
/// @param scr what is drawn on
/// @param spr the sprite
/// @param x where its origin goes, pixels
/// @param y where its origin goes, pixels
/// @param colour a palette entry
void gfx_sprite_tint(uint8_t* scr, const int16_t* spr, int x, int y, int colour);

/// Forgets the sprites gfx_sprite_tint() and gfx_sprite_nano() made STDL's,
/// before the memory they were made from is freed or used again.
void gfx_forget_sprites(void);

/// Copies an unmasked picture onto the screen, rows off the screen left out.
/// A buffer gfx_target() named is copied from with gfx_copy() instead.
///
/// @param scr the screen
/// @param src the picture, interleaved planes
/// @param x its left edge, a multiple of 16
/// @param y its top edge
/// @param groups its width in 16-pixel groups
/// @param rows its height
void gfx_image(uint8_t* scr, const uint16_t* src, int x, int y, int groups, int rows);

/// Fills a rectangle, clipped.
///
/// @param scr what is drawn on
/// @param x0 the left edge
/// @param y0 the top edge
/// @param x1 the right edge, inclusive
/// @param y1 the bottom edge, inclusive
/// @param colour a palette entry
void gfx_fill(uint8_t* scr, int x0, int y0, int x1, int y1, int colour);

/// Sets one pixel, when it is inside the clip rectangle.
///
/// @param scr what is drawn on
/// @param x the pixel's x
/// @param y the pixel's y
/// @param colour a palette entry
void gfx_pixel(uint8_t* scr, int x, int y, int colour);

/// Draws a line between two points, both ends included, clipped; a line
/// longer than 1200 pixels across or down is not drawn.
///
/// @param scr what is drawn on
/// @param x0 one end's x
/// @param y0 one end's y
/// @param x1 the other end's x
/// @param y1 the other end's y
/// @param colour a palette entry
void gfx_line(uint8_t* scr, int x0, int y0, int x1, int y1, int colour);

/// Draws a rectangle's edges, one pixel wide, clipped.
///
/// @param scr what is drawn on
/// @param x0 the left edge
/// @param y0 the top edge
/// @param x1 the right edge, inclusive
/// @param y1 the bottom edge, inclusive
/// @param colour a palette entry
void gfx_rect(uint8_t* scr, int x0, int y0, int x1, int y1, int colour);

/// Copies a rectangle between two screen-sized buffers, widened to whole
/// 16-pixel groups and kept to the screen.
///
/// @param dst the buffer copied to
/// @param src the buffer copied from
/// @param x0 the left edge
/// @param y0 the top edge
/// @param x1 the right edge, inclusive
/// @param y1 the bottom edge, inclusive
void gfx_copy_rect(uint8_t* dst, const uint8_t* src, int x0, int y0, int x1, int y1);

/// Names a buffer drawn on, which gets STDL surfaces over it; the screen's
/// pages need no naming.
///
/// @param p the buffer, interleaved planes, w / 2 bytes a row
/// @param w its width, pixels, a multiple of 16
/// @param h its height, rows
void gfx_target(uint8_t* p, int w, int h);

/// Gives up the surfaces gfx_target() made for a buffer, before it is freed.
///
/// @param p the buffer
void gfx_untarget(uint8_t* p);

/// Copies whole groups between two buffers gfx_target() named (or the
/// screen's pages), unclipped but by the buffers' edges.
///
/// @param dst the buffer copied to
/// @param dx where in it, a multiple of 16
/// @param dy where in it
/// @param src the buffer copied from
/// @param sx where in it, a multiple of 16
/// @param sy where in it
/// @param w the width, a multiple of 16
/// @param h the height
void gfx_copy(uint8_t* dst, int dx, int dy, uint8_t* src, int sx, int sy, int w, int h);

/// Holds the copies from src to dst that follow, for one call of STDL's
/// until gfx_batch_end(): many short copies cost less than as many calls.
///
/// @param dst the buffer copied to
/// @param src the buffer copied from
void gfx_batch(uint8_t* dst, uint8_t* src);

/// Makes the copies gfx_batch() held.
void gfx_batch_end(void);

/// A copy gfx_batch() holds: STDL_RectAt's layout.
typedef struct {
    int16_t sx, sy;
    uint16_t w, h;
    int16_t x, y;
} gfx_rect_at;

#define GFX_BATCH 256
extern gfx_rect_at gfx_batch_list[GFX_BATCH];
extern int gfx_batch_n;
extern int16_t gfx_batch_up[]; ///< the copy last held at each destination group

/// Makes the copies held so far, and goes on holding.
void gfx_batch_flush(void);

/// Holds a copy for the batch gfx_batch() opened: as gfx_copy() between
/// its two buffers, without a call. A copy that carries on down from one
/// held already, as wide and from the same place, makes that one taller, so
/// the copies are not made in the order given: no copy may read what another
/// writes, as none of the game's batches does.
static inline void gfx_batch_add(int dx, int dy, int sx, int sy, int w, int h) {
    int k = gfx_batch_up[dx >> 4];
    gfx_rect_at* a = &gfx_batch_list[k];
    if (k < gfx_batch_n && a->x == dx && a->sx == sx && a->w == w && a->y + a->h == dy && a->sy + a->h == sy) {
        a->h = (uint16_t)(a->h + h);
        return;
    }
    if (gfx_batch_n == GFX_BATCH)
        gfx_batch_flush();
    gfx_batch_up[dx >> 4] = (int16_t)gfx_batch_n;
    a = &gfx_batch_list[gfx_batch_n++];
    a->sx = (int16_t)sx;
    a->sy = (int16_t)sy;
    a->w = (uint16_t)w;
    a->h = (uint16_t)h;
    a->x = (int16_t)dx;
    a->y = (int16_t)dy;
}

/// A run of pixels: len from x, y, across for gfx_hspans(), down for
/// gfx_vspans(); STDL_Span's layout.
typedef struct {
    int16_t x, y, len;
} gfx_span;

/// Draws runs of pixels in one colour, clipped, in one call of STDL's:
/// the same pixels as a gfx_fill() a run.
///
/// @param scr what is drawn on
/// @param s the runs
/// @param n how many
/// @param colour a palette entry
void gfx_hspans(uint8_t* scr, const gfx_span* s, int n, int colour);

/// As gfx_hspans(), the runs going down.
void gfx_vspans(uint8_t* scr, const gfx_span* s, int n, int colour);

/// A pixel's place: STDL_Point's layout.
typedef struct {
    int16_t x, y;
} gfx_point;

/// Sets pixels, a colour each, clipped, in list order, in one call of
/// STDL's: the same pixels as a gfx_pixel() each.
///
/// @param scr what is drawn on
/// @param p the pixels
/// @param colours their palette entries
/// @param n how many
void gfx_points(uint8_t* scr, const gfx_point* p, const uint8_t* colours, int n);

/// Names the mission's tiles, for gfx_terrain(), which copies them from
/// surfaces over them.
///
/// @param tiles the tiles, 512 bytes each
/// @param ntiles how many, at most 3072
void gfx_tileset(const uint8_t* tiles, int ntiles);

/// Sets the font text is drawn in.
///
/// @param font the converter's font: line height, glyph offsets, glyphs
void gfx_set_font(const uint8_t* font);

/// Draws a line of text with the font's dark outline, clipped.
///
/// @param scr what is drawn on
/// @param x the left edge of the first letter
/// @param y the text's top
/// @param s the text; characters below 32 are left out
/// @param colour the letters' palette entry
/// @return the text's width, pixels
int gfx_text(uint8_t* scr, int x, int y, const char* s, int colour);

/// Measures a line of text.
///
/// @param s the text
/// @return its width, pixels
int gfx_text_width(const char* s);

/// Gives the height of a line of text.
///
/// @return pixels from one line's top to the next's
int gfx_line_height(void);

/// Draws text wrapped at word breaks into a box; & and a letter (Y, R, G, B,
/// W) change the colour as TA's briefings do, until the next line.
///
/// @param scr what is drawn on
/// @param x the box's left edge
/// @param y the box's top
/// @param w the box's width, pixels
/// @param s the text, lines broken by \n
/// @param colour the text's palette entry where no code sets another
/// @return the height the text took, pixels
int gfx_text_box(uint8_t* scr, int x, int y, int w, const char* s, int colour);

/// Holds terrain from gfx_tileset()'s tiles, 32x32, unclipped, until
/// gfx_terrain_flush() draws it.
///
/// @param scr what is drawn on
/// @param tilemap each map tile's tile, tw a row
/// @param tw the tile map's width, tiles
/// @param camx the battlefield x at the area's left edge, a multiple of 16
/// @param camy the battlefield y at the area's top
/// @param vx the area's left edge on scr, a multiple of 16
/// @param vy the area's top on scr
/// @param vw the area's width, a multiple of 16
/// @param vh the area's height
void gfx_terrain(uint8_t* scr, const uint16_t* tilemap, int tw, int camx, int camy, int vx, int vy, int vw, int vh);

/// Draws the terrain gfx_terrain() held, a call of STDL's for each surface
/// of tiles.
///
/// @param scr what it was held for
void gfx_terrain_flush(uint8_t* scr);

#endif
