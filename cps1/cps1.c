/*
 * CPS1: the 68000's side of the board and the frame, after MAME's
 * capcom/cps1.cpp (main_map, cps1_dsw_r, the latches, cps1_interrupt, the
 * cps1_10MHz machine config) and capcom/cps1_v.cpp (cps1_cps_a_w,
 * cps1_cps_b_r/w, cps1_build_palette, cps1_objram_latch) (license
 * BSD-3-Clause, copyright-holders Paul Leaman).
 *
 * The 68000's memory map (main_map):
 *   000000-3fffff  ROM
 *   800000-800007  the players' inputs (P2 in the high byte), mirrored
 *   800018-80001f  the system inputs and DIP switches A, B, C, in the high
 *                  bytes
 *   800030-800037  coin counters and lockouts (not emulated)
 *   800100-80013f  the CPS-A's registers (written only)
 *   800040, 800048 Forgotten Worlds: the dials' counters reset (uPD4701)
 *   800052-800055  ... player 1's dial read, 80005a-80005d player 2's
 *   800140-80017f  the CPS-B's: where its registers are differs from board
 *                  to board (cps_cpsb_t); what it reads is its ID, the
 *                  multiplier's product, extra inputs, or 0xffff
 *   800180-800187  the sound command; 800188-80018f the second latch
 *   900000-92ffff  the graphics RAM: the tile maps, the sprite table, the
 *                  row scroll table and the palette, where the CPS-A's base
 *                  registers say
 *   ff0000-ffffff  work RAM
 * Interrupts: 2 at the start of vblank (line 240), held until acknowledged.
 *
 * The CPS-B copies the palette out of the graphics RAM when the palette base
 * register is written (MAME does it at once; so does this), and the sprite
 * table is latched at the start of vblank: the picture of a frame shows the
 * sprites of the frame before.
 *
 * From pico-robocop2's r2.c (from pico-robocop's, pico-system16's s16.c,
 * pico-tmnt's, pico-rastan's and pico-salamander's).
 */
#include "cps_internal.h"
#include "cps_bus.h"
#include "m68k.h"

cps_t m = {.set = -1};

cps_page_t cps_rd[256];
cps_wpage_t cps_wr[256];
const uint16_t *cps_fetch_page[CPS_FETCH_PAGES];

/* what is not mapped executes as zeros */
static const uint16_t zero_page[2048];

/* The 4 KB pages of the program ROM kept in SRAM, by their offset in the
 * ROM, in order of how much they are read (the host harness's --profile of
 * attract mode and scripted play): per set. */
#define NHOT_MAX 16
static uint16_t *hot_copy[NHOT_MAX]; /* the SRAM copies */
static uint16_t hot_page[NHOT_MAX];  /* their ROM offset / 4 KB */
static int nhot;

/* the SRAM copy of a page of the ROM, or NULL */
static const uint16_t *hot_copy_of(int page)
{
    for (int i = 0; i < nhot; i++)
        if (hot_page[i] == page)
            return hot_copy[i];
    return NULL;
}

#if CPS_FRAME_STATS
uint32_t cps_prof[CPS_NPROF];
#endif

/* the 68000's cycles of this frame run so far (the last frame's overshoot
 * included) */
static int32_t done;
static int32_t debt;
/* the 68000's interrupt lines (bit n: level n), held until acknowledged */
static uint8_t irq_lines;

uint32_t CPS_HOT(cps_main_cycle_now)(void)
{
    int32_t cycle = done + m68k_cycles_run();
    if (cycle < 0)
        cycle = 0;
    return (uint32_t)cycle;
}

uint32_t cps_frame_cycles(void)
{
    return m.frame_cycles;
}

static int fast_cpu = 1;

/* 512 pixels of the 8 MHz pixel clock a line, 64 us: the clock / 15625; a
 * quarter more for the fast 68000 (the clock / 12500, 80 us) */
static void set_frame_cycles(void)
{
    m.line_cycles = m.hw->clock / (fast_cpu ? 12500u : 15625u);
    m.frame_cycles = m.line_cycles * CPS_LINES;
}

