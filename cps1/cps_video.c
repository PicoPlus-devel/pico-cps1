/*
 * CPS1: the picture, after MAME's capcom/cps1_v.cpp (screen_update_cps1,
 * render_layers, the tilemaps' scans and tile infos, cps1_render_sprites,
 * gfxrom_bank_mapper, cps1_build_palette; license BSD-3-Clause,
 * copyright-holders Paul Leaman).
 *
 * Three tile layers in the graphics RAM, each a map of 64 x 64 tiles of two
 * words (the code, then the attributes: colour in bits 0-4, flip X in 5,
 * flip Y in 6, the priority group in 7-8):
 *   - scroll1, 8x8 tiles (512 x 512 pixels): each tile the left or the right
 *     half of a 16-pixel row of the graphics ROM, by the map column's parity;
 *   - scroll2, 16x16 tiles (1024 x 1024), with row scroll: each line its own
 *     X from the "other" table;
 *   - scroll3, 32x32 tiles (2048 x 2048), 14-bit codes.
 * The sprites: up to 256 entries of 4 words (X, Y, code, attributes) up to
 * the first whose attributes are 0xffxx; blocks of up to 16 x 16 tiles of
 * 16x16. Drawn in table order, each over the ones before, from the table
 * latched at the start of the frame's vblank.
 *
 * The CPS-B's layer control register orders the four (0 the sprites) from
 * the back, and enables the tile layers. The layer just below the sprites
 * may cover them with some of its pens: each tile's group picks one of four
 * priority masks, and a sprite pixel over such a pen is hidden. MAME draws
 * that with a priority bitmap: the layer's covering pens mark 1, and a
 * sprite pixel is drawn where the mark is not 1 and marks 31 wherever the
 * sprite has a pixel; so only the first sprite in the table over a covering
 * pen is hidden there, and one after it shows. That is kept.
 *
 * Pen 15 is transparent, tiles and sprites alike; a tile the B-board's mapper
 * does not reach is transparent. Colours: 6 pages of 512 (the sprites,
 * scroll1, 2, 3, the two star layers), 4 bits a component scaled by a 4-bit
 * brightness; the background is colour 0xbff.
 *
 * How it is drawn: a row at a time, straight into the canvas as RGB555. A
 * layer's row a tile at a time: the tile's words from the graphics RAM
 * (PSRAM), its row of pixels (one word of nibbles, from PSRAM), the tile's
 * 16 colours.
 *
 * The star layers (MAME's cps1_render_stars; Forgotten Worlds, Strider):
 * over the background, under everything else, each a grid of 16 columns of
 * 32 pixels by 256 rows with at most one star a cell, from 32 KB of the
 * graphics ROM as it is before decoding (a byte a cell: its X in the cell in
 * bits 0-4, 15 none; its colour in bits 5-7, stepped through 16 shades, or
 * 15 with bit 7, every 16 frames). The second layer (pens 0x800) is drawn
 * over the first (0xa00).
 *
 * Not emulated: the flipped picture (videocontrol bit 15).
 *
 * MAME's screen starts at line 16 and pixel 64: picture row r is MAME's line
 * r + 16.
 */
#include "cps_internal.h"

/* the palette as RGB555 */
static uint16_t CPS_RAM_DATA colours[CPS_PAL_ENTRIES];
/* a component of 4 bits at a brightness, as 5 bits (MAME's cps1_build_palette) */
static uint8_t CPS_RAM_DATA level5[16][16];

/* --- The B-board's mapper, as a table --------------------------------------
 * MAME's gfxrom_bank_mapper scales a code to a common unit (64 bytes: an 8x8
 * tile) and looks it up in the ranges, the first that holds it and serves
 * the kind; the bank's offset plus the code within the bank. The ranges are
 * aligned to MAP_UNIT units, so a table of each kind's ranges in steps of
 * MAP_UNIT does: an entry is 0 (no range: transparent) or bit 31 with the
 * bank's offset in bits 0-23 and the log2 of the bank's size in bits 24-28.
 */
#define MAP_SHIFT 10
#define MAP_ENTRIES (0x20000 >> MAP_SHIFT)
enum
{
    K_SPRITES = 0,
    K_SCROLL1,
    K_SCROLL2,
    K_SCROLL3,
    K_COUNT
};
static const uint8_t kind_shift[K_COUNT] = {1, 0, 1, 3};
static const uint8_t kind_type[K_COUNT] = {CPS_GFX_SPRITES, CPS_GFX_SCROLL1, CPS_GFX_SCROLL2, CPS_GFX_SCROLL3};
static uint32_t CPS_RAM_DATA map_lut[K_COUNT][MAP_ENTRIES];
static uint8_t map_slow; /* a mapper not aligned to MAP_UNIT: looked up as MAME does */

/* the graphics as words of 8 pixels, and how many tiles of each size */
static const uint32_t *gfx;
static uint32_t n8, n16, n32;

/* The tiles that are wholly transparent (pen 15), worked out at the start:
 * 2 bits a unit of 64 bytes, its left and right 8 pixels (an 8x8 tile's two
 * halves), 4 units a byte. A 16x16 tile is two units (a nibble), a 32x32 one
 * eight (two bytes). In PSRAM: one read a tile, against its rows' reads. */
static const uint8_t *empty;

static inline int empty8(uint32_t t, unsigned half)
{
    return (empty[t >> 2] >> (2 * (t & 3) + half)) & 1;
}

static inline int empty16(uint32_t t)
{
    return ((empty[t >> 1] >> (4 * (t & 1))) & 15) == 15;
}

static inline int empty32(uint32_t t)
{
    return (empty[2 * t] & empty[2 * t + 1]) == 0xff;
}

static void scan_empty(void)
{
    uint8_t *e = m.empty;
    empty = e;
    if (!e)
        return;
    uint32_t units = n8;
    if (units > CPS_EMPTY_BYTES * 4)
        units = CPS_EMPTY_BYTES * 4;
    memset(e, 0, CPS_EMPTY_BYTES);
    for (uint32_t u = 0; u < units; u++)
    {
        const uint32_t *w = &gfx[u * 16];
        uint32_t l = 0xffffffffu, r = 0xffffffffu;
        for (int y = 0; y < 8; y++)
        {
            l &= w[2 * y];
            r &= w[2 * y + 1];
        }
        e[u >> 2] |= (uint8_t)(((l == 0xffffffffu) | (r == 0xffffffffu) << 1) << (2 * (u & 3)));
    }
}

/* the tiles of a layer's map in the graphics RAM and their scroll */
typedef struct
{
    uint8_t enable;
    const uint16_t *vram;
    int32_t scrollx, scrolly;
} layer_t;

static layer_t CPS_RAM_DATA layers[4]; /* 1-3: scroll1, 2, 3 */
static uint8_t stars_on[2];            /* the star layers, pens 0xa00 and 0x800 */
static uint16_t stars_x[2], stars_y[2];
static uint16_t stars_shade[2];        /* their shades this frame: bit 7 clear, set */
static uint8_t order[4];               /* back to front: 0 the sprites, 1-3 the layers */
static uint16_t high_pens[4];          /* per group: the pens of the layer below the sprites that cover them */
static uint8_t rowscroll;              /* scroll2's lines have their own X */
static const uint16_t *other;          /* the row scroll table */
static int32_t other_offs;

/* the sprite tiles of this frame, in the order they are drawn */
typedef struct
{
    int16_t x, y;    /* MAME's screen coordinates of the tile's top left */
    uint16_t code;   /* the 16x16 tile */
    uint16_t colour; /* its first colour: 16 * colour */
    uint8_t flipx, flipy;
} sprite_tile_t;

#define MAX_TILES 640
#define BANDS (CPS_H / 16)

static sprite_tile_t CPS_RAM_DATA tiles[MAX_TILES];
static int ntiles;
/* per band of 16 rows, the tiles that reach into it, in the order they are
 * drawn: band b's are band_tiles[band_start[b] .. band_start[b + 1]) */
static uint16_t CPS_RAM_DATA band_tiles[2 * MAX_TILES];
static uint16_t band_start[BANDS + 1];

/* the host harness's --layers: bit 0 scroll1, 1 scroll2, 2 scroll3, 3 the
 * sprites */
int cps_video_mask = 0xf;

/* ---------------------------------------------------------------------------
 * Set-up
 * ------------------------------------------------------------------------ */

void cps_video_init(void)
{
    for (int b = 0; b < 16; b++)
    {
        const int bright = 0x0f + (b << 1);
        for (int v = 0; v < 16; v++)
            level5[b][v] = (uint8_t)(((v * 0x11 * bright) / 0x2d) >> 3);
    }
}

static int pow2_log(uint32_t x)
{
    int l = 0;
    while ((1u << l) < x)
        l++;
    return (1u << l) == x ? l : -1;
}

/* MAME's gfxrom_bank_mapper: the tile of a code of kind k, or -1 */
static int32_t map_search(int k, uint32_t code)
{
    const cps_mapper_t *mp = m.hw->mapper;
    const uint32_t scaled = code << kind_shift[k];
    for (int i = 0; i < mp->nranges; i++)
    {
        const cps_range_t *r = &mp->ranges[i];
        if (scaled >= r->start && scaled <= r->end && (r->type & kind_type[k]))
        {
            uint32_t base = 0;
            for (int b = 0; b < r->bank; b++)
                base += mp->bank_size[b];
            return (int32_t)((base + (scaled & (mp->bank_size[r->bank] - 1))) >> kind_shift[k]);
        }
    }
    return -1;
}

static void build_map_lut(void)
{
    const cps_mapper_t *mp = m.hw->mapper;
    map_slow = 0;
    for (int i = 0; i < mp->nranges; i++)
    {
        const cps_range_t *r = &mp->ranges[i];
        if ((r->start & ((1u << MAP_SHIFT) - 1)) || ((r->end + 1) & ((1u << MAP_SHIFT) - 1)))
            map_slow = 1;
    }
    for (int b = 0; b < 4; b++)
        if (mp->bank_size[b] && (pow2_log(mp->bank_size[b]) < 0 || mp->bank_size[b] < (1u << MAP_SHIFT)))
            map_slow = 1;
    for (int k = 0; k < K_COUNT; k++)
        for (int e = 0; e < MAP_ENTRIES; e++)
        {
            const uint32_t scaled = (uint32_t)e << MAP_SHIFT;
            uint32_t v = 0;
            for (int i = 0; i < mp->nranges && !map_slow; i++)
            {
                const cps_range_t *r = &mp->ranges[i];
                if (scaled >= r->start && scaled <= r->end && (r->type & kind_type[k]))
                {
                    uint32_t base = 0;
                    for (int b = 0; b < r->bank; b++)
                        base += mp->bank_size[b];
                    v = 0x80000000u | ((uint32_t)pow2_log(mp->bank_size[r->bank]) << 24) | base;
                    break;
                }
            }
            map_lut[k][e] = v;
        }
}

/* the tile of a code of kind k, or -1 (a code not mapped: transparent) */
static inline int32_t CPS_HOT(map_code)(int k, uint32_t code)
{
    const uint32_t scaled = code << kind_shift[k];
    if (map_slow)
        return map_search(k, code);
    const uint32_t e = map_lut[k][(scaled >> MAP_SHIFT) & (MAP_ENTRIES - 1)];
    if (!e)
        return -1;
    const uint32_t mask = (1u << ((e >> 24) & 31)) - 1;
    return (int32_t)(((e & 0xffffff) + (scaled & mask)) >> kind_shift[k]);
}

/* the star layers' bytes (MAME's "stars" region, the raw graphics at
 * stars_from: layer 0 reads offset 8 * cell + 4, layer 1 8 * cell, cell =
 * column * 256 + row), taken back out of the decoded graphics: a raw byte is
 * plane 0 of its group of 4, bit 0 of each nibble of the decoded word. Laid
 * out [layer][row][column]: a row of a band is 16 bytes. */
static void build_stars(void)
{
    stars_on[0] = stars_on[1] = 0;
    if (!m.hw->stars || !m.stars || m.hw->stars_from + 0x8000 > m.part_size[CPS_P_GFX])
        return;
    const uint32_t *g = gfx + m.hw->stars_from / 4;
    for (int layer = 0; layer < 2; layer++)
        for (int cell = 0; cell < 4096; cell++)
        {
            const uint32_t w = g[2 * cell + (layer == 0 ? 1 : 0)];
            unsigned b = 0;
            for (int x = 0; x < 8; x++)
                b |= ((w >> (4 * x)) & 1) << (7 - x);
            m.stars[layer * 4096 + (cell & 255) * 16 + (cell >> 8)] = (uint8_t)b;
        }
}

void cps_video_reset(void)
{
    ntiles = 0;
    for (int b = 0; b <= BANDS; b++)
        band_start[b] = 0;
    gfx = (const uint32_t *)m.part[CPS_P_GFX];
    const uint32_t size = m.part_size[CPS_P_GFX];
    n8 = size / 64;
    n16 = size / 128;
    n32 = size / 512;
    build_map_lut();
    scan_empty();
    build_stars();
}

static void convert_palette(void)
{
    for (int i = 0; i < CPS_PAL_ENTRIES; i++)
    {
        const unsigned p = m.pal[i], b = p >> 12;
        colours[i] = (uint16_t)(level5[b][(p >> 8) & 15] << 10 | level5[b][(p >> 4) & 15] << 5 | level5[b][p & 15]);
    }
    m.palette_dirty = 0;
}

/* MAME's cps1_render_sprites, collected: the tiles on the picture, in the
 * order they are drawn */
static void collect_sprites(void)
{
    const uint16_t *obj = m.sprbuf;
    /* find_last_sprite */
    int last = 0x400 - 4;
    for (int off = 0; off < 0x400; off += 4)
        if ((obj[off + 3] & 0xff00) == 0xff00)
        {
            last = off - 4;
            break;
        }
    int n = 0;
    for (int i = 0; i <= last; i += 4)
    {
        const int x = obj[i], y = obj[i + 1];
        const unsigned colour = obj[i + 3];
        const int32_t code = map_code(K_SPRITES, obj[i + 2]);
        if (code < 0)
            continue;
        const unsigned col = colour & 0x1f;
        const int fx = (colour >> 5) & 1, fy = (colour >> 6) & 1;
        int nx = 1, ny = 1;
        if (colour & 0xff00)
        {
            nx = ((colour >> 8) & 0xf) + 1;
            ny = ((colour >> 12) & 0xf) + 1;
        }
        for (int nys = 0; nys < ny; nys++)
        {
            const int sy = (y + nys * 16) & 0x1ff;
            for (int nxs = 0; nxs < nx; nxs++)
            {
                const int sx = (x + nxs * 16) & 0x1ff;
                uint32_t c = (uint32_t)code;
                if (colour & 0xff00)
                {
                    const int cx = fx ? (nx - 1) - nxs : nxs;
                    const int cy = fy ? (ny - 1) - nys : nys;
                    c = (c & ~0xfu) + ((c + (uint32_t)cx) & 0xf) + 0x10 * (uint32_t)cy;
                }
                /* on the picture: MAME's lines 16-239 (a tile at sy reaches
                 * sy..sy+15, the bitmap ends at line 261), pixels 64-447 */
                if (sx >= CPS_PIC_LEFT + CPS_W || sx + 16 <= CPS_PIC_LEFT || sy >= CPS_PIC_TOP + CPS_H ||
                    sy + 16 <= CPS_PIC_TOP)
                    continue;
                if (empty16(c % n16))
                    continue; /* wholly transparent */
                if (n >= MAX_TILES)
                    goto full;
                sprite_tile_t *t = &tiles[n++];
                t->x = (int16_t)sx;
                t->y = (int16_t)sy;
                t->code = (uint16_t)(c % n16);
                t->colour = (uint16_t)(16 * col);
                t->flipx = (uint8_t)fx;
                t->flipy = (uint8_t)fy;
            }
        }
    }
full:
    ntiles = n;
    m.stats.sprites_drawn += (uint32_t)n;
    if ((uint32_t)n > m.stats.max_sprite_tiles)
        m.stats.max_sprite_tiles = (uint32_t)n;

    /* into the bands, in the order they are drawn */
    uint16_t count[BANDS];
    for (int b = 0; b < BANDS; b++)
        count[b] = 0;
    for (int k = 0; k < n; k++)
    {
        const int r0 = tiles[k].y - CPS_PIC_TOP, r1 = r0 + 15;
        for (int b = (r0 < 0 ? 0 : r0 / 16); b <= (r1 >= CPS_H ? BANDS - 1 : r1 / 16); b++)
            count[b]++;
    }
    band_start[0] = 0;
    for (int b = 0; b < BANDS; b++)
        band_start[b + 1] = (uint16_t)(band_start[b] + count[b]);
    uint16_t fill[BANDS];
    for (int b = 0; b < BANDS; b++)
        fill[b] = band_start[b];
    for (int k = 0; k < n; k++)
    {
        const int r0 = tiles[k].y - CPS_PIC_TOP, r1 = r0 + 15;
        for (int b = (r0 < 0 ? 0 : r0 / 16); b <= (r1 >= CPS_H ? BANDS - 1 : r1 / 16); b++)
            band_tiles[fill[b]++] = (uint16_t)k;
    }
}

void cps_render_begin(void)
{
    CPS_PROF_START(t0);
    if (m.palette_dirty)
        convert_palette();
    const cps_cpsb_t *b = m.cpsb;
    const unsigned lc = m.cps_b[b->layer_control / 2];
    const unsigned vc = m.cps_a[CPS_A_VIDEOCONTROL];
    order[0] = (lc >> 6) & 3;
    order[1] = (lc >> 8) & 3;
    order[2] = (lc >> 10) & 3;
    order[3] = (lc >> 12) & 3;
    layers[1].enable = (lc & b->layer_enable[0]) != 0;
    layers[2].enable = (lc & b->layer_enable[1]) && (vc & 4);
    layers[3].enable = (lc & b->layer_enable[2]) && (vc & 8);
    if (m.hw->stars && m.stars)
    {
        stars_on[0] = (lc & b->layer_enable[3]) != 0;
        stars_on[1] = (lc & b->layer_enable[4]) != 0;
        stars_x[0] = m.cps_a[CPS_A_STARS2_X];
        stars_y[0] = m.cps_a[CPS_A_STARS2_Y];
        stars_x[1] = m.cps_a[CPS_A_STARS1_X];
        stars_y[1] = m.cps_a[CPS_A_STARS1_Y];
        stars_shade[0] = (uint16_t)((m.frame / 16) % 16);
        stars_shade[1] = (uint16_t)((m.frame / 16) % 15);
    }
    for (int l = 1; l <= 3; l++)
    {
        layers[l].vram = cps_base(CPS_A_SCROLL1_BASE + (l - 1), 0x4000);
        layers[l].scrollx = m.cps_a[CPS_A_SCROLL1_X + 2 * (l - 1)];
        layers[l].scrolly = m.cps_a[CPS_A_SCROLL1_Y + 2 * (l - 1)];
    }
    for (int g = 0; g < 4; g++)
        high_pens[g] = b->priority[g] >= 0 ? m.cps_b[b->priority[g] / 2] : 0;
    rowscroll = vc & 1;
    other = cps_base(CPS_A_OTHER_BASE, 0x800);
    other_offs = m.cps_a[CPS_A_ROWSCROLL_OFFS];
    collect_sprites();
    CPS_PROF_ADD(8, t0);
}

/* ---------------------------------------------------------------------------
 * Drawing
 *
 * A band of up to 16 rows at a time (the sprites are listed per band of 16):
 * the background, then the layers from the back, each over the whole band.
 * A tile layer goes a row of its tiles at a time: each tile's map entry, its
 * code mapped and its colours once, then its rows in the band. A word of 8
 * pixels without pen 15 is written straight; a wholly transparent one is
 * passed over.
 *
 * MAME's priority bitmap, for the band: a bit plane `cover` (1 in MAME: the
 * layer below the sprites has a covering pen there) and `touched` (31: a
 * sprite pixel was there). Only kept in a band that has sprites.
 * ------------------------------------------------------------------------ */

/* the 8 nibbles of a row of 8 pixels mirrored */
static inline uint32_t CPS_HOT(rev8)(uint32_t w)
{
    w = ((w & 0x0f0f0f0fu) << 4) | ((w >> 4) & 0x0f0f0f0fu);
    w = ((w & 0x00ff00ffu) << 8) | ((w >> 8) & 0x00ff00ffu);
    return (w << 16) | (w >> 16);
}

/* bit 3 of each nibble of a word of 8 pixels: the pixel is not pen 15 */
static inline uint32_t opaque8(uint32_t w)
{
    const uint32_t t = ~w;
    return (((t & 0x77777777u) + 0x77777777u) | t) & 0x88888888u;
}

/* the nibbles k0..k1-1 (bit 3 of each) */
static inline uint32_t range8(int k0, int k1)
{
    if (k0 >= k1 || k0 >= 8)
        return 0;
    const uint32_t hi = k1 >= 8 ? 0xffffffffu : (1u << (4 * k1)) - 1;
    return hi & ~((1u << (4 * k0)) - 1) & 0x88888888u;
}

/* the pixels of a word whose nibbles are in `op`, at d[0..7] */
static inline void CPS_HOT(put8)(uint16_t *d, uint32_t w, uint32_t op, const uint16_t *pal)
{
    if (op == 0x88888888u)
    {
        d[0] = pal[w & 15];
        d[1] = pal[(w >> 4) & 15];
        d[2] = pal[(w >> 8) & 15];
        d[3] = pal[(w >> 12) & 15];
        d[4] = pal[(w >> 16) & 15];
        d[5] = pal[(w >> 20) & 15];
        d[6] = pal[(w >> 24) & 15];
        d[7] = pal[w >> 28];
        return;
    }
    if (op & 0x00000008u)
        d[0] = pal[w & 15];
    if (op & 0x00000080u)
        d[1] = pal[(w >> 4) & 15];
    if (op & 0x00000800u)
        d[2] = pal[(w >> 8) & 15];
    if (op & 0x00008000u)
        d[3] = pal[(w >> 12) & 15];
    if (op & 0x00080000u)
        d[4] = pal[(w >> 16) & 15];
    if (op & 0x00800000u)
        d[5] = pal[(w >> 20) & 15];
    if (op & 0x08000000u)
        d[6] = pal[(w >> 24) & 15];
    if (op & 0x80000000u)
        d[7] = pal[w >> 28];
}

/* the band's priority planes, a bit a pixel */
#define PW (CPS_W / 32)
static uint32_t CPS_RAM_DATA cover[16][PW], touched[16][PW];
static uint8_t band_marks; /* the planes are in use for this band */

/* a word of a tile of the layer below the sprites at row r, pixel x: its
 * covering pens (hi) marked (MAME's pri |= 1: not where a sprite was) */
static inline void CPS_HOT(mark8)(int r, int x, uint32_t w, unsigned hi, int k0, int k1)
{
    for (int k = k0; k < k1; k++)
    {
        const unsigned pen = (w >> (4 * k)) & 15;
        if ((hi >> pen) & 1)
        {
            const int xx = x + k;
            const uint32_t bit = 1u << (xx & 31);
            if (!(touched[r][xx >> 5] & bit))
                cover[r][xx >> 5] |= bit;
        }
    }
}

/* rows y0..y0+n-1 (a band, from its row prow) of tile layer l, scrolled by
 * sx (scroll2's row scroll: a row at a time), its columns wx0..wx1-1 (fb[0]
 * is column wx0); mark: the layer is below the sprites */
static void CPS_HOT(layer_band)(int l, int y0, int n, uint16_t *fb, int stride, int32_t sx, int mark, int prow,
                                int wx0, int wx1)
{
    const layer_t *L = &layers[l];
    const unsigned sh = l == 1 ? 3 : l == 2 ? 4 : 5; /* the tile's size: 8, 16, 32 */
    const unsigned ts = 1u << sh, wmask = (64u << sh) - 1, nw = ts / 8;
    const int kind = l == 1 ? K_SCROLL1 : l == 2 ? K_SCROLL2 : K_SCROLL3;
    const uint32_t ntiles = l == 1 ? n8 : l == 2 ? n16 : n32;
    const unsigned tile_words = l == 1 ? 16 : l == 2 ? 32 : 128; /* the words of a tile */
    const unsigned row_words = l == 3 ? 4 : 2;                   /* the words of its rows' stride */
    const unsigned colshift = l == 1 ? 5 : l == 2 ? 4 : 3;
    const uint16_t *palpage = &colours[0x200u * (unsigned)l];
    const uint32_t *vram = (const uint32_t *)L->vram; /* the code in the low half, the attributes high */
    const unsigned px0 = (unsigned)(CPS_PIC_LEFT + sx + wx0) & wmask;
    const unsigned c0 = px0 >> sh, tx0 = px0 & (ts - 1);
    const int ncols = (int)((tx0 + (unsigned)(wx1 - wx0) + ts - 1) >> sh);

    int r = 0;
    while (r < n)
    {
        const unsigned py = (unsigned)(y0 + r + CPS_PIC_TOP + L->scrolly) & wmask;
        const unsigned row = py >> sh, ty0 = py & (ts - 1);
        int rows = (int)(ts - ty0);
        if (rows > n - r)
            rows = n - r;
        /* the map's offset of the row (MAME's tilemap0/1/2_scan) */
        unsigned rowbase;
        if (l == 1)
            rowbase = (row & 0x1f) + ((row & 0x20) << 6);
        else if (l == 2)
            rowbase = (row & 0x0f) + ((row & 0x30) << 6);
        else
            rowbase = (row & 0x07) + ((row & 0x38) << 6);
        for (int k = 0; k < ncols; k++)
        {
            const unsigned col = (c0 + (unsigned)k) & 63;
            const int x = wx0 + k * (int)ts - (int)tx0; /* the tile's left edge on the picture */
            const uint32_t e = vram[rowbase + (col << colshift)];
            uint32_t code = e & 0xffff;
            const unsigned attr = e >> 16;
            if (l == 3)
                code &= 0x3fff;
            const int32_t t = map_code(kind, code);
            const unsigned hi = mark ? high_pens[(attr >> 7) & 3] : 0;
            if (t < 0 && !(hi & 0x8000))
                continue; /* not mapped: transparent, nothing covering */
            const int fx = (attr >> 5) & 1, fy = (attr >> 6) & 1;
            const uint16_t *pal = &palpage[16 * (attr & 0x1f)];
            const uint32_t *src = NULL;
            if (t >= 0)
            {
                uint32_t tt = (uint32_t)t;
                if (tt >= ntiles)
                    tt %= ntiles;
                if (!(hi & 0x8000) &&
                    (l == 1 ? empty8(tt, col & 1) : l == 2 ? empty16(tt) : empty32(tt)))
                    continue; /* wholly transparent, nothing covering */
                src = &gfx[tt * tile_words + (l == 1 ? (col & 1) : 0)];
            }
            for (int rr = 0; rr < rows; rr++)
            {
                const unsigned ty = ty0 + (unsigned)rr;
                const uint32_t *rw = src ? src + (fy ? ts - 1 - ty : ty) * row_words : NULL;
                uint16_t *d = fb + (r + rr) * stride - wx0;
                for (unsigned j = 0; j < nw; j++)
                {
                    const int xx = x + 8 * (int)j;
                    if (xx >= wx1 || xx <= wx0 - 8)
                        continue;
                    const uint32_t w = rw ? (fx ? rev8(rw[nw - 1 - j]) : rw[j]) : 0xffffffffu;
                    uint32_t op = opaque8(w);
                    int k0 = 0, k1 = 8;
                    if (xx < wx0 || xx > wx1 - 8)
                    {
                        k0 = xx < wx0 ? wx0 - xx : 0;
                        k1 = xx > wx1 - 8 ? wx1 - xx : 8;
                        op &= range8(k0, k1);
                    }
                    if (op)
                        put8(d + xx, w, op, pal);
                    if (hi)
                        mark8(prow + r + rr, xx, w, hi, k0, k1);
                }
            }
        }
        r += rows;
    }
}

/* The sprites over rows y0..y0+n-1 of band `band`, columns wx0..wx1-1 (fb[0]
 * is column wx0). */
static void CPS_HOT(sprites_band)(int band, int y0, int n, uint16_t *fb, int stride, int wx0, int wx1)
{
    const int Y0 = y0 + CPS_PIC_TOP;
    fb -= wx0;
    for (int k = band_start[band]; k < band_start[band + 1]; k++)
    {
        const sprite_tile_t *t = &tiles[band_tiles[k]];
        const int x0 = t->x - CPS_PIC_LEFT;
        if (x0 >= wx1 || x0 <= wx0 - 16)
            continue;
        const uint16_t *pal = &colours[t->colour];
        const uint32_t *src = &gfx[(uint32_t)t->code * 32];
        const int whole = x0 >= wx0 && x0 <= wx1 - 16;
        for (int r = 0; r < n; r++)
        {
            const unsigned ty0 = (unsigned)(Y0 + r - t->y) & 0x1ff;
            if (ty0 >= 16)
                continue;
            const uint32_t *row = src + (t->flipy ? 15 - ty0 : ty0) * 2;
            uint32_t lo = row[0], hi = row[1];
            if (t->flipx)
            {
                const uint32_t l2 = rev8(hi);
                hi = rev8(lo);
                lo = l2;
            }
            uint32_t op_lo = opaque8(lo), op_hi = opaque8(hi);
            if (!(op_lo | op_hi))
                continue;
            uint16_t *d = fb + r * stride;
            if (!whole)
            {
                /* the window's edges */
                const int a0 = x0 < wx0 ? wx0 - x0 : 0, a1 = x0 > wx1 - 16 ? wx1 - x0 : 16;
                op_lo &= range8(a0 < 8 ? a0 : 8, a1 < 8 ? a1 : 8);
                op_hi &= range8(a0 > 8 ? a0 - 8 : 0, a1 > 8 ? a1 - 8 : 0);
            }
            if (!band_marks)
            {
                if (op_lo)
                    put8(d + x0, lo, op_lo, pal);
                if (op_hi)
                    put8(d + x0 + 8, hi, op_hi, pal);
                continue;
            }
            /* MAME's priority: drawn where not covered; every pixel of the
             * sprite marks the place as touched (31) */
            for (int p = 0; p < 16; p++)
            {
                const uint32_t w = p < 8 ? lo : hi, op = p < 8 ? op_lo : op_hi;
                const int q = p & 7;
                if (!((op >> (4 * q + 3)) & 1))
                    continue;
                const int xx = x0 + p;
                const uint32_t bit = 1u << (xx & 31);
                if (!(cover[r][xx >> 5] & bit))
                    d[xx] = pal[(w >> (4 * q)) & 15];
                cover[r][xx >> 5] &= ~bit;
                touched[r][xx >> 5] |= bit;
            }
        }
    }
}

/* the star layers' stars on rows y0..y0+n-1, columns wx0..wx1-1 (fb[0] is
 * column wx0) */
static void stars_band(int y0, int n, uint16_t *fb, int stride, int wx0, int wx1)
{
    for (int layer = 0; layer < 2; layer++)
    {
        if (!stars_on[layer])
            continue;
        const uint16_t *pal = &colours[layer == 0 ? 0xa00 : 0x800];
        const uint8_t *grid = m.stars + layer * 4096;
        for (int r = 0; r < n; r++)
        {
            const int row = (y0 + r + CPS_PIC_TOP + stars_y[layer]) & 0xff;
            uint32_t cells[4];
            memcpy(cells, grid + row * 16, 16);
            const uint8_t *c = (const uint8_t *)cells;
            uint16_t *d = fb + r * stride;
            for (int col = 0; col < 16; col++)
            {
                const unsigned s = c[col];
                if ((s & 0x1f) == 0x0f)
                    continue;
                const int x = ((col * 32 - stars_x[layer] + (s & 0x1f)) & 0x1ff) - CPS_PIC_LEFT - wx0;
                if ((unsigned)x < (unsigned)(wx1 - wx0))
                    d[x] = pal[((s & 0xe0) >> 1) + stars_shade[s >> 7]];
            }
        }
    }
}

/* rows y0..y0+n-1 of one band, its columns wx0..wx1-1 (fb[0] is column wx0) */
static void CPS_HOT(render_band)(uint16_t *fb, int stride, int y0, int n, int wx0, int wx1)
{
    const int band = y0 / 16;
    const uint16_t bg = colours[0xbff];
    const int ww = wx1 - wx0;
    for (int r = 0; r < n; r++)
    {
        uint16_t *d = fb + r * stride;
        for (int x = 0; x < ww; x++)
            d[x] = bg;
    }
    if (stars_on[0] | stars_on[1])
        stars_band(y0, n, fb, stride, wx0, wx1);
    const int has_sprites = band_start[band + 1] > band_start[band] && (cps_video_mask & 8);
    /* a layer marks its covering pens only for sprites drawn after it */
    band_marks = 0;
    for (int i = 0; i < 3; i++)
        if (order[i + 1] == 0 && order[i] != 0 && layers[order[i]].enable && has_sprites)
            band_marks = 1;
    if (band_marks)
        for (int r = 0; r < n; r++)
            for (int w = wx0 >> 5; w <= (wx1 - 1) >> 5; w++)
                cover[r][w] = touched[r][w] = 0;
    for (int i = 0; i < 4; i++)
    {
        const int l = order[i];
        if (l == 0)
        {
            if (has_sprites)
            {
                CPS_PROF_START(t1);
                sprites_band(band, y0, n, fb, stride, wx0, wx1);
                CPS_PROF_ADD(8, t1);
            }
            continue;
        }
        if (!layers[l].enable || !(cps_video_mask & (1 << (l - 1))))
            continue;
        const int mark = band_marks && i < 3 && order[i + 1] == 0;
        CPS_PROF_START(t2);
        if (l == 2 && rowscroll)
        {
            /* each line its own X */
            for (int r = 0; r < n; r++)
            {
                const int32_t sx = layers[2].scrollx + other[(y0 + r + CPS_PIC_TOP + other_offs) & 0x3ff];
                layer_band(2, y0 + r, 1, fb + r * stride, stride, sx, mark, r, wx0, wx1);
            }
        }
        else
            layer_band(l, y0, n, fb, stride, layers[l].scrollx, mark, 0, wx0, wx1);
        CPS_PROF_ADD(4 + l, t2);
    }
}

void CPS_HOT(cps_render_rows)(uint16_t *fb, int stride, int y0, int y1)
{
    CPS_PROF_START(t0);
    for (int y = y0; y < y1;)
    {
        int n = 16 - (y & 15);
        if (n > y1 - y)
            n = y1 - y;
        render_band(fb + (y - y0) * stride, stride, y, n, 0, CPS_W);
        y += n;
    }
    CPS_PROF_ADD(4, t0);
}

/* ---------------------------------------------------------------------------
 * The turned views (cps_render_view): the raster drawn in cells of up to
 * CPS_VIEW_CELL x 16 pixels, within one band (the sprites are listed per
 * band), each then copied turned into the canvas. A band of the view is a
 * strip of the raster: for the upright view up to CPS_VIEW_CELL of its
 * columns, from the right; turned 180 degrees, up to 16 of its rows, from
 * the bottom.
 * ------------------------------------------------------------------------ */

/* The cells' width: the fewer cells, the less each layer's tiles and the
 * band's sprite list are gone over again (64: about a third less drawing
 * than 16, at 2 KB). The upright view's bands up to this many rows (cps1.h). */
#ifndef CPS_VIEW_CELL
#define CPS_VIEW_CELL 64
#endif
static uint16_t CPS_RAM_DATA cell[CPS_VIEW_CELL * 16];

void CPS_HOT(cps_render_view)(int view, uint16_t *fb, int stride, int v0, int v1)
{
    CPS_PROF_START(t0);
    for (int v = v0; v < v1;)
    {
        if (view == CPS_VIEW_UPRIGHT)
        {
            /* view rows v..v+n-1: the raster's columns 383-v down to
             * 384-v-n, all its rows */
            int n = CPS_VIEW_CELL - (v % CPS_VIEW_CELL);
            if (n > v1 - v)
                n = v1 - v;
            const int wx0 = CPS_W - v - n, wx1 = CPS_W - v;
            for (int y = 0; y < CPS_H; y += 16)
            {
                render_band(cell, n, y, 16, wx0, wx1);
                /* raster (wx0 + x, y + r) to view (y + r, 383 - wx0 - x):
                 * two pixels a store (y and the stride are even) */
                for (int x = 0; x < n; x++)
                {
                    uint32_t *d = (uint32_t *)(fb + (CPS_W - 1 - wx0 - x - v0) * stride + y);
                    const uint16_t *c = cell + x;
                    for (int r = 0; r < 16; r += 2)
                        d[r / 2] = c[n * r] | (uint32_t)c[n * (r + 1)] << 16;
                }
            }
            v += n;
        }
        else
        {
            /* view rows v..v+n-1: the raster's rows 223-v up to 224-v-n, in
             * cells of 16 columns, all turned */
            const int rb = CPS_H - 1 - v; /* the raster row of view row v */
            int n = (rb & 15) + 1;        /* up to the band's first row */
            if (n > v1 - v)
                n = v1 - v;
            const int ry0 = rb - n + 1;
            for (int x = 0; x < CPS_W; x += CPS_VIEW_CELL)
            {
                render_band(cell, CPS_VIEW_CELL, ry0, n, x, x + CPS_VIEW_CELL);
                /* raster (x + c, ry0 + r) to view (383 - x - c, 223 - ry0 - r) */
                for (int r = 0; r < n; r++)
                {
                    uint16_t *d = fb + (CPS_H - 1 - ry0 - r - v0) * stride + (CPS_W - 1 - x);
                    const uint16_t *c = cell + CPS_VIEW_CELL * r;
                    for (int k = 0; k < CPS_VIEW_CELL; k++)
                        d[-k] = c[k];
                }
            }
            v += n;
        }
    }
    CPS_PROF_ADD(4, t0);
}
