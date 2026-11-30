/*
 * The machine's state and what the core's files share; not part of the API
 * (cps1.h).
 */
#ifndef CPS_INTERNAL_H
#define CPS_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "cps1.h"
#include "cps_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The frame (cps1.h): it starts at the start of vblank, line 240 of 262; the
 * picture is lines 16-239, so the frame's first 38 lines (240-261 and 0-15)
 * are vblank. */
#define CPS_VBLANK_LINES (CPS_LINES - CPS_VBLANK_LINE + CPS_PIC_TOP)

/* The sound board: the Z80 at 3.579545 MHz, a frame of the board's 512 x 262
 * pixels at 8 MHz: 60,021 cycles. */
#define CPS_SOUND_CLOCK 3579545u
#define CPS_SOUND_PER_FRAME 60021u

/* A page of 64 KB of the 68000's address space: its words at offsets
 * lo..lo+span-1 reached directly through ptr (the offset masked with mask),
 * the rest on the slow side (cps1.c). */
typedef struct
{
    const uint16_t *ptr; /* NULL: all of the page on the slow side */
    uint32_t mask;
    uint32_t lo, span;
    uint8_t type; /* CPS_PG_* */
} cps_page_t;

typedef struct
{
    uint16_t *ptr;
    uint32_t mask;
    uint32_t lo, span;
    uint8_t type;
} cps_wpage_t;

enum
{
    CPS_PG_NONE = 0, /* nothing: reads 0, writes ignored */
    CPS_PG_ROM,      /* the program: writes ignored */
    CPS_PG_IO,       /* 0x800000: the inputs, the CPS-A and CPS-B, the latches */
    CPS_PG_GFXRAM,   /* 0x900000-0x92ffff */
    CPS_PG_RAM,      /* 0xff0000: work RAM */
};

/* The graphics RAM: 192 KB at 0x900000; the CPS-A's bases (16 bits, x 256)
 * reach 256 KB, which is what is allocated (MAME's base & 0x3ffff). */
#define CPS_GFXRAM_BYTES 0x40000u

/* The CPS-A's registers (cps1.h's offsets / 2). */
enum
{
    CPS_A_OBJ_BASE = 0x00 / 2,
    CPS_A_SCROLL1_BASE = 0x02 / 2,
    CPS_A_SCROLL2_BASE = 0x04 / 2,
    CPS_A_SCROLL3_BASE = 0x06 / 2,
    CPS_A_OTHER_BASE = 0x08 / 2,
    CPS_A_PALETTE_BASE = 0x0a / 2,
    CPS_A_SCROLL1_X = 0x0c / 2,
    CPS_A_SCROLL1_Y = 0x0e / 2,
    CPS_A_SCROLL2_X = 0x10 / 2,
    CPS_A_SCROLL2_Y = 0x12 / 2,
    CPS_A_SCROLL3_X = 0x14 / 2,
    CPS_A_SCROLL3_Y = 0x16 / 2,
    CPS_A_STARS1_X = 0x18 / 2,
    CPS_A_STARS1_Y = 0x1a / 2,
    CPS_A_STARS2_X = 0x1c / 2,
    CPS_A_STARS2_Y = 0x1e / 2,
    CPS_A_ROWSCROLL_OFFS = 0x20 / 2,
    CPS_A_VIDEOCONTROL = 0x22 / 2,
};

/* The tiles that are wholly transparent: 2 bits a 64-byte unit of the
 * graphics (an 8x8 tile's two halves; cps_video.c), for up to 8 MB of
 * graphics; from `slow` (PSRAM). */
#define CPS_EMPTY_BYTES 0x8000u

/* The star layers' ROM, as cps_video.c reads it: per layer, 256 rows of 16
 * columns of 32 pixels, a byte each; from `slow`. */
#define CPS_STARS_BYTES (2u * 256u * 16u)

/* The palette RAM: 6 pages of 512 colours (sprites, scroll1, 2, 3, stars 1,
 * 2). */
#define CPS_PAL_ENTRIES 0xc00