void cps_set_fast_cpu(int fast)
{
    fast_cpu = fast != 0;
    if (m.hw)
        set_frame_cycles();
}

static void CPS_HOT(update_irq)(void)
{
    int level = 0;
    for (int l = 7; l > 0; l--)
        if (irq_lines & (1 << l))
        {
            level = l;
            break;
        }
    m68k_set_irq((unsigned)level);
}

/* MAME's irqack_r: the acknowledge clears both IPL1 and IPL2 */
int CPS_HOT(cps_m68k_int_ack)(int level)
{
    (void)level;
    irq_lines &= (uint8_t) ~((1 << 2) | (1 << 4));
    update_irq();
    return M68K_INT_ACK_AUTOVECTOR;
}

static void CPS_HOT(add_event)(uint8_t kind, uint8_t value)
{
    if (m.nevents >= CPS_MAX_EVENTS)
    {
        m.stats.events_dropped++;
        return;
    }
    cps_event_t *e = &m.events[m.nevents++];
    e->cycle = cps_main_cycle_now();
    if (e->cycle >= m.frame_cycles)
        e->cycle = m.frame_cycles - 1;
    e->kind = kind;
    e->value = value;
}

/* --- The inputs ------------------------------------------------------------ */

/* 0x800000: the players, active low, P1 in the low byte */
static uint16_t CPS_HOT(in1)(void)
{
    uint32_t v = m.inputs & 0xffff;
    if (m.changer)
    {
        /* the CPS Changer's button 4 is the players' fourth bit */
        if (m.inputs & CPS_IN_X4)
            v |= CPS_IN_B4;
        if (m.inputs & CPS_IN_X_P2(CPS_IN_X4))
            v |= CPS_IN_P2(CPS_IN_B4);
    }
    return (uint16_t)~v;
}

/* 0x800018's high byte: coins, service, starts, active low */
static uint8_t CPS_HOT(in0)(void)
{
    unsigned v = 0xff;
    if (m.hw->qsound && (m.inputs & CPS_IN_TEST))
        v &= ~0x40u; /* MAME's PORT_SERVICE_NO_TOGGLE(0x40) */
    if (m.changer)
    {
        /* MAME's sfzch port: buttons 5 and 6 and the pads' select buttons
         * where the arcade boards have coins and service (coin = select) */
        static const uint32_t bit[8] = {CPS_IN_X5,    CPS_IN_X_P2(CPS_IN_X5), CPS_IN_COIN1, CPS_IN_COIN2,
                                        CPS_IN_START1, CPS_IN_START2,         CPS_IN_X6,    CPS_IN_X_P2(CPS_IN_X6)};
        for (int i = 0; i < 8; i++)
            if (m.inputs & bit[i])
                v &= ~(1u << i);
        return (uint8_t)v;
    }
    if (m.inputs & CPS_IN_COIN1)
        v &= ~0x01u;
    if (m.inputs & CPS_IN_COIN2)
        v &= ~0x02u;
    if (m.inputs & CPS_IN_SERVICE)
        v &= ~0x04u;
    if (m.inputs & CPS_IN_START1)
        v &= ~0x10u;
    if (m.inputs & CPS_IN_START2)
        v &= ~0x20u;
    return (uint8_t)v;
}

/* Forgotten Worlds' dials (MAME's forgottn_map, upd4701_device): a 12-bit
 * counter each, read as how far it went since its last reset; the low byte
 * at the first word's low byte, the high 4 bits at the second's (its button
 * bits 12-15 are not wired). */
static uint16_t dial_read(unsigned o)
{
    const int p = o >= 0x5a;
    const unsigned d = (unsigned)(m.dial[p] - m.dial_start[p]) & 0xfff;
    return (uint16_t)((o - (p ? 0x5au : 0x52u)) >= 2 ? d >> 8 : d & 0xff);
}

static void dial_frame(void)
{
    static const uint32_t dec[2] = {CPS_IN_DIAL1_DEC, CPS_IN_DIAL2_DEC};
    static const uint32_t inc[2] = {CPS_IN_DIAL1_INC, CPS_IN_DIAL2_INC};
    for (int p = 0; p < 2; p++)
    {
        if (m.inputs & dec[p])
            m.dial[p] = (uint16_t)(m.dial[p] - CPS_DIAL_STEP);
        if (m.inputs & inc[p])
            m.dial[p] = (uint16_t)(m.dial[p] + CPS_DIAL_STEP);
    }
}

/* ---------------------------------------------------------------------------
 * The page tables: the map is fixed
 * ------------------------------------------------------------------------ */

static void map_page(int p, const uint16_t *rd, uint16_t *wr, uint32_t mask, uint32_t lo, uint32_t span,
                     uint8_t type)
{
    cps_rd[p].ptr = rd;
    cps_rd[p].mask = mask;
    cps_rd[p].lo = lo;
    cps_rd[p].span = span;
    cps_rd[p].type = type;
    cps_wr[p].ptr = wr;
    cps_wr[p].mask = mask;
    cps_wr[p].lo = lo;
    cps_wr[p].span = span;
    cps_wr[p].type = type;
}

static void map_pages(void)
{
    for (int p = 0; p < 256; p++)
        map_page(p, NULL, NULL, 0xffff, 0, 0x10000, CPS_PG_NONE);
    const uint16_t *rom = (const uint16_t *)m.part[CPS_P_MAIN];
    const uint32_t rom_size = m.part_size[CPS_P_MAIN];
    for (uint32_t p = 0; p < rom_size >> 16 && p < 0x40; p++)
        map_page((int)p, rom + (p << 15), NULL, 0xffff, 0, 0x10000, CPS_PG_ROM);
    for (int p = 0x40; p < 0x80; p++)
        map_page(p, NULL, NULL, 0xffff, 0, 0, CPS_PG_ROM); /* the rest of the ROM space: zeros */
    map_page(0x80, NULL, NULL, 0xffff, 0, 0, CPS_PG_IO);
    for (int p = 0; p < 3; p++)
        map_page(0x90 + p, m.gfxram + p * 0x8000, m.gfxram + p * 0x8000, 0xffff, 0, 0x10000, CPS_PG_GFXRAM);
    map_page(0xff, m.ram, m.ram, 0xffff, 0, 0x10000, CPS_PG_RAM);
    if (m.hw->qsound)
    {
        /* the QSound board's (qsound_main_map): the sound ROM read, the
         * shared RAM, players 3 and 4 and the EEPROM, all on the slow side */
        map_page(0xf0, NULL, NULL, 0xffff, 0, 0, CPS_PG_QSOUND);
        map_page(0xf1, NULL, NULL, 0xffff, 0, 0, CPS_PG_QSOUND);
    }

    /* instruction fetches in the program's first 2 MB: 4 KB pages */
    for (int page = 0; page < CPS_FETCH_PAGES; page++)
    {
        const uint32_t ro = (uint32_t)page << 12;
        if (ro < rom_size)
        {
            const uint16_t *hot = hot_copy_of(page);
            cps_fetch_page[page] = hot ? hot : rom + ro / 2;
        }
        else
            cps_fetch_page[page] = zero_page;
    }
}

/* ---------------------------------------------------------------------------
 * The CPS-A and CPS-B
 * ------------------------------------------------------------------------ */

static inline void combine(uint16_t *r, unsigned v, unsigned mask)
{
    *r = (uint16_t)((*r & ~mask) | (v & mask));
}

/* MAME's cps1_build_palette: the pages the palette control register names
 * copied from the graphics RAM at the palette base; when the first pages are
 * left out, the next ones are taken from the base on. */
static void CPS_HOT(build_palette)(void)
{
    CPS_PROF_START(t0);
    const uint32_t wmask = CPS_GFXRAM_BYTES / 2 - 1;
    const uint32_t base = (uint32_t)(cps_base(CPS_A_PALETTE_BASE, 0x400) - m.gfxram);
    const int pc = m.cpsb->palette_control;
    const unsigned ctrl = pc >= 0 ? m.cps_b[pc / 2] : 0;
    uint32_t src = base;
    for (int page = 0; page < 6; page++)
    {
        if ((ctrl >> page) & 1)
        {
            cps_palette_page(page, src & wmask);
            src += 0x200;
        }
        else if (src != base)
            src += 0x200;
    }
    m.stats.palette_copies++;
    CPS_PROF_ADD(9, t0);
}

static void CPS_HOT(cps_a_w)(unsigned reg, unsigned v, unsigned mask)
{
    combine(&m.cps_a[reg], v, mask);
    if (reg == CPS_A_PALETTE_BASE)
        build_palette();
}

static unsigned CPS_HOT(cps_b_r)(unsigned offset)
{
    const cps_cpsb_t *b = m.cpsb;
    if ((int)offset == b->id_addr)
        return (uint16_t)b->id_value;
    if (b->mult_lo >= 0 && (int)offset == b->mult_lo)
        return ((uint32_t)m.cps_b[b->mult_factor1 / 2] * m.cps_b[b->mult_factor2 / 2]) & 0xffff;
    if (b->mult_hi >= 0 && (int)offset == b->mult_hi)
        return ((uint32_t)m.cps_b[b->mult_factor1 / 2] * m.cps_b[b->mult_factor2 / 2]) >> 16;
    if (m.hw->in2_addr && offset == m.hw->in2_addr)
    {
        if (!m.six_buttons)
            return 0xff; /* the third player (none yet) */
        /* buttons 4-6: player 1 in bits 0-2, player 2 in bits 4-6 */
        const unsigned x = (m.inputs / CPS_IN_X4) & 0x3f;
        return (uint16_t)~((x & 7) | (x & 0x38) << 1) & 0xff;
    }
    if (m.hw->in3_addr && offset == m.hw->in3_addr)
        return 0xff; /* the fourth */
    return 0xffff;
}

/* ---------------------------------------------------------------------------
 * The slow side of the bus: page 0x80
 * ------------------------------------------------------------------------ */

#ifndef PICO_ON_DEVICE
uint32_t cps_slow_count[256][2]; /* host harness: slow reads, writes per page */
#endif

/* the EEPROM's time: the 68000's cycles since the reset */
static uint64_t CPS_HOT(eeprom_now)(void)
{
    return (uint64_t)m.frame * m.frame_cycles + cps_main_cycle_now();
}

/* 0xf00000-0xf1ffff on the QSound board (MAME's qsound_main_map) */
static unsigned CPS_HOT(qsound_read)(unsigned a)
{
    const unsigned o = a & 0xffff;
    if ((a & 0xff0000) == 0xf00000)
    {
        /* the sound CPU's ROM as it is (Slam Masters' protection); MAME
         * reads 0 without its copy */
        const unsigned k = o >> 1;
        return m.hw->audio_raw && k < m.part_size[CPS_P_AUDIO] ? m.part[CPS_P_AUDIO][k] | 0xff00u : 0;
    }
    if (o >= 0x8000 && o < 0xa000)
    {
        cps_m68k_changes++; /* the Z80's side of it changes between frames: not a polling loop to skip */
        return cps_qsound_ram_read(0, (o - 0x8000) >> 1) | 0xff00u;
    }
    if (o >= 0xe000)
    {
        cps_m68k_changes++;
        return cps_qsound_ram_read(1, (o - 0xe000) >> 1) | 0xff00u;
    }
    if (o == 0xc000 || o == 0xc002)
        return 0x00ff; /* players 3 and 4: none */
    if (o == 0xc006)
    {
        cps_m68k_changes++;
        return (unsigned)eeprom93c46_do(&m.eeprom, eeprom_now());
    }
    return 0;
}

static unsigned CPS_HOT(read_word)(unsigned a)
{
#ifndef PICO_ON_DEVICE
    cps_slow_count[(a >> 16) & 0xff][0]++;
#endif
    const unsigned o = a & 0xffff;
    if (cps_rd[(a >> 16) & 0xff].type == CPS_PG_QSOUND)
        return qsound_read(a);
    if (cps_rd[(a >> 16) & 0xff].type != CPS_PG_IO)
        return 0;
    if (o < 0x08)
        return in1();
    if (o >= 0x18 && o < 0x20)
    {
        const unsigned k = (o - 0x18) >> 1;
        const unsigned in = k == 0 ? in0() : m.dsw[k - 1];
        return (in << 8) | 0xff;
    }
    if (o >= 0x140 && o < 0x180)
    {
        cps_m68k_changes++;
        return cps_b_r(o - 0x140);
    }
    if (m.dial_on && ((o >= 0x52 && o < 0x56) || (o >= 0x5a && o < 0x5e)))
        return dial_read(o);
    return 0;
}

unsigned CPS_HOT(cps_m68k_read16_slow)(unsigned a)
{
    CPS_PROF_START(t0);
    const unsigned w = read_word(a);
    CPS_PROF_ADD(12, t0);
    return w;
}

unsigned CPS_HOT(cps_m68k_read8_slow)(unsigned a)
{
    CPS_PROF_START(t0);
    const unsigned w = read_word(a & ~1u);
    const unsigned r = (a & 1) ? (w & 0xff) : (w >> 8);
    CPS_PROF_ADD(12, t0);
    return r;
}

/* a write of 16 bits or 8 (mask: the byte lanes, 0xff00 the high one) */
static void CPS_HOT(write_slow)(unsigned a, unsigned v, unsigned mask)
{
#ifndef PICO_ON_DEVICE
    cps_slow_count[(a >> 16) & 0xff][1]++;
#endif
    const unsigned o = a & 0xffff;
    if (cps_wr[(a >> 16) & 0xff].type == CPS_PG_QSOUND)
    {
        /* the shared RAM and the EEPROM's lines take the low byte; the coin
         * control of players 3 and 4 (0xf1c004) is not kept */
        if ((a & 0xff0000) == 0xf10000 && (mask & 0xff))
        {
            if (o >= 0x8000 && o < 0xa000)
                cps_qsound_ram_write(0, (o - 0x8000) >> 1, (uint8_t)v);
            else if (o >= 0xe000)
                cps_qsound_ram_write(1, (o - 0xe000) >> 1, (uint8_t)v);
            else if (o == 0xc006)
                eeprom93c46_write(&m.eeprom, v & 1, (v >> 6) & 1, (v >> 7) & 1, eeprom_now());
        }
        cps_m68k_changes++;
        return;
    }
    if (cps_wr[(a >> 16) & 0xff].type != CPS_PG_IO)
        return;
    if (o >= 0x100 && o < 0x140)
        cps_a_w((o - 0x100) >> 1, v, mask);
    else if (o >= 0x140 && o < 0x180)
        combine(&m.cps_b[(o - 0x140) >> 1], v, mask);
    else if (m.hw->qsound)
        ; /* no sound latches on the QSound board */
    else if (o >= 0x180 && o < 0x188)
    {
        /* MAME's cps1_soundlatch_w: the low byte, or the high one alone */
        add_event(CPS_EV_LATCH, (uint8_t)((mask & 0xff) ? v & 0xff : v >> 8));
        m.stats.latch_writes++;
    }
    else if (o >= 0x188 && o < 0x190)
    {
        if (mask & 0xff)
            add_event(CPS_EV_LATCH2, (uint8_t)(v & 0xff));
    }
    else if (m.dial_on && (o == 0x40 || o == 0x48) && (mask & 0xff))
        m.dial_start[o == 0x48] = m.dial[o == 0x48];
    cps_m68k_changes++;
}

void CPS_HOT(cps_m68k_write16_slow)(unsigned a, unsigned v)
{
    CPS_PROF_START(t0);
    write_slow(a & 0xffffff, v & 0xffff, 0xffff);
    CPS_PROF_ADD(12, t0);
}

void CPS_HOT(cps_m68k_write8_slow)(unsigned a, unsigned v)
{
    CPS_PROF_START(t0);
    v &= 0xff;
    if (a & 1)
        write_slow(a & 0xfffffe, v, 0x00ff);
    else
        write_slow(a & 0xfffffe, v << 8, 0xff00);
    CPS_PROF_ADD(12, t0);
}

/* ---------------------------------------------------------------------------
 * Life cycle
 * ------------------------------------------------------------------------ */

void cps_init(cps_fmt_t fmt, int samplerate)
{
    m.fmt = fmt;
    m.samplerate = samplerate;
    m.set = -1;
    for (int p = 0; p < CPS_FETCH_PAGES; p++)
        cps_fetch_page[p] = zero_page;
    cps_video_init();
}

/* The hot pages of each game, by ROM offset / 4 KB, measured on its first
 * version (the host harness's --profile): Ghouls'n Ghosts' from attract mode
 * and play (74% of the instructions; tested on the board in wave 1), the
 * others' from scripted play (64-94%). Other versions are laid out alike, or
 * only run slower. */
typedef struct
{
    uint8_t n;
    uint8_t page[NHOT_MAX];
} hot_pages_t;

static const hot_pages_t hot_pages[CPS_SET_COUNT] = {
    [CPS_SET_GHOULS] = {8, {0, 84, 14, 13, 85, 4, 21, 104}},
    [CPS_SET_STRIDER] = {8, {111, 0, 108, 1, 112, 105, 27, 6}},
    [CPS_SET_FORGOTTN] = {8, {0, 4, 8, 3, 6, 20, 1, 7}},
    [CPS_SET_DYNWAR] = {8, {0, 11, 9, 4, 6, 8, 10, 65}},
    [CPS_SET_WILLOW] = {8, {47, 1, 59, 2, 15, 3, 56, 44}},
    [CPS_SET_UNSQUAD] = {8, {0, 6, 7, 13, 11, 1, 67, 10}},
    [CPS_SET_FFIGHT] = {8, {0, 22, 5, 8, 3, 97, 4, 2}},
    [CPS_SET_MSWORD] = {8, {4, 0, 3, 2, 11, 8, 5, 7}},
    [CPS_SET_MTWINS] = {8, {0, 2, 14, 15, 3, 5, 13, 1}},
    [CPS_SET_NEMO] = {8, {87, 0, 2, 65, 3, 1, 5, 66}},
    [CPS_SET_CAWING] = {8, {0, 100, 2, 101, 79, 1, 20, 66}},
    [CPS_SET_G3WONDERS] = {8, {1, 109, 110, 15, 35, 0, 111, 30}},
    [CPS_SET_KOD] = {8, {0, 6, 15, 13, 1, 7, 2, 8}},
    [CPS_SET_CAPTCOMM] = {8, {0, 7, 5, 1, 4, 3, 28, 26}},
    [CPS_SET_KNIGHTS] = {8, {0, 15, 11, 3, 14, 7, 1, 9}},
    [CPS_SET_G1941] = {8, {0, 1, 84, 15, 85, 2, 40, 4}},
    [CPS_SET_MERCS] = {8, {5, 0, 6, 4, 45, 36, 3, 9}},
    [CPS_SET_VARTH] = {8, {0, 1, 3, 112, 78, 31, 2, 5}},
    [CPS_SET_SF2] = {8, {127, 0, 2, 9, 1, 16, 50, 126}},
    [CPS_SET_SF2CE] = {8, {0, 9, 20, 1, 55, 3, 2, 59}},
    [CPS_SET_SF2HF] = {8, {46, 81, 4, 29, 28, 6, 80, 2}},
    [CPS_SET_MEGAMAN] = {8, {3, 0, 17, 30, 1, 29, 13, 14}},
    [CPS_SET_SFZCH] = {8, {16, 1, 19, 26, 0, 20, 25, 27}},
    /* the QSound games: 4 pages, the sound CPU's hottest code the rest of
     * the arena (cps_qsound_hot) */
    [CPS_SET_WOF] = {4, {0, 93, 82, 1}},
    [CPS_SET_DINO] = {4, {0, 20, 35, 24}},
    [CPS_SET_PUNISHER] = {4, {0, 21, 20, 1}},
    [CPS_SET_SLAMMAST] = {4, {64, 0, 65, 113}},
    [CPS_SET_MBOMBRD] = {4, {64, 0, 68, 67}},
    [CPS_SET_WOFCH] = {4, {0, 99, 1, 88}},
};

_Static_assert(CPS_RESERVED_BYTES ==
                   CPS_GFXRAM_BYTES + CPS_EMPTY_BYTES + CPS_STARS_BYTES + CPS_EVENTS_BYTES + CPS_QSOUND_BYTES,
               "cps1.h");
_Static_assert(sizeof(cps_event_t) * CPS_MAX_EVENTS == CPS_EVENTS_BYTES, "cps1.h");

int cps_reserve(cps_alloc_fn slow)
{
    if (!m.gfxram)
        m.gfxram = (uint16_t *)slow(CPS_GFXRAM_BYTES);
    if (!m.empty)
        m.empty = (uint8_t *)slow(CPS_EMPTY_BYTES);
    if (!m.stars)
        m.stars = (uint8_t *)slow(CPS_STARS_BYTES);
    if (!m.events)
        m.events = (cps_event_t *)slow(CPS_EVENTS_BYTES);
    return m.gfxram && m.empty && m.stars && m.events && cps_qsound_reserve(slow);
}

int cps_start(cps_set_id_t set, int variant, const uint8_t *const *parts, const uint32_t *part_sizes,
              cps_alloc_fn fast, cps_alloc_fn slow)
{
    if ((int)set < 0 || set >= CPS_SET_COUNT || variant < 0 || variant >= cps_sets[set].nvariants)
        return 0;
    m.set = -1;
    m.fast_bytes = 0;
    for (int p = 0; p < CPS_P_COUNT; p++)
    {
        m.part[p] = parts[p];
        m.part_size[p] = part_sizes[p];
    }
    m.hw = &cps_sets[set].hw[variant];
    m.cpsb = m.hw->cpsb;
    m.dial_on = (cps_sets[set].controls & CPS_CTRL_DIAL) != 0;
    m.six_buttons = cps_sets[set].buttons >= 5 && m.hw->in2_addr; /* not the quiz games: button 4 on IN1 */
    m.changer = (cps_sets[set].controls & CPS_CTRL_CHANGER) != 0;
    set_frame_cycles();

    /* the graphics RAM and the transparent tiles' bits: once, kept across
     * sets */
    if (!m.gfxram)
    {
        m.gfxram = slow ? (uint16_t *)slow(CPS_GFXRAM_BYTES) : NULL;
        if (!m.gfxram)
            return 0;
    }
    if (!m.empty)
    {
        m.empty = slow ? (uint8_t *)slow(CPS_EMPTY_BYTES) : NULL;
        if (!m.empty)
            return 0;
    }
    if (m.hw->stars && !m.stars)
    {
        m.stars = slow ? (uint8_t *)slow(CPS_STARS_BYTES) : NULL;
        if (!m.stars)
            return 0;
    }
    if (!m.events)
    {
        m.events = slow ? (cps_event_t *)slow(CPS_EVENTS_BYTES) : NULL;
        if (!m.events)
            return 0;
    }
    if (m.hw->qsound)
    {
        if (!cps_qsound_start(slow))
            return 0;
        eeprom93c46_init(&m.eeprom, m.hw->clock);
    }

    /* the hottest pages of the program ROM, copied into SRAM */
    nhot = 0;
    const hot_pages_t *hot = &hot_pages[set];
    for (int i = 0; i < hot->n && i < NHOT_MAX; i++)
    {
        const uint32_t ro = (uint32_t)hot->page[i] << 12;
        if (ro + 4096 > part_sizes[CPS_P_MAIN])
            continue;
        uint16_t *copy = fast ? (uint16_t *)fast(4096) : NULL;
        if (!copy)
            break;
        memcpy(copy, parts[CPS_P_MAIN] + ro, 4096);
        hot_copy[nhot] = copy;
        hot_page[nhot++] = (uint16_t)(ro >> 12);
        m.fast_bytes += 4096;
    }
    /* the QSound board's sound CPU: its hottest code, in what is left */
    if (m.hw->qsound)
        m.fast_bytes += cps_qsound_hot(fast);

    uint8_t dips[CPS_DIP_PORTS];
    cps_dip_defaults(set, variant, dips);
    cps_set_dips(dips);
    m.set = set;
    m.variant = variant;

    static int cpu_done;
    if (!cpu_done)
    {
        m68k_init();
        m68k_set_cpu_type(M68K_CPU_TYPE_68000);
        cpu_done = 1;
    }
    cps_sound_start();
    cps_reset();
    return 1;
}

int cps_running(void)
{
    return m.set;
}

uint32_t cps_fast_bytes(void)
{
    return m.fast_bytes;
}

const cps_stats_t *cps_stats(void)
{
    m.stats.main_pc = m68k_get_reg(NULL, M68K_REG_PC);
    m.stats.sound_pc = m.hw && m.hw->qsound ? cps_qsound_pc() : cps_sound_pc();
    extern uint32_t cps_m68k_spins;
    m.stats.m68k_spins = cps_m68k_spins;
    return &m.stats;
}

uint8_t *cps_eeprom(int *changed)
{
    if (m.set < 0 || !m.hw->qsound)
    {
        if (changed)
            *changed = 0;
        return NULL;
    }
    if (changed)
    {
        *changed = m.eeprom.dirty;
        m.eeprom.dirty = 0;
    }
    return m.eeprom.cells;
}

void cps_set_dips(const uint8_t *ports)
{
    for (int p = 0; p < CPS_DIP_PORTS; p++)
        m.dsw[p] = ports[p];
}

void cps_reset(void)
{
    if (m.set < 0)
        return;
    memset(m.ram, 0, sizeof(m.ram));
    memset(m.gfxram, 0, CPS_GFXRAM_BYTES);
    memset(m.cps_a, 0, sizeof(m.cps_a));
    memset(m.cps_b, 0, sizeof(m.cps_b));
    cps_palette_clear();
    memset(m.sprbuf, 0, sizeof(m.sprbuf));
    /* MAME's video_start: the CPS-A's bases at power-on */
    m.cps_a[CPS_A_OBJ_BASE] = 0x9200;
    m.cps_a[CPS_A_SCROLL1_BASE] = 0x9000;
    m.cps_a[CPS_A_SCROLL2_BASE] = 0x9040;
    m.cps_a[CPS_A_SCROLL3_BASE] = 0x9080;
    m.cps_a[CPS_A_OTHER_BASE] = 0x9100;
    m.nevents = 0;
    m.frame = 0;
    m.dial[0] = m.dial[1] = m.dial_start[0] = m.dial_start[1] = 0;
    done = debt = 0;
    irq_lines = 0;
    memset(&m.stats, 0, sizeof(m.stats));
    map_pages();
    cps_video_reset();
    if (m.hw->qsound)
    {
        cps_qsound_reset();
        eeprom93c46_reset(&m.eeprom); /* the cells kept */
    }
    m68k_set_irq(0);
    m68k_pulse_reset();
}

/* ---------------------------------------------------------------------------
 * Running
 * ------------------------------------------------------------------------ */

void CPS_HOT(cps_run_frame)(uint32_t inputs)
{
    if (m.set < 0)
        return;
    m.inputs = inputs;
    m.nevents = 0;
    if (m.hw->qsound)
        cps_qsound_frame_begin();
    if (m.dial_on)
        dial_frame();
    CPS_PROF_START(t0);

    /* the start of vblank: the sprite table latched (MAME's
     * cps1_objram_latch, after the picture before was drawn), IRQ 2 held
     * until acknowledged */
    {
        const uint32_t wmask = CPS_GFXRAM_BYTES / 2 - 1;
        const uint32_t obj = (uint32_t)(cps_base(CPS_A_OBJ_BASE, 0x800) - m.gfxram);
        for (int k = 0; k < 0x400; k++)
            m.sprbuf[k] = m.gfxram[(obj + (uint32_t)k) & wmask];
    }
    irq_lines |= 1 << 2;
    update_irq();
    m.stats.main_irqs++;

    done = debt;
    while (done < (int32_t)m.frame_cycles)
    {
        CPS_PROF_START(t1);
        done += m68k_execute((int)m.frame_cycles - done);
        CPS_PROF_ADD(11, t1);
    }
    debt = done - (int32_t)m.frame_cycles;
    m.frame++;
    CPS_PROF_ADD(0, t0);
    if (m.nevents > (int)m.stats.max_events)
        m.stats.max_events = (uint32_t)m.nevents;
}

int cps_take_events(const cps_event_t **events)
{
    *events = m.events;
    return m.nevents;
}
