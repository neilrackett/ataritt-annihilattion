/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * Drawing on 640x480 in 16 colours (see gfx.h): through STDL's surfaces
 * over each buffer, and the units' sprites with the engine's own routine.
 */
#include <stdlib.h>
#include <string.h>
#include <stdl/stdl.h>
#include "gfx.h"
#include "tt.h"

static int cx0, cy0, cx1, cy1; /* clip rectangle, inclusive */
static int cg0, cg1;           /* clip groups, inclusive */

void gfx_clip(int x0, int y0, int x1, int y1) {
    cx0 = x0;
    cy0 = y0;
    cx1 = x1;
    cy1 = y1;
    cg0 = x0 >> 4;
    cg1 = x1 >> 4;
}

void gfx_clip_full(void) {
    gfx_clip(0, 0, SCREEN_W - 1, SCREEN_H - 1);
}

/* ------------------------------------------------------------ the buffers drawn on */

/* What the engine draws on, each with two STDL surfaces over it: one clipped
 * as gfx_clip() says, with the clip last given it, and one whole, for
 * copies, whose clip never changes. The screen's pages, and what
 * gfx_target() names. */
typedef struct {
    uint8_t* pixels;
    STDL_Surface *s, *whole;
    int16_t x0, y0, x1, y1;
} Target;
#define TARGETS 12
static Target targets[TARGETS];
static int ntargets;
static Target* last; /* the last one found */

void gfx_target(uint8_t* p, int w, int h) {
    int i;
    Target* t;
    for (i = 0; i < ntargets; i++)
        if (targets[i].pixels == p)
            return;
    if (ntargets == TARGETS)
        return;
    t = &targets[ntargets];
    t->s = STDL_CreateSurfaceFrom(p, w, h, w / 2, 0, 0);
    t->whole = STDL_CreateSurfaceFrom(p, w, h, w / 2, 0, 0);
    if (!t->s || !t->whole)
        return;
    t->pixels = p;
    t->x0 = 0;
    t->y0 = 0;
    t->x1 = (int16_t)(w - 1);
    t->y1 = (int16_t)(h - 1);
    ntargets++;
}

static Target* find(uint8_t* p) {
    int i;
    if (last && last->pixels == p)
        return last;
    for (i = 0; i < ntargets; i++)
        if (targets[i].pixels == p)
            return last = &targets[i];
    /* a screen's page, or what else is screen-sized */
    gfx_target(p, SCREEN_W, SCREEN_H);
    return last = &targets[ntargets - 1];
}

/* p's surface, clipped as gfx_clip() says */
static STDL_Surface* surface(uint8_t* p) {
    Target* t = find(p);
    if (t->x0 != cx0 || t->y0 != cy0 || t->x1 != cx1 || t->y1 != cy1) {
        STDL_Rect r;
        r.x = (int16_t)cx0;
        r.y = (int16_t)cy0;
        r.w = (uint16_t)(cx1 - cx0 + 1);
        r.h = (uint16_t)(cy1 - cy0 + 1);
        STDL_SetClipRect(t->s, &r);
        t->x0 = (int16_t)cx0;
        t->y0 = (int16_t)cy0;
        t->x1 = (int16_t)cx1;
        t->y1 = (int16_t)cy1;
    }
    return t->s;
}

/* p's surface, its whole self */
static STDL_Surface* whole(uint8_t* p) {
    return find(p)->whole;
}

/* ------------------------------------------------------------ sprites */

/* The units' sprites, with the engine's own routine: on a 68030 two words
 * read as a long and shifted, where STDL's unshifted sprites take the
 * 68000's shift chain. Rows hold five runs (mask, planes 0-3) of G + 2
 * words with a zero at each end; a long read at word g holds source groups
 * g-1 and g, and shifted right by x & 15 its low word is screen group
 * gx + g. */
void gfx_sprite(uint8_t* scr, const int16_t* spr, int x, int y) {
    int G = spr[0], H = spr[1], r0 = 0, r1, s, gx, ga, gb, r, run, stride;
    const uint16_t* src = (const uint16_t*)(spr + 4);
    if (G <= 0)
        return;
    x -= spr[2];
    y -= spr[3];
    r1 = H;
    if (y + r1 - 1 > cy1)
        r1 = cy1 - y + 1;
    if (y < cy0)
        r0 = cy0 - y;
    if (r0 >= r1 || x + G * 16 <= cx0 || x > cx1)
        return;
    s = x & 15;
    gx = x >> 4;
    ga = gx < cg0 ? cg0 - gx : 0;
    gb = s ? G : G - 1;
    if (gx + gb > cg1)
        gb = cg1 - gx;
    run = G + 2;
    stride = whole(scr)->stride;
    src += r0 * run * 5;
    for (r = r0; r < r1; r++, src += run * 5) {
        uint16_t* d = (uint16_t*)(scr + (y + r) * stride) + (gx + ga) * 4;
        const uint16_t* m = src + ga;
        int g;
        for (g = ga; g <= gb; g++, m++, d += 4) {
            uint16_t mm = (uint16_t)(*(const uint32_t*)m >> s), nm;
            if (!mm)
                continue;
            nm = (uint16_t)~mm;
            d[0] = (uint16_t)((d[0] & nm) | (uint16_t)(*(const uint32_t*)(m + run) >> s));
            d[1] = (uint16_t)((d[1] & nm) | (uint16_t)(*(const uint32_t*)(m + run * 2) >> s));
            d[2] = (uint16_t)((d[2] & nm) | (uint16_t)(*(const uint32_t*)(m + run * 3) >> s));
            d[3] = (uint16_t)((d[3] & nm) | (uint16_t)(*(const uint32_t*)(m + run * 4) >> s));
        }
    }
}

/* ------------------------------------------------------------ fills, lines and copies */

void gfx_image(uint8_t* scr, const uint16_t* src, int x, int y, int groups, int rows) {
    STDL_Surface* s;
    STDL_Rect r, d;
    int i;
    d.x = (int16_t)x;
    d.y = (int16_t)y;
    /* a buffer gfx_target() named, from its own surface */
    for (i = 0; i < ntargets; i++)
        if (targets[i].pixels == (const uint8_t*)src && targets[i].whole->stride == groups * 8) {
            r.x = 0;
            r.y = 0;
            r.w = (uint16_t)(groups * 16);
            r.h = (uint16_t)rows;
            STDL_BlitSurface(targets[i].whole, &r, whole(scr), &d);
            return;
        }
    s = STDL_CreateSurfaceFrom((void*)src, groups * 16, rows, groups * 8, 0, 0);
    if (!s)
        return;
    STDL_BlitSurface(s, 0, whole(scr), &d);
    STDL_FreeSurface(s);
}

void gfx_fill(uint8_t* scr, int x0, int y0, int x1, int y1, int colour) {
    STDL_Rect r;
    if (x0 < cx0)
        x0 = cx0;
    if (y0 < cy0)
        y0 = cy0;
    if (x1 > cx1)
        x1 = cx1;
    if (y1 > cy1)
        y1 = cy1;
    if (x0 > x1 || y0 > y1)
        return;
    /* clipped here, so drawn on the whole surface; a row or a column
     * as a line, which STDL draws without a rectangle's set-up */
    if (y0 == y1) {
        STDL_HLine(whole(scr), x0, x1, y0, (uint8_t)colour);
        return;
    }
    if (x0 == x1) {
        STDL_VLine(whole(scr), x0, y0, y1, (uint8_t)colour);
        return;
    }
    if (y1 - y0 < 4) {
        /* a few rows: as many spans, which cost less than a
         * rectangle's set-up */
        STDL_Span sp[4];
        int n = 0, y;
        for (y = y0; y <= y1; y++, n++) {
            sp[n].x = (int16_t)x0;
            sp[n].y = (int16_t)y;
            sp[n].len = (int16_t)(x1 - x0 + 1);
        }
        STDL_HSpans(whole(scr), sp, n, (uint8_t)colour);
        return;
    }
    r.x = (int16_t)x0;
    r.y = (int16_t)y0;
    r.w = (uint16_t)(x1 - x0 + 1);
    r.h = (uint16_t)(y1 - y0 + 1);
    STDL_FillRect(whole(scr), &r, (uint8_t)colour);
}

void gfx_pixel(uint8_t* scr, int x, int y, int colour) {
    if (x < cx0 || x > cx1 || y < cy0 || y > cy1)
        return;
    STDL_PutPixel(whole(scr), x, y, (uint8_t)colour);
}

/* Bresenham's line as the game always drew it, its pixels drawn by
 * STDL_Points in batches: STDL_Line takes the diagonal step on a tie, and so
 * draws some lines a pixel apart from it */
void gfx_line(uint8_t* scr, int x0, int y0, int x1, int y1, int colour) {
    STDL_Point pts[64];
    int dx = x1 - x0, dy = y1 - y0, sx = 1, sy = 1, err, n = 0;
    if (dx < 0) {
        dx = -dx;
        sx = -1;
    }
    if (dy < 0) {
        dy = -dy;
        sy = -1;
    }
    if (dx > 1200 || dy > 1200)
        return;
    err = dx - dy;
    for (;;) {
        int e2;
        pts[n].x = (int16_t)x0;
        pts[n].y = (int16_t)y0;
        if (++n == 64) {
            STDL_Points(surface(scr), pts, n, (uint8_t)colour);
            n = 0;
        }
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
    if (n)
        STDL_Points(surface(scr), pts, n, (uint8_t)colour);
}

void gfx_rect(uint8_t* scr, int x0, int y0, int x1, int y1, int colour) {
    gfx_fill(scr, x0, y0, x1, y0, colour);
    gfx_fill(scr, x0, y1, x1, y1, colour);
    gfx_fill(scr, x0, y0, x0, y1, colour);
    gfx_fill(scr, x1, y0, x1, y1, colour);
}

_Static_assert(sizeof(gfx_span) == sizeof(STDL_Span), "gfx_span is STDL_Span");

void gfx_hspans(uint8_t* scr, const gfx_span* s, int n, int colour) {
    STDL_HSpans(surface(scr), (const STDL_Span*)s, n, (uint8_t)colour);
}

void gfx_vspans(uint8_t* scr, const gfx_span* s, int n, int colour) {
    STDL_VSpans(surface(scr), (const STDL_Span*)s, n, (uint8_t)colour);
}

_Static_assert(sizeof(gfx_point) == sizeof(STDL_Point), "gfx_point is STDL_Point");

void gfx_points(uint8_t* scr, const gfx_point* p, const uint8_t* colours, int n) {
    STDL_PointsC(surface(scr), (const STDL_Point*)p, colours, n);
}

/* The copies gfx_batch() holds for one call of STDL_BlitRects */
_Static_assert(sizeof(gfx_rect_at) == sizeof(STDL_RectAt), "gfx_rect_at is STDL_RectAt");
gfx_rect_at gfx_batch_list[GFX_BATCH];
int gfx_batch_n;
static uint8_t *batch_dst, *batch_src;

void gfx_batch_flush(void) {
    if (gfx_batch_n)
        STDL_BlitRects(whole(batch_src), (const STDL_RectAt*)gfx_batch_list, gfx_batch_n, whole(batch_dst));
    gfx_batch_n = 0;
}

void gfx_batch_end(void) {
    gfx_batch_flush();
    batch_dst = batch_src = 0;
}

void gfx_batch(uint8_t* dst, uint8_t* src) {
    gfx_batch_end();
    batch_dst = dst;
    batch_src = src;
}

void gfx_copy(uint8_t* dst, int dx, int dy, uint8_t* src, int sx, int sy, int w, int h) {
    STDL_Rect r, d;
    if (dst == batch_dst && src == batch_src) {
        gfx_batch_add(dx, dy, sx, sy, w, h);
        return;
    }
    r.x = (int16_t)sx;
    r.y = (int16_t)sy;
    r.w = (uint16_t)w;
    r.h = (uint16_t)h;
    d.x = (int16_t)dx;
    d.y = (int16_t)dy;
    STDL_BlitSurface(whole(src), &r, whole(dst), &d);
}

void gfx_copy_rect(uint8_t* dst, const uint8_t* src, int x0, int y0, int x1, int y1) {
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > SCREEN_W - 1)
        x1 = SCREEN_W - 1;
    if (y1 > SCREEN_H - 1)
        y1 = SCREEN_H - 1;
    if (x0 > x1 || y0 > y1)
        return;
    x0 &= ~15;
    x1 |= 15;
    gfx_copy(dst, x0, y0, (uint8_t*)src, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

/* ------------------------------------------------------------ tints */

/* The engine's sprites as STDL's, made as they are first tinted: the few a
 * frame tints (units being built, paralyzed, a building being placed), the
 * least recently used given up */
#define SPRITES 16
static struct {
    const int16_t* key;
    STDL_Sprite* spr;
    uint32_t used;
} sprites[SPRITES];
static uint32_t sprite_clock;

/* The engine's sprite as an STDL one: its rows' five runs of G + 2 words
 * (mask, planes 0-3, a zero word at each end; the mask's bits the drawn
 * pixels) as a surface of G groups interleaved, with a mask whose bits are
 * the pixels left alone, made into a sprite */
static STDL_Sprite* convert(const int16_t* spr) {
    int G = spr[0], H = spr[1], run = G + 2, r, g, p;
    const uint16_t* src = (const uint16_t*)(spr + 4);
    /* a group of slack either side, which STDL's shifted reads may touch */
    uint16_t* px = calloc((size_t)(G * H + 2) * 4, 2);
    uint16_t* mk = calloc((size_t)(G * H + 2), 2);
    STDL_Surface* s = 0;
    STDL_Sprite* out = 0;
    if (px && mk) {
        for (r = 0; r < H; r++, src += run * 5)
            for (g = 0; g < G; g++) {
                uint16_t* d = px + 4 + (r * G + g) * 4;
                for (p = 0; p < 4; p++)
                    d[p] = src[run * (p + 1) + g + 1];
                mk[1 + r * G + g] = (uint16_t)~src[g + 1];
            }
        s = STDL_CreateSurfaceFrom(px + 4, G * 16, H, G * 8, (uint8_t*)(mk + 1), G * 2);
        if (s)
            out = STDL_SpriteFromSurface(s, G * 16, 0);
    }
    if (s)
        STDL_FreeSurface(s);
    free(px);
    free(mk);
    return out;
}

static STDL_Sprite* stdl_sprite(const int16_t* spr) {
    int i, old = 0;
    for (i = 0; i < SPRITES; i++) {
        if (sprites[i].key == spr) {
            sprites[i].used = ++sprite_clock;
            return sprites[i].spr;
        }
        if (sprites[i].used < sprites[old].used)
            old = i;
    }
    if (sprites[old].spr)
        STDL_FreeSprite(sprites[old].spr);
    sprites[old].key = spr;
    sprites[old].spr = convert(spr);
    sprites[old].used = ++sprite_clock;
    return sprites[old].spr;
}

/* The engine's checker in one colour: odd x on even rows, even x on odd */
static void checker(STDL_Pattern* pat, int colour) {
    STDL_MakePattern(pat, (uint8_t)colour, 0, 0xA5A5, 1);
}

void gfx_sprite_tint(uint8_t* scr, const int16_t* spr, int x, int y, int colour) {
    STDL_Sprite* s;
    STDL_Pattern pat;
    if (spr[0] <= 0 || !(s = stdl_sprite(spr)))
        return;
    checker(&pat, colour);
    STDL_BlitSpriteShape(s, 0, surface(scr), x - spr[2], y - spr[3], &pat);
}

/* The part not yet built as the checker in green, the rest as the sprite:
 * the line between them a clip on each side of it */
void gfx_sprite_nano(uint8_t* scr, const int16_t* spr, int x, int y, int built256) {
    int H = spr[1], top = y - spr[3], line = top + H - (H * built256 >> 8);
    STDL_Sprite* s;
    STDL_Surface* d;
    STDL_Pattern pat;
    STDL_Rect r;
    if (spr[0] <= 0 || !(s = stdl_sprite(spr)))
        return;
    d = surface(scr);
    r = d->clip;
    if (line > cy0) {
        STDL_Rect a = r;
        a.h = (uint16_t)((line < cy1 + 1 ? line : cy1 + 1) - cy0);
        STDL_SetClipRect(d, &a);
        checker(&pat, C_GREEN);
        STDL_BlitSpriteShape(s, 0, d, x - spr[2], top, &pat);
    }
    if (line <= cy1) {
        STDL_Rect b = r;
        b.y = (int16_t)(line > cy0 ? line : cy0);
        b.h = (uint16_t)(cy1 + 1 - b.y);
        STDL_SetClipRect(d, &b);
        STDL_BlitSprite(s, 0, d, x - spr[2], top);
    }
    STDL_SetClipRect(d, &r);
}


/* ------------------------------------------------------------ text */

static const uint8_t* font;

/* The font as STDL's: each glyph in a cell 16 wide, the cell FONT_L left
 * of the pen and FONT_T above the text's top, its outline as the outline
 * layer in colour 0, its advance its own, the space left blank (as the
 * engine never draws it) */
#define FONT_L 1
#define FONT_T 1
#define FONT_CH 16
static STDL_FontEx fx;
static uint8_t fx_bits[224 * FONT_CH * 2], fx_outline[224 * FONT_CH * 2], fx_advance[224];

static const int8_t* glyph(unsigned char c) {
    const uint8_t* t = font + 4;
    int o = t[c * 2] << 8 | t[c * 2 + 1];
    return (const int8_t*)(font + 4 + 512 + o);
}

void gfx_set_font(const uint8_t* f) {
    int c, r;
    font = f;
    memset(fx_bits, 0, sizeof fx_bits);
    memset(fx_outline, 0, sizeof fx_outline);
    for (c = 32; c < 256; c++) {
        const int8_t* g = glyph((unsigned char)c);
        const uint8_t* rows = (const uint8_t*)(g + 4);
        int shift = FONT_L - g[2], top = FONT_T - g[3];
        fx_advance[c - 32] = (uint8_t)g[0];
        if (c == 32)
            continue;
        for (r = 0; r < g[1]; r++, rows += 4) {
            int y = top + r, o = ((c - 32) * FONT_CH + y) * 2;
            uint16_t b = (uint16_t)((rows[0] << 8 | rows[1]) >> shift);
            uint16_t l = (uint16_t)((rows[2] << 8 | rows[3]) >> shift);
            if (y < 0 || y >= FONT_CH)
                continue;
            fx_bits[o] = (uint8_t)(b >> 8);
            fx_bits[o + 1] = (uint8_t)b;
            fx_outline[o] = (uint8_t)(l >> 8);
            fx_outline[o + 1] = (uint8_t)l;
        }
    }
    fx.font.cw = 16;
    fx.font.ch = FONT_CH;
    fx.font.first = 32;
    fx.font.last = 255;
    fx.font.bytes_per_row = 2;
    fx.font.bits = fx_bits;
    fx.advance = fx_advance;
    fx.outline = fx_outline;
    fx.outline_col = 0;
}

int gfx_line_height(void) {
    return font ? (font[0] << 8 | font[1]) : 12;
}

int gfx_text_width(const char* s) {
    return STDL_TextWidthEx(&fx, s);
}

int gfx_text(uint8_t* scr, int x, int y, const char* s, int colour) {
    if (!font)
        return 0;
    STDL_DrawTextEx(surface(scr), &fx, x - FONT_L, y - FONT_T, s, (uint8_t)colour);
    return STDL_TextWidthEx(&fx, s);
}


static int code_colour(char c, int dflt) {
    switch (c) {
    case 'Y':
    case 'y':
        return C_YELLOW;
    case 'R':
    case 'r':
        return C_RED;
    case 'G':
    case 'g':
        return C_GREEN;
    case 'B':
    case 'b':
        return C_BLUE;
    case 'W':
    case 'w':
        return C_WHITE;
    default:
        return dflt;
    }
}

int gfx_text_box(uint8_t* scr, int x, int y, int w, const char* s, int colour) {
    char word[64];
    int px = x, py = y, lh = gfx_line_height(), col = colour;
    while (*s) {
        int n = 0, ww;
        if (*s == '\r') {
            s++;
            continue;
        }
        if (*s == '\n') {
            px = x;
            py += lh;
            s++;
            continue;
        }
        if (*s == '&' && s[1]) {
            col = code_colour(s[1], colour);
            s += 2;
            continue;
        }
        if (*s == ' ') {
            px += glyph(' ')[0];
            s++;
            continue;
        }
        while (s[n] && s[n] != ' ' && s[n] != '\n' && s[n] != '\r' && s[n] != '&' && n < 63) {
            word[n] = s[n];
            n++;
        }
        word[n] = 0;
        ww = gfx_text_width(word);
        if (px + ww > x + w && px > x) {
            px = x;
            py += lh;
        }
        gfx_text(scr, px, py, word, col);
        px += ww;
        s += n;
        if (*s == '\n' || *s == '\r')
            col = colour;
    }
    return py + lh - y;
}

/* ------------------------------------------------------------ terrain */

/* The tiles as surfaces of TILES_PER tiles each, 32 pixels wide and a tile
 * every 32 rows, over the mission's block (STDL takes surfaces of at most
 * 4096 rows), and a list of copies for each */
#define TILES_SHIFT 7
#define TILES_PER (1 << TILES_SHIFT)
#define TILE_SURFS 24
#define TILE_LIST 32
static STDL_Surface* tile_surf[TILE_SURFS];
static STDL_RectAt tile_list[TILE_SURFS][TILE_LIST];
static int tile_n[TILE_SURFS];

void gfx_tileset(const uint8_t* tiles, int ntiles) {
    int k;
    for (k = 0; k < TILE_SURFS; k++) {
        int n = ntiles - k * TILES_PER;
        if (tile_surf[k])
            STDL_FreeSurface(tile_surf[k]);
        tile_surf[k] = 0;
        if (n > TILES_PER)
            n = TILES_PER;
        if (n > 0)
            tile_surf[k] =
                STDL_CreateSurfaceFrom((void*)(tiles + (uint32_t)k * TILES_PER * 512), 32, n * 32, 16, 0, 0);
    }
}

static void tile_flush(STDL_Surface* dst, int k) {
    if (tile_n[k] && tile_surf[k])
        STDL_BlitRects(tile_surf[k], tile_list[k], tile_n[k], dst);
    tile_n[k] = 0;
}

/* Each tile's rows the area takes, as a copy from its tile surface: whole
 * tiles, or a half where the area starts or ends on a tile's second group */
void gfx_terrain(
    uint8_t* scr,
    const uint8_t* tiles,
    const uint16_t* tilemap,
    int tw,
    int camx,
    int camy,
    int vx,
    int vy,
    int vw,
    int vh
) {
    STDL_Surface* dst = whole(scr);
    int wy = camy, y = vy, end = camy + vh, k;
    (void)tiles;
    while (wy < end) {
        int rows = 32 - (wy & 31), g = camx >> 4, gend = (camx + vw) >> 4, x = vx;
        const uint16_t* tm = tilemap + (wy >> 5) * tw;
        if (rows > end - wy)
            rows = end - wy;
        while (g < gend) {
            int t = tm[g >> 1], w = (g & 1) || g + 1 == gend ? 16 : 32;
            STDL_RectAt* a;
            k = t >> TILES_SHIFT;
            if (k >= TILE_SURFS) {
                g += w >> 4;
                x += w;
                continue;
            }
            if (tile_n[k] == TILE_LIST)
                tile_flush(dst, k);
            a = &tile_list[k][tile_n[k]++];
            a->sx = (int16_t)((g & 1) * 16);
            a->sy = (int16_t)((t - k * TILES_PER) * 32 + (wy & 31));
            a->w = (uint16_t)w;
            a->h = (uint16_t)rows;
            a->x = (int16_t)x;
            a->y = (int16_t)y;
            g += w >> 4;
            x += w;
        }
        wy += rows;
        y += rows;
    }
    for (k = 0; k < TILE_SURFS; k++)
        tile_flush(dst, k);
}