typedef struct
{
    int set; /* cps_set_id_t, or -1 */
    int variant;
    cps_fmt_t fmt;
    int samplerate;
    const cps_hw_t *hw;
    const cps_cpsb_t *cpsb;

    /* the data, see cps_part_t */
    const uint8_t *part[CPS_P_COUNT];
    uint32_t part_size[CPS_P_COUNT];

    uint32_t frame_cycles, line_cycles; /* the 68000's, by its clock */

    uint16_t ram[0x8000]; /* 0xff0000-0xffffff */
    uint16_t *gfxram;     /* CPS_GFXRAM_BYTES, from `slow` (PSRAM) */
    uint8_t *empty;       /* CPS_EMPTY_BYTES, from `slow` */
    uint8_t *stars;       /* CPS_STARS_BYTES, from `slow`; for the sets with stars */
    uint16_t cps_a[0x20];
    uint16_t cps_b[0x20];
    uint16_t sprbuf[0x400]; /* the sprite table latched at the last vblank */

    uint8_t dsw[CPS_DIP_PORTS];
    uint32_t inputs;
    uint8_t dial_on;                 /* the set has the dials' uPD4701 */
    uint8_t six_buttons;             /* the CPS-B's extra port has buttons 4-6 */
    uint8_t changer;                 /* the CPS Changer: buttons 4-6 on IN1 and IN0 */
    uint16_t dial[2], dial_start[2]; /* its counters, and where they were reset */
    uint32_t frame;

    cps_event_t events[CPS_MAX_EVENTS];
    int nevents;

    cps_stats_t stats;
    uint32_t fast_bytes;
} cps_t;

extern cps_t m;

/* cps1.c: the 68000's cycle of the frame now */
uint32_t cps_main_cycle_now(void);

/* the graphics RAM at a CPS-A base register, aligned (MAME's cps1_base) */
static inline uint16_t *cps_base(int reg, uint32_t boundary)
{
    uint32_t base = (uint32_t)m.cps_a[reg] * 256u;
    base &= ~(boundary - 1);
    return &m.gfxram[(base & (CPS_GFXRAM_BYTES - 1)) / 2];
}

/* cps_video.c */
void cps_video_init(void);
void cps_video_reset(void);
/* the CPS-B's copy of palette page `page` from the graphics RAM at word
 * src, converted as it is copied (MAME keeps the copy and converts it when
 * drawing, which comes after the frame's copies here: the same colours);
 * all colours 0 (a reset) */
void cps_palette_page(int page, uint32_t src);
void cps_palette_clear(void);
/* the colours as RGB555 (the host harness's hash and dumps) */
const uint16_t *cps_colours(void);

/* cps_fetch.c: copies in the background into SRAM (cps_video.c). A chain
 * is the copies' sizes in words, ended by 0, and their sources
 * (cps_fetch_src), copied one after the other from dst on;
 * cps_fetch_landed(): the words below it are there. */
void cps_fetch_init(void);
void cps_fetch_reset(void);
void cps_fetch_base(const void *base);
uint32_t cps_fetch_src(const void *p);
void cps_fetch_kick(uint32_t *dst, const uint32_t *words, const uint32_t *srcs);
int cps_fetch_busy(void);
const uint32_t *cps_fetch_landed(void);

/* cps_sound.c */
void cps_sound_start(void);
uint32_t cps_sound_pc(void);

/* --- Profiling ---------------------------------------------------------------
 * In CPS_FRAME_STATS builds: CPU cycles summed per part of the frame into
 * cps_prof[]: 0 the 68000, 1 the sound board (2 the YM2151 and 3 the OKI6295
 * included), 4 drawing (5 scroll1, 6 scroll2, 7 scroll3, 8 the sprites
 * included; of 0: 11 the 68000's own runs, 12 the slow side of its bus, 9 the
 * palette copies; of 4: 13 listing the bands' tiles, and of 5-8: 14 the
 * waits for their graphics' fetch). The board provides cps_cycles() and prints the sums. */
#if CPS_FRAME_STATS
#define CPS_NPROF 15
extern uint32_t cps_prof[CPS_NPROF];
uint32_t cps_cycles(void);
#define CPS_PROF_START(t) const uint32_t t = cps_cycles()
#define CPS_PROF_ADD(i, t) (cps_prof[i] += cps_cycles() - (t))
#define CPS_PROF_SUB(i, t) (cps_prof[i] -= cps_cycles() - (t))
#else
#define CPS_PROF_START(t) ((void)0)
#define CPS_PROF_ADD(i, t) ((void)0)
#define CPS_PROF_SUB(i, t) ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif
