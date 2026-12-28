/*
 * picoCPS1 - Capcom CPS1 games for RP2350 boards with HSTX video output and
 * PSRAM: Ghouls'n Ghosts (Daimakaimura) first.
 *
 * Boots the pico_shared framework, finds the ROM sets on the SD card, and
 * runs the board (cps1/) one frame per display frame. The core has no Pico
 * dependencies and is shared with the host harness in hosttest/; this file
 * wires it to the display, audio and controller drivers and to the settings
 * menu.
 *
 * Like the other arcade games of this family there is no ROM browser:
 *   - menu() is never called; only the settings menu is used (SELECT + START, or SELECT alone
 *     outside a game).
 *   - each game is read from its folder below /roms/arcade (GHOULS): MAME's
 *     zip, merged, or a split clone zip, as a zip or unzipped.
 *   - the machine's data (up to 6.2 MB) is built in PSRAM at every start; a
 *     board without PSRAM shows a screen saying so.
 *
 * The picture is 384x224, wider than pico_shared's 320x240 canvas: while a
 * game runs the framebuffer is 384x224, which the HSTX driver stretches 3:5
 * to the display's 640 columns, each row on two lines (HSTX_MAX_FRAME_WIDTH
 * in CMakeLists.txt); the menus and the other screens use the 320x240 one.
 *
 * The board runs at 384 MHz, as pico-salamander does: the 68000, the drawing
 * and the controllers on core0; the sound board (the Z80 and its chips) on
 * core1 between the display's interrupts, a frame behind, from the main CPU's
 * writes to it.
 *
 * Built from pico-robocop2's main.cpp (from pico-robocop's, from
 * pico-system16's).
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "pico/stdlib.h"
#include "pico/rand.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"

#include "ff.h"
#include "tusb.h"

#include "FrensHelpers.h"
// pico-bootLoader attract mode may start this application (bootloader builds only, see
// pico_shared/attract.h); not on a board without PSRAM, where the loader also leaves it out of
// its menu.
#include "FrensFonts.h"
#include "carousel.h"
#include "carousel_art.h"
#include "arcade_ui.h"
#include "gamepad.h"
#include "menu.h"
#include "menu_settings.h"
#include "nespad.h"
#include "settings.h"
#include "vumeter.h"
#include "wiipad.h"

#include "PicoPlusPsram.h"
#include "hardware/xip_cache.h"
#include "miniz.h"

#include "cps1.h"
#include "cps_input.h"

#if !HSTX
#error "picoCPS1 needs a board with HSTX video output"
#endif

// 384 MHz at 1.35 V on every board: 8 x 48 MHz, so USB runs from PLL_SYS and
// PLL_USB is the 126 MHz HSTX clock (pico_shared's setClocksAndStartStdio).
// Fixed: the Overclock entry of the settings menu is not offered.
#define CPS_CLOCKFREQ_KHZ 384000
#define CPS_VOLTAGE VREG_VOLTAGE_1_35

// Must be a power of two (util::RingBuffer asserts it). It holds the audio
// cushion (see pushAudio()) plus a whole frame of 735 samples. The I2S ring of
// pico_shared is given the same size in CMakeLists.txt.
#define AUDIOBUFFERSIZE 2048

// The picture is drawn in bands of DRAW_BAND rows (see presentFrame()) into
// the 384x224 framebuffer, which the display shows between 16 black lines
// above and below: as a 320x240 canvas with the picture 8 rows down, for
// the display's timing (rowSentUs). A vertical game's upright picture is a
// 224x384 framebuffer, its rows scaled to the display's 480 lines.
#define DRAW_BAND 16

#if FRENS_LCD
// HDMI reads a row just after it has been drawn; the SPI LCD (FRENS_LCD) reads
// the framebuffer at any moment, a column at a time. A band of the raster view
// drawn straight into the framebuffer, layer by layer, would show half drawn
// there (little blocks without the layers in front), so on the LCD it is drawn
// here and copied into the framebuffer in whole rows. (The turned views are
// drawn in cells and copied already: cps_render_view.)
static uint16_t __attribute__((aligned(4))) bandBuf[DRAW_BAND * CPS_W];
#endif
#define PIC_Y ((SCREENHEIGHT - CPS_H) / 2)

#define SAMPLERATE 44100
#define SAMPLES_PER_FRAME (SAMPLERATE / 60) // 735

#define ROMROOT "/roms/arcade"
// pico-bootLoader's attract mode: picoCPS1 takes part when one of the games'
// folders is on the card
FRENS_ATTRACT_DIRS_PSRAM(CPS_ATTRACT_DIRS(ROMROOT));
#define SAVEDIR GAMESAVEDIR "/CPS1" // the game chosen last and the DIP switches
#define LASTSET_FILE SAVEDIR "/LASTSET.TXT"

// The carousel never starts a game by itself (0), except in a build for timing
// on the board (CMake CPS_FORCE_SET): that one after ten seconds without input.
#ifdef CPS_FORCE_SET
#define CHOOSER_TIMEOUT_FRAMES (10 * 60)
#else
#define CHOOSER_TIMEOUT_FRAMES 0
#endif

// 1: print the time spent per part of a frame over the serial console every
// 5 seconds. For measuring a board.
#ifndef CPS_FRAME_STATS
#define CPS_FRAME_STATS 0
#endif

// Output gains in Q8 (256 = unity). The board's mix peaks at about half of
// full scale; the I2S DAC drives the amplifier or headphones directly and gets
// a quarter, as in pico-galagino.
#ifndef DVI_AUDIO_GAIN_Q8
#define DVI_AUDIO_GAIN_Q8 256
#endif
#ifndef EXT_AUDIO_GAIN_Q8
#define EXT_AUDIO_GAIN_Q8 64
#endif

// SRAM the core keeps for good: the main CPU's most read pages of program ROM
// (see cps_start). A fixed arena, so that its cost shows at link time, and the heap
// the drivers need is never taken. Six pages: with the graphics fetched past the
// XIP cache (cps1/cps_fetch.c), eight did not run the 68000 any faster.
#ifndef CPS_ARENA_SIZE
#define CPS_ARENA_SIZE (24 * 1024)
#endif

static int16_t audioBuf[2 * SAMPLES_PER_FRAME]; // stereo, interleaved
static bool audioPending = false;              // a frame's sound is made (or being made), not pushed yet

// The sound board on core1: core1 only feeds the display from DMA interrupts
// and runs a background task in between (pico_shared's
// video_output_set_background_task), so the sound board runs there, a frame
// at a time: core0 runs the main CPU's frame and posts its latch writes and
// interrupts, core1 makes the frame's sound, and core0 pushes it two frames
// later: the sound board takes up to 7 ms of a frame, and core0 must never
// wait for it at the start of a frame, when the display is to be fed.
extern "C" void video_output_set_background_task(void (*task)(void));

// What the board is showing.
enum class State
{
    NoSets,  // no SD card, no complete ROM set, or no PSRAM: what is missing
    Chooser, // both sets are there: which one
    Game,    // a set is running
    Failed,  // a set could not be started: the reason, until a button
};
static State state = State::NoSets;

static bool sdOk = false;
static int available[CPS_SET_COUNT]; // per set: the variant that can be played, or -1
static int navailable = 0;
static cps_files_t probed[CPS_SET_COUNT];
static int running = -1;
static int shownView = -1; // the view the game's canvas was set up for (gameView)
static bool showSettings = false;
static uint32_t fps = 0;
static uint64_t lastFrameUs = 0;
static cps_pads_t pads;

// ---------------------------------------------------------------------------
// Settings menu wiring.
//
// Positional, indexed by MenuSettingsIndex - append only, never reorder.
// 1 = shown, 0 = hidden, -1 = never shown. 0 and -1 differ only for Exit, Save/
// Restore state and Reset, which the in-game menu shows unless they are -1.
// C++ designated initializers may not skip members, so every entry up to the
// last one used is listed.
//
// Two tables: with both sets on the card "Quit game" returns to the set menu;
// with one there is nothing to quit to.
// ---------------------------------------------------------------------------
#define CPS_VISIBILITY(canQuit, runs)                                                     \
    {                                                                                     \
        [MOPT_EXIT_GAME] = (canQuit) ? 1 : -1, /* back to the set menu */                 \
        [MOPT_RESET_GAME] = (runs) ? 1 : -1,                                              \
        [MOPT_REBOOT_TO_LOADER] = BOOTLOADER_BUILD, /* the bootloader's picker */         \
        [MOPT_SAVE_RESTORE_STATE] = -1,             /* no save states */                  \
        [MOPT_SCREENMODE] = 1,                                                            \
        [MOPT_SCANLINES] = 0, /* covered by the screen modes */                           \
        [MOPT_SCANLINE_TYPE] = 1,                                                         \
        [MOPT_FPS_OVERLAY] = 1,                                                           \
        [MOPT_AUDIO_ENABLE] = 1,                                                          \
        [MOPT_FRAMESKIP] = 0,                                                             \
        [MOPT_DISPLAY_MODE] = ENABLEDVI,                                                  \
        [MOPT_EXTERNAL_AUDIO] = EXT_AUDIO_IS_ENABLED,                                     \
        [MOPT_FONT_COLOR] = 1,                                                            \
        [MOPT_FONT_BACK_COLOR] = 1,                                                       \
        [MOPT_FRUITJAM_VUMETER] = ENABLE_VU_METER,                                        \
        [MOPT_VOLUME_CONTROL] = FRENS_VOLUME_CONTROL,                                     \
        [MOPT_DMG_PALETTE] = 0,            /* Game Boy */                                 \
        [MOPT_BORDER_MODE] = 0,            /* Game Boy */                                 \
        [MOPT_RAPID_FIRE_ON_A] = 0,                                                       \
        [MOPT_RAPID_FIRE_ON_B] = 1,        /* NES B: button 1 (attack) */                 \
        [MOPT_AUTO_INSERT_FDS_DISK_A] = 0, /* Famicom Disk System */                      \
        [MOPT_AUTO_SWAP_FDS_DISK] = 0,     /* Famicom Disk System */                      \
        [MOPT_FDS_DISK_SWAP] = 0,          /* Famicom Disk System */                      \
        [MOPT_OVERCLOCK] = 0,              /* the clock is fixed (see above) */           \
        [MOPT_FM_AUDIO] = 0,               /* Master System YM2413 */                     \
        [MOPT_ENTER_BOOTSEL_MODE] = 1,                                                    \
        [MOPT_CONTROLLER_TEST] = 1,                                                       \
        [MOPT_RECENT_GAMES] = 0,  /* ROM browser only */                                  \
        [MOPT_USB_DRIVE_MODE] = 0, /* shown regardless: FRENS_FORCE_USB_MSC_IN_SETTINGS */ \
        [MOPT_CASSETTE] = 0,      /* TI-99/4A */                                          \
        [MOPT_DISK] = 0,          /* TI-99/4A */                                          \
        [MOPT_SERIAL_KEYBOARD] = 0, /* TI-99/4A */                                        \
        [MOPT_SPRITE_LIMIT] = 0,  /* NES */                                               \
        [MOPT_MENU_OVERSCAN] = 0, /* shown regardless: listed below the menu colors */    \
        [MOPT_GENESIS_PAD] = 0,   /* Genesis */                                           \
        [MOPT_NES_PALETTE] = 0,   /* NES */                                               \
        [MOPT_BUTTON_LAYOUT] = 1, /* NES or SNES: pads with four face buttons */          \
        [MOPT_TATE_MODE] = 0,     /* only for a vertical game (startSet) */               \
        [MOPT_DISABLE_PSRAM] = 0, /* the games need PSRAM */                              \
        [MOPT_DATE_TIME] = 0,     /* ROM browser only */                                  \
        [MOPT_TEAR_FREE] = 0,                                                             \
        [MOPT_REBOOT] = 0,        /* shown regardless */                                  \
        [MOPT_BOX_ART] = !(runs), /* pictures in the list of games */                     \
        [MOPT_MENU_TUNE] = 1,     /* no ROM browser that offers it */                     \
    }

static int8_t visibilityQuit[MOPT_COUNT] = CPS_VISIBILITY(1, 1);
static int8_t visibilityOnly[MOPT_COUNT] = CPS_VISIBILITY(0, 1);
static const int8_t visibilityList[MOPT_COUNT] = CPS_VISIBILITY(0, 0);

// The 8:7 modes stretch NES pixels; the board's are square-ish, so only the
// 1:1 modes are offered.
const uint8_t g_available_screen_modes_ct[] = {
    0, // SCANLINE_8_7
    0, // NOSCANLINE_8_7
    1, // SCANLINE_1_1
    1, // NOSCANLINE_1_1
};

// ---------------------------------------------------------------------------
// Framebuffer access: a contiguous 16-bit RGB555 buffer, 320x240 pixels for
// the menus and the other screens; while a game runs the raster, 384x224, or
// a vertical game's upright picture, 224x384 (setCanvas). Both are stretched
// 3:5 across by the HSTX driver: 384 pixels to the display's 640, 224 to 374
// between black columns.
// ---------------------------------------------------------------------------
enum
{
    CANVAS_MENU,
    CANVAS_WIDE,
    CANVAS_UPRIGHT
};
static int canvas = CANVAS_MENU;

// Switches the canvas. The framebuffer is cleared: read with the other
// stride, the old picture would show as noise.
static void setCanvas(int c)
{
    if (c == canvas)
        return;
    memset(hstx_getframebuffer(), 0, HSTX_FRAMEBUFFER_BYTES);
    bool ok;
    if (c == CANVAS_UPRIGHT)
        ok = hstx_setFrameSizeStretched(CPS_H, CPS_W);
    else if (c == CANVAS_WIDE)
        ok = hstx_setFrameSize(CPS_W, CPS_H);
    else
        ok = hstx_setFrameSize(SCREENWIDTH, SCREENHEIGHT);
    if (!ok)
        panic("setCanvas(%d) failed\n", c);
    canvas = c;
}

// The 320x240 canvas for the settings menu, with the picture of the game on it:
// it stays visible behind the menu. Right after the display has shown a whole
// picture: this takes about as long as it is blanked then, a millisecond or two.
static void menuCanvas()
{
    if (canvas == CANVAS_MENU)
        return;
    const bool upright = canvas == CANVAS_UPRIGHT;
    Frens::waitForVSync();
    if (!hstx_setFrameSize(SCREENWIDTH, SCREENHEIGHT))
        panic("menuCanvas() failed\n");
    ArcadeUi::toMenuCanvas((uint16_t *)hstx_getframebuffer(), upright ? CPS_H : CPS_W, upright ? CPS_W : CPS_H, upright);
    canvas = CANVAS_MENU;
}

static inline uint16_t *fbLine(int line)
{
    return hstx_getlineFromFramebuffer(line);
}

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
}

// ---------------------------------------------------------------------------
// Text on the framebuffer, for the FPS overlay; the pages and the game list
// are pico_shared's (arcade_ui.h, carousel.h), in the graphical menu's look.
// ---------------------------------------------------------------------------
// col/row in 8x8 cells of the canvas (40x30); col < 0 centres the text.
static void overlayText(int col, int row, const char *s, uint16_t fg, uint16_t bg)
{
    const int cols = SCREENWIDTH / FONT_CHAR_WIDTH;
    const int len = (int)strlen(s);
    if (col < 0)
        col = (len < cols) ? (cols - len) / 2 : 0;
    for (int i = 0; i < len && col + i < cols; i++)
    {
        char c = s[i];
        if (c < FONT_FIRST_ASCII || c >= FONT_FIRST_ASCII + FONT_N_CHARS)
            c = ' ';
        for (int line = 0; line < FONT_CHAR_HEIGHT; line++)
        {
            uint16_t *dst = fbLine(row * FONT_CHAR_HEIGHT + line) + (col + i) * FONT_CHAR_WIDTH;
            // leftmost pixel in the low bit
            char slice = getcharslicefrom8x8font(c, line);
            for (int bit = 0; bit < FONT_CHAR_WIDTH; bit++, slice >>= 1)
                *dst++ = (slice & 1) ? fg : bg;
        }
    }
}

#define PROGRAM "picoCPS1"

static void setDir(int set, char *buf, size_t n)
{
    snprintf(buf, n, ROMROOT "/%s", cps_sets[set].folder);
}

// No SD card, or no complete ROM set: the folders, and what is missing.
static const char NO_SETS_MORE[] = ", with USB drive mode";
static void drawNoSetsScreen()
{
    char buf[48];
    int row = 3;

    setCanvas(CANVAS_MENU); // the pages and the game list are drawn on it
    ArcadeUi::page(PROGRAM);
    ArcadeUi::settingsLine(NO_SETS_MORE);
    if (!Frens::isPsramEnabled())
    {
        ArcadeUi::text(1, row++, "This board has no PSRAM.", MenuGfx::WARN);
        row++;
        ArcadeUi::text(1, row++, "The games need a board with", MenuGfx::TEXT);
        ArcadeUi::text(1, row++, "PSRAM, such as the Adafruit Fruit", MenuGfx::TEXT);
        ArcadeUi::text(1, row++, "Jam or the Pimoroni Pico Plus 2.", MenuGfx::TEXT);
    }
    else if (!sdOk)
    {
        ArcadeUi::text(1, row++, "No SD card found.", MenuGfx::WARN);
    }
    else
    {
        ArcadeUi::text(1, row++, "No complete ROM set found.", MenuGfx::WARN);
        row++;
        ArcadeUi::text(1, row++, "Copy MAME's zips, as they are or", MenuGfx::TEXT);
        ArcadeUi::text(1, row++, "unzipped, each to a folder in", MenuGfx::TEXT);
        ArcadeUi::text(1, row++, ROMROOT " named after the game's", MenuGfx::TEXT);
        ArcadeUi::text(1, row++, "parent zip in capitals, such as", MenuGfx::TEXT);
        ArcadeUi::text(3, row++, "ffight.zip -> " ROMROOT "/FFIGHT", MenuGfx::FOLDER);
        ArcadeUi::text(1, row++, "The README lists the games.", MenuGfx::TEXT);
        for (int s = 0; s < CPS_SET_COUNT && row < 24; s++)
        {
            if (!probed[s])
                continue;
            // a set partly there: what it lacks
            const cps_set_info_t *si = &cps_sets[s];
            const int v = cps_variant_nearest((cps_set_id_t)s, probed[s]);
            const cps_files_t missing = cps_variant_files((cps_set_id_t)s, v) & ~probed[s];
            row++;
            snprintf(buf, sizeof(buf), "%s lacks:", si->folder);
            ArcadeUi::text(1, row++, buf, MenuGfx::TEXT);
            int shown = 0, n = 0;
            for (int i = 0; i < si->nfiles; i++)
            {
                if (!(missing & ((cps_files_t)1 << i)))
                    continue;
                n++;
                if (shown < 6 && row < 25)
                {
                    snprintf(buf, sizeof(buf), "  %s", si->files[i].name);
                    ArcadeUi::text(1, row++, buf, MenuGfx::FOLDER);
                    shown++;
                }
            }
            if (n > shown && row < 25)
            {
                snprintf(buf, sizeof(buf), "  ...and %d more", n - shown);
                ArcadeUi::text(1, row++, buf, MenuGfx::TEXT);
            }
        }
    }
}

// A set whose files looked complete could not be started.
static void drawFailedScreen(int set, const char *why)
{
    setCanvas(CANVAS_MENU); // the pages and the game list are drawn on it
    ArcadeUi::failed(PROGRAM, cps_sets[set].title, why);
}

// The screen while a set loads from the SD card (a few seconds): its title,
// its version and a bar that the loader fills (cps_load_progress).
static void drawLoadingScreen(int set)
{
    setCanvas(CANVAS_MENU); // the pages and the game list are drawn on it
    ArcadeUi::loading(cps_sets[set].title, cps_sets[set].variant_name[available[set]]);
}

// ---------------------------------------------------------------------------
// The set menu, when both sets are on the card (from pico-salamander).
// ---------------------------------------------------------------------------

// LASTSET.TXT holds the folder's name of the game last played (by name, so
// that games added later in the table do not change which one it is).
static int readLastSet()
{
#ifdef CPS_FORCE_SET
    // a build for timing on the board (CMake CPS_FORCE_SET): this set, after
    // the list's wait, whatever was played last
    for (int s = 0; s < CPS_SET_COUNT; s++)
        if (strcmp(CPS_FORCE_SET, cps_sets[s].folder) == 0)
            return s;
#endif
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    int set = 0;
    char name[16] = {};
    UINT br = 0;
    if (fil && f_open(fil, LASTSET_FILE, FA_READ) == FR_OK)
    {
        if (f_read(fil, name, sizeof(name) - 1, &br) == FR_OK)
        {
            name[br] = 0;
            for (int s = 0; s < CPS_SET_COUNT; s++)
                if (strcmp(name, cps_sets[s].folder) == 0)
                    set = s;
        }
        f_close(fil);
    }
    Frens::f_free(fil);
    return set;
}

static void writeLastSet(int set)
{
    if (!sdOk || readLastSet() == set)
        return;
#if FRENS_ATTRACT_APP
    if (Frens::attractActive())
        return; // attract mode's pick, not the player's
#endif
    f_mkdir(GAMESAVEDIR);
    f_mkdir(SAVEDIR);
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    const char *name = cps_sets[set].folder;
    UINT bw = 0;
    if (fil && f_open(fil, LASTSET_FILE, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
    {
        f_write(fil, name, (UINT)strlen(name), &bw);
        f_close(fil);
    }
    Frens::f_free(fil);
}

// The set menu is pico_shared's game carousel: the title screen of each set
// (carousel_art.c, from tools/carousel_frames.sh and pico_shared/tools/
// mkcarousel.py) with its title and version.
static const uint16_t *const carouselPics[] = {CAROUSEL_ART_TABLE(CAROUSEL_PIC)};
static_assert(sizeof(carouselPics) / sizeof(carouselPics[0]) == CPS_SET_COUNT, "a picture per set");

// The carousel's order: the sets by title, A to Z (cps_sets is in the order
// the games were added). carouselOrder[k]: the set at place k;
// carouselPlace[set]: its place.
static uint8_t carouselOrder[CPS_SET_COUNT], carouselPlace[CPS_SET_COUNT];

static void sortCarousel()
{
    for (int s = 0; s < CPS_SET_COUNT; s++)
        carouselOrder[s] = (uint8_t)s;
    for (int i = 1; i < CPS_SET_COUNT; i++) // insertion sort: 29 titles
        for (int j = i; j > 0 && strcasecmp(cps_sets[carouselOrder[j - 1]].title, cps_sets[carouselOrder[j]].title) > 0;
             j--)
        {
            const uint8_t t = carouselOrder[j];
            carouselOrder[j] = carouselOrder[j - 1];
            carouselOrder[j - 1] = t;
        }
    for (int k = 0; k < CPS_SET_COUNT; k++)
        carouselPlace[carouselOrder[k]] = (uint8_t)k;
}

static bool carouselListed(int k) { return available[carouselOrder[k]] >= 0; }
static const uint16_t *carouselPicture(int k) { return carouselPics[carouselOrder[k]]; }
static const char *carouselTitle(int k) { return cps_sets[carouselOrder[k]].title; }
static const char *carouselSubtitle(int k) { return cps_sets[carouselOrder[k]].variant_name[available[carouselOrder[k]]]; }

static const CarouselPort carousel = {"picoCPS1", CPS_SET_COUNT, CHOOSER_TIMEOUT_FRAMES, carouselListed,
                                      carouselPicture, carouselTitle, carouselSubtitle, fbLine};

// The pad as the carousel's buttons
static uint32_t carouselButtons(uint32_t p)
{
    uint32_t b = 0;
    if (p & CPS_PAD_UP)
        b |= CAROUSEL_UP;
    if (p & CPS_PAD_DOWN)
        b |= CAROUSEL_DOWN;
    if (p & CPS_PAD_LEFT)
        b |= CAROUSEL_LEFT;
    if (p & CPS_PAD_RIGHT)
        b |= CAROUSEL_RIGHT;
    if (p & (CPS_PAD_A | CPS_PAD_START))
        b |= CAROUSEL_PLAY;
    if (p & ~(uint32_t)(CPS_PAD_UP | CPS_PAD_DOWN | CPS_PAD_LEFT | CPS_PAD_RIGHT | CPS_PAD_A | CPS_PAD_START |
                        CPS_PAD_DIAMOND)) // the pad's layout, not a button
        b |= CAROUSEL_OTHER;
    return b;
}

// ---------------------------------------------------------------------------
// ROM loading through FatFs
// ---------------------------------------------------------------------------
static int ffListDir(void *ctx, const char *dir, cps_dir_cb cb, void *arg)
{
    (void)ctx;
    DIR *d = (DIR *)Frens::f_malloc(sizeof(DIR));
    FILINFO *fno = (FILINFO *)Frens::f_malloc(sizeof(FILINFO));
    int ok = 0;
    if (d && fno && f_opendir(d, dir) == FR_OK)
    {
        ok = 1;
        while (f_readdir(d, fno) == FR_OK && fno->fname[0])
            cb(arg, fno->fname, (uint32_t)fno->fsize, (fno->fattrib & AM_DIR) ? 1 : 0);
        f_closedir(d);
    }
    Frens::f_free(fno);
    Frens::f_free(d);
    return ok;
}

static void *ffOpen(void *ctx, const char *path)
{
    (void)ctx;
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    if (fil && f_open(fil, path, FA_READ) == FR_OK)
        return fil;
    Frens::f_free(fil);
    return nullptr;
}

static uint32_t ffSize(void *ctx, void *file)
{
    (void)ctx;
    return (uint32_t)f_size((FIL *)file);
}

static int ffReadAt(void *ctx, void *file, uint32_t ofs, void *buf, uint32_t len)
{
    (void)ctx;
    UINT br = 0;
    if (f_lseek((FIL *)file, ofs) != FR_OK || f_read((FIL *)file, buf, len, &br) != FR_OK)
        return -1;
    return (int)br;
}

static void ffClose(void *ctx, void *file)
{
    (void)ctx;
    f_close((FIL *)file);
    Frens::f_free(file);
}

// The loader's scratch buffers go where f_malloc puts them: PSRAM, or the SRAM
// heap on a board without.
static void *ffAlloc(void *ctx, uint32_t size)
{
    (void)ctx;
    return Frens::f_malloc(size);
}

static void ffFree(void *ctx, void *p)
{
    (void)ctx;
    Frens::f_free(p);
}

static const cps_io_t romIo = {nullptr, ffListDir, ffOpen, ffSize, ffReadAt, ffClose, ffAlloc, ffFree};

// ---------------------------------------------------------------------------
// Memory: the arena (SRAM) and PSRAM
// ---------------------------------------------------------------------------
static uint8_t __attribute__((aligned(4))) arena[CPS_ARENA_SIZE];
static uint32_t arenaUsed = 0;

// What the core keeps in SRAM: from the arena, while it lasts.
static void *fastAlloc(uint32_t size)
{
    size = (size + 3) & ~3u;
    if (arenaUsed + size > sizeof(arena))
        return nullptr;
    void *p = arena + arenaUsed;
    arenaUsed += size;
    return p;
}

// NULL when it does not fit (Frens::f_malloc() panics then): a set too large
// for PSRAM has a part put into flash instead (startSet()).
static void *psramAlloc(uint32_t size)
{
    if (!Frens::isPsramEnabled() || !size)
        return nullptr;
    return PicoPlusPsram::getInstance().Malloc(size);
}

static void psramFree(void *p)
{
    Frens::f_free(p);
}

// ---------------------------------------------------------------------------
// Before initAll(): no restart of picoCPS1 is a ROM picked in the browser
// (the SDK's watchdog_enable() mark, which initAll() takes for one).
// ---------------------------------------------------------------------------
static void clearRestartMark()
{
    watchdog_hw->scratch[4] = 0;
}

// ---------------------------------------------------------------------------
// The sets that can be played: complete on the card
// ---------------------------------------------------------------------------
static void probeSets()
{
    char dir[48];
    navailable = 0;
    for (int s = 0; s < CPS_SET_COUNT; s++)
    {
        available[s] = -1;
        probed[s] = 0;
        // Without PSRAM nothing can run: the screen says so (drawNoSetsScreen)
        if (sdOk && Frens::isPsramEnabled())
        {
            setDir(s, dir, sizeof(dir));
            probed[s] = cps_probe((cps_set_id_t)s, &romIo, dir);
            available[s] = cps_variant_found((cps_set_id_t)s, probed[s]);
        }
        if (available[s] >= 0)
        {
            navailable++;
            printf("%-17s %s (%s)\n", cps_sets[s].title, cps_sets[s].variant_set[available[s]],
                   cps_sets[s].variant_name[available[s]]);
        }
        else
        {
            printf("%-17s not found (%d files of it)\n", cps_sets[s].title, __builtin_popcountll(probed[s]));
        }
    }
}

// ---------------------------------------------------------------------------
// The DIP switches: rows of the settings menu while a set runs
// (menuSetEmulatorOptions in menu.h), kept in a file per set,
// GAMESAVEDIR/CPS1/<folder>.DIP, with a line per variant,
// "ghouls=ff fd ff": DSWA, DSWB and DSWC, in hex, and the 68000's speed
// for the set, "speed=arcade" or "speed=fast" (cps_set_fast_cpu; the last
// row). A change restarts the game, which then sees the switches
// from its start.
// ---------------------------------------------------------------------------
static void dipPath(char *buf, size_t n, int set)
{
    snprintf(buf, n, SAVEDIR "/%s.DIP", cps_sets[set].folder);
}

static const cps_dip_t *dips = nullptr;
static int ndips = 0;
// the rows the settings menu shows: pico_shared's menu holds at most
// MENU_MAX_EMULATOR_OPTIONS (dipOptions[] is that long); a switch beyond
// them would keep the value in the file, or its default (Ghouls'n Ghosts'
// 8 all fit)
static int menuDips = 0;
static uint8_t dipPorts[CPS_DIP_PORTS];
static bool dipsChanged = false;
static bool cpuFast = true; // the 68000's speed of the running set (the default: fast)
static MenuEmulatorOption dipOptions[MENU_MAX_EMULATOR_OPTIONS];

// What the file holds per variant of the set; have[v]: it holds variant v;
// *fast: its speed line (1 fast, 0 arcade), untouched without one.
static void readDipFile(int set, uint8_t ports[][CPS_DIP_PORTS], bool *have, bool *fast = nullptr)
{
    if (!sdOk)
        return;
    char path[48];
    dipPath(path, sizeof(path), set);
    char text[CPS_MAX_VARIANTS * 24];
    UINT n = 0;
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    if (fil && f_open(fil, path, FA_READ) == FR_OK)
    {
        if (f_read(fil, text, sizeof(text) - 1, &n) != FR_OK)
            n = 0;
        f_close(fil);
    }
    Frens::f_free(fil);
    text[n] = 0;
    for (char *line = strtok(text, "\r\n"); line; line = strtok(nullptr, "\r\n"))
    {
        char *p = strchr(line, '=');
        if (!p)
            continue;
        *p++ = 0;
        if (!strcmp(line, "speed"))
        {
            if (fast)
                *fast = strcmp(p, "arcade") != 0;
            continue;
        }
        for (int v = 0; v < cps_sets[set].nvariants; v++)
        {
            if (strcmp(line, cps_sets[set].variant_set[v]))
                continue;
            uint8_t got[CPS_DIP_PORTS];
            int i = 0;
            for (; i < CPS_DIP_PORTS; i++)
            {
                char *end;
                const unsigned long x = strtoul(p, &end, 16);
                if (end == p || x > 0xff)
                    break;
                got[i] = (uint8_t)x;
                p = end;
            }
            if (i == CPS_DIP_PORTS)
            {
                memcpy(ports[v], got, sizeof(got));
                have[v] = true;
            }
        }
    }
}

// The running variant's switches; the lines of the set's other variants stay.
static void saveDips()
{
    if (!sdOk)
        return;
    const cps_set_info_t *si = &cps_sets[running];
    uint8_t ports[CPS_MAX_VARIANTS][CPS_DIP_PORTS];
    bool have[CPS_MAX_VARIANTS] = {};
    readDipFile(running, ports, have);
    memcpy(ports[available[running]], dipPorts, sizeof(dipPorts));
    have[available[running]] = true;

    char path[48];
    dipPath(path, sizeof(path), running);
    f_mkdir(GAMESAVEDIR);
    f_mkdir(SAVEDIR);
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    if (fil && f_open(fil, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
    {
        for (int v = 0; v < si->nvariants; v++)
        {
            if (!have[v])
                continue;
            char line[32];
            const int n = snprintf(line, sizeof(line), "%s=%02x %02x %02x\n", si->variant_set[v],
                                   ports[v][CPS_DIP_DSWA], ports[v][CPS_DIP_DSWB], ports[v][CPS_DIP_DSWC]);
            UINT bw;
            f_write(fil, line, n, &bw);
        }
        const char *speed = cpuFast ? "speed=fast\n" : "speed=arcade\n";
        UINT bw;
        f_write(fil, speed, strlen(speed), &bw);
        f_close(fil);
    }
    Frens::f_free(fil);
}

template <int K>
static int dipGet()
{
    return cps_dip_choice(&dips[K], dipPorts);
}

// Called for every row on SAVE, in order. The file is written at the last row,
// not when the menu returns: saving a change of Disable PSRAM restarts the
// board from within the menu.
template <int K>
static void dipSet(int choice)
{
    const uint8_t was = dipPorts[dips[K].port];
    cps_dip_select(&dips[K], dipPorts, choice);
    if (dipPorts[dips[K].port] != was)
        dipsChanged = true;
    // the file is written by the last row, the 68000's speed (speedSet)
}

// ---------------------------------------------------------------------------
// What a game keeps across power-offs (cps_backup_bytes): the EEPROM of the
// QSound games and Pang! 3, their settings, which they change in their own
// test menu (the settings menu's Test menu row holds the test switch for a
// second); Ganbare's battery RAM, its settings and bookkeeping.
// GAMESAVEDIR/CPS1/<version>.EEP (128 bytes) or .NV (32 KB): read when the
// game starts; written before the settings menu opens (which can return to
// pico-bootLoader), and the EEPROM two seconds after the game last changed
// it (the battery RAM the game writes all the time).
// ---------------------------------------------------------------------------
static int eepromSaveIn = 0; // frames to the write, or 0
static int testHold = 0;     // frames the test switch is still held
static bool testRequested = false;

static void eepromPath(char *buf, size_t n, int set)
{
    snprintf(buf, n, SAVEDIR "/%s.%s", cps_sets[set].variant_set[available[set]],
             cps_backup_bytes() > CPS_EEPROM_BYTES ? "NV" : "EEP");
}

// a file of the backup memory's size, read or written in pieces
static const UINT eepromPiece = 512;

static void loadEeprom(int set)
{
    const uint32_t size = cps_backup_bytes();
    eepromSaveIn = 0;
    testHold = 0;
    if (!size || !sdOk)
        return;
    char path[48];
    eepromPath(path, sizeof(path), set);
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    // the file only when it is whole; else the chip as erased (the game
    // writes its defaults) or the battery RAM as dumped
    if (fil && f_open(fil, path, FA_READ) == FR_OK)
    {
        if (f_size(fil) == size)
        {
            uint8_t buf[eepromPiece];
            for (uint32_t ofs = 0; ofs < size; ofs += eepromPiece)
            {
                const UINT want = size - ofs < eepromPiece ? (UINT)(size - ofs) : eepromPiece;
                UINT n = 0;
                if (f_read(fil, buf, want, &n) != FR_OK || n != want)
                    break;
                cps_backup_put(buf, ofs, want);
            }
        }
        f_close(fil);
    }
    Frens::f_free(fil);
    cps_backup_loaded();
}

static void saveEeprom()
{
    eepromSaveIn = 0;
    const uint32_t size = cps_backup_bytes();
    if (!size || !sdOk || running < 0)
        return;
    char path[48];
    eepromPath(path, sizeof(path), running);
    f_mkdir(GAMESAVEDIR);
    f_mkdir(SAVEDIR);
    FIL *fil = (FIL *)Frens::f_malloc(sizeof(FIL));
    if (fil && f_open(fil, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
    {
        uint8_t buf[eepromPiece];
        for (uint32_t ofs = 0; ofs < size; ofs += eepromPiece)
        {
            const UINT want = size - ofs < eepromPiece ? (UINT)(size - ofs) : eepromPiece;
            UINT bw;
            cps_backup_get(buf, ofs, want);
            if (f_write(fil, buf, want, &bw) != FR_OK || bw != want)
                break;
        }
        f_close(fil);
        printf("Saved: %s\n", path);
    }
    Frens::f_free(fil);
}

// Once a frame of a running game.
static void eepromFrame()
{
    if (cps_backup_changed())
        eepromSaveIn = 120;
    else if (eepromSaveIn && --eepromSaveIn == 0)
        saveEeprom();
}

static const char *const testNames[] = {"No", "Open"};
static int testGet()
{
    return 0;
}
static void testSet(int choice)
{
    if (choice == 1)
        testRequested = true;
}

// The row after the DIP switches: the 68000's speed (cps_set_fast_cpu).
static const char *const speedNames[] = {"Arcade", "Fast"};
static int speedGet()
{
    return cpuFast ? 1 : 0;
}
static void speedSet(int choice)
{
    if ((choice == 1) != cpuFast)
    {
        cpuFast = choice == 1;
        dipsChanged = true;
    }
    if (dipsChanged)
        saveDips();
}

// one per row the menu can hold (pico_shared's MENU_MAX_EMULATOR_OPTIONS,
// 12)
static int (*const dipGets[])(void) = {
    dipGet<0>, dipGet<1>, dipGet<2>, dipGet<3>, dipGet<4>,  dipGet<5>,
    dipGet<6>, dipGet<7>, dipGet<8>, dipGet<9>, dipGet<10>, dipGet<11>,
};
static void (*const dipSets[])(int) = {
    dipSet<0>, dipSet<1>, dipSet<2>, dipSet<3>, dipSet<4>,  dipSet<5>,
    dipSet<6>, dipSet<7>, dipSet<8>, dipSet<9>, dipSet<10>, dipSet<11>,
};
static_assert(sizeof(dipGets) / sizeof(dipGets[0]) >= MENU_MAX_EMULATOR_OPTIONS, "a getter per menu row");
static_assert(sizeof(dipSets) / sizeof(dipSets[0]) >= MENU_MAX_EMULATOR_OPTIONS, "a setter per menu row");

// The rows of the variant just started, and the values kept for it. What the
// file holds that is not a choice of a row is left at its default.
static void startDips(int set, int variant)
{
    dips = cps_variant_dips((cps_set_id_t)set, variant, &ndips);
    dipsChanged = false;

    uint8_t defaults[CPS_DIP_PORTS];
    cps_dip_defaults((cps_set_id_t)set, variant, defaults);
    memcpy(dipPorts, defaults, sizeof(dipPorts));

    uint8_t saved[CPS_MAX_VARIANTS][CPS_DIP_PORTS];
    bool have[CPS_MAX_VARIANTS] = {};
    readDipFile(set, saved, have);
    // the switches' rows, then the speed's (tools/mkcps1.py keeps a set to 11
    // switches)
    menuDips = ndips < MENU_MAX_EMULATOR_OPTIONS - 1 ? ndips : MENU_MAX_EMULATOR_OPTIONS - 1;
    for (int k = 0; k < ndips; k++)
    {
        const int choice = have[variant] ? cps_dip_choice(&dips[k], saved[variant]) : -1;
        if (choice >= 0)
            cps_dip_select(&dips[k], dipPorts, choice);
        if (k < menuDips)
            dipOptions[k] = {dips[k].label, dips[k].help, dips[k].count, dips[k].names,
                             cps_dip_choice(&dips[k], defaults), dipGets[k], dipSets[k]};
    }
    dipOptions[menuDips] = {"68000 speed", "68000 speed. A change restarts the game", 2, speedNames,
                            (cps_sets[set].controls & CPS_CTRL_ARCADE_CPU) ? 0 : 1, speedGet, speedSet};
    int rows = menuDips + 1;
    if (cps_backup_bytes() && rows < MENU_MAX_EMULATOR_OPTIONS)
        dipOptions[rows++] = {"Test menu", cps_backup_bytes() > CPS_EEPROM_BYTES
                                               ? "The game's own settings (battery RAM)"
                                               : "The game's own settings (EEPROM)",
                              2, testNames, 0, testGet, testSet};
    menuSetEmulatorOptions(dipOptions, rows, (2u << menuDips) - 1); // the switches and the speed restart the game
    cps_set_dips(dipPorts);
}

// The set's 68000 speed as its file keeps it (without a line: fast, or MAME's
// for a set with CPS_CTRL_ARCADE_CPU).
static bool readSpeed(int set)
{
    uint8_t ports[CPS_MAX_VARIANTS][CPS_DIP_PORTS];
    bool have[CPS_MAX_VARIANTS] = {};
    bool fast = !(cps_sets[set].controls & CPS_CTRL_ARCADE_CPU);
    readDipFile(set, ports, have, &fast);
    return fast;
}

// ---------------------------------------------------------------------------
// Starting a set
// ---------------------------------------------------------------------------
static void waitSound();

#if CPS_FRAME_STATS
extern "C" void cps_fetch_bench(uint32_t *cycles); // cps_video.c: the graphics' fetch timed
#endif

// The data of the set started last, when built in PSRAM: freed before another
// set is loaded (the machine is not running then).
static const uint8_t *psramParts[CPS_P_COUNT];

static void freePsramParts()
{
    for (int p = 0; p < CPS_P_COUNT; p++)
    {
        if (psramParts[p])
            psramFree((void *)psramParts[p]);
        psramParts[p] = nullptr;
    }
}

// ---------------------------------------------------------------------------
// The flash parts: a set whose data does not fit PSRAM (Street Fighter II':
// 8.2 MB, Mega Man: 10 MB) has one part, its program or else its graphics,
// built in PSRAM a 2 MB window at a time and copied into flash, where the
// machine reads it through the XIP cache (and the band fetch's stream). A
// program and a set of graphics have a slot each, so that the sets taking
// their program from flash and those taking their graphics from flash do
// not copy each other's away. A header in a slot's first sector names the
// set, its version, the part, its source files and the data's CRC: the copy
// is made again only when another set or version is started, or when
// something else was written there (pico-bootLoader flashing a larger
// application, an emulator's ROM in flash).
//
// The flash after the program and its settings sector, as pico_shared places
// a ROM in flash on a board without PSRAM, to the end of the chip (up to the
// 16 MB XIP reaches): the program's slot first (2 MB), then the graphics'.
// It is written while the machine is stopped: core1 then runs only the
// display's interrupt and the sound board's idle check, from SRAM
// (pico_shared's flash progress screen relies on the same).
// ---------------------------------------------------------------------------
#define FLASH_PART_MAGIC 0x31535043u // "CPS1"
#define FLASH_PART_LAYOUT 1u         // the parts' format (cps_load.c); a change invalidates every copy
#define FLASH_PART_HEADER 4096u      // a sector for the header, the data after it

struct FlashPartHeader
{
    uint32_t magic, layout;
    char folder[16];
    uint8_t variant, part, pad[2];
    uint32_t size;
    uint32_t crcFiles; // the source files' CRCs
    uint32_t crcData;  // the data as written
};

#define FLASH_PART_WINDOW 0x200000u    // the bytes built in PSRAM at a time (cps_load_window())
#define FLASH_SLOT_MAIN_ROOM 0x200000u // the program's slot: the largest program

struct FlashSlot
{
    uintptr_t base; // the header's XIP address, or 0: no room
    uint32_t room;  // the bytes for data after the header
};
static FlashSlot flashSlot[CPS_P_COUNT]; // the program's and the graphics' (CPS_P_MAIN, CPS_P_GFX)

static void openFlashPart()
{
    const uint32_t exp = Frens::storage_get_flash_jedec_id() & 0xff;
    const uint32_t chip = exp >= 20 && exp < 32 ? (1u << exp) : 0;
    uintptr_t start = (FLASHPARAM_ADDRESS + FLASH_SECTOR_SIZE + 0xffff) & ~(uintptr_t)0xffff;
    uintptr_t end = XIP_BASE + (chip > 16u * 1024 * 1024 ? 16u * 1024 * 1024 : chip);
    if (end > XIP_BASE + FLASH_RESERVED_TOP)
        end -= FLASH_RESERVED_TOP;
    const int order[2] = {CPS_P_MAIN, CPS_P_GFX};
    for (int k = 0; k < 2; k++)
    {
        if (end <= start + FLASH_PART_HEADER)
            return;
        FlashSlot &sl = flashSlot[order[k]];
        sl.base = start;
        sl.room = (uint32_t)(end - start - FLASH_PART_HEADER) & ~0xfffu;
        if (order[k] == CPS_P_MAIN && sl.room > FLASH_SLOT_MAIN_ROOM)
            sl.room = FLASH_SLOT_MAIN_ROOM;
        printf("Flash slot for the %s: %lu KB at 0x%08lx\n", order[k] == CPS_P_MAIN ? "program" : "graphics",
               (unsigned long)(sl.room / 1024), (unsigned long)start);
        start = (start + FLASH_PART_HEADER + sl.room + 0xffff) & ~(uintptr_t)0xffff;
    }
}

static uint32_t partFilesCrc(int set, int v, int part)
{
    const cps_files_t f = cps_parts_files((cps_set_id_t)set, v, 1u << part);
    mz_ulong c = MZ_CRC32_INIT;
    for (int i = 0; i < cps_sets[set].nfiles; i++)
        if (f >> i & 1)
            c = mz_crc32(c, (const uint8_t *)&cps_sets[set].files[i].crc, 4);
    return (uint32_t)c;
}

// The header a part in flash would have, without the data's CRC.
static void flashPartHeaderFor(FlashPartHeader *h, int set, int v, int part)
{
    memset(h, 0, sizeof(*h));
    h->magic = FLASH_PART_MAGIC;
    h->layout = FLASH_PART_LAYOUT;
    strncpy(h->folder, cps_sets[set].folder, sizeof(h->folder) - 1);
    h->variant = (uint8_t)v;
    h->part = (uint8_t)part;
    h->size = cps_part_size((cps_set_id_t)set, v, (cps_part_t)part);
    h->crcFiles = partFilesCrc(set, v, part);
}

// Whether flash holds the part, whole.
static bool flashPartValid(int set, int v, int part)
{
    const FlashSlot &sl = flashSlot[part];
    if (!sl.base)
        return false;
    FlashPartHeader want;
    flashPartHeaderFor(&want, set, v, part);
    const FlashPartHeader *have = (const FlashPartHeader *)sl.base;
    if (memcmp(have, &want, offsetof(FlashPartHeader, crcData)) != 0)
        return false;
    const uint8_t *data = (const uint8_t *)(sl.base + FLASH_PART_HEADER);
    return (uint32_t)mz_crc32(MZ_CRC32_INIT, data, want.size) == have->crcData;
}

// After a copy into flash the board restarts and starts the set at once:
// while flash is erased the interrupts are off (up to ~0.2 s a block), the USB
// host sends no frames, and on the Fruit Jam the onboard hub, and the
// controller behind it, then stay suspended (pico_shared's ROM writer does
// the same restart). The set to start goes in watchdog scratch 0 and 1
// (pico-cps1's own; the SDK uses 4-7, pico_shared 6 and 7 for
// pico-bootLoader), which a power cycle clears.
#define START_AFTER_RESTART 0x53504331u // "CPS1"

static void __attribute__((noreturn)) restartToStart(int set)
{
    watchdog_hw->scratch[0] = START_AFTER_RESTART;
    watchdog_hw->scratch[1] = (uint32_t)set;
    printf("Restarting to start %s\n", cps_sets[set].title);
    sleep_ms(20); // the message out
    // watchdog_enable(): pico-bootLoader resumes the application after it
    watchdog_enable(1, true);
    while (true)
        tight_loop_contents();
}

// The set the board restarted for, or -1.
static int takeRestartStart()
{
    if (watchdog_hw->scratch[0] != START_AFTER_RESTART)
        return -1;
    watchdog_hw->scratch[0] = 0;
    const uint32_t set = watchdog_hw->scratch[1];
    return set < (uint32_t)CPS_SET_COUNT ? (int)set : -1;
}

// Builds the part a window at a time in PSRAM and copies each into its slot,
// with pico_shared's progress screen; the header last, so that an
// interrupted copy is not taken for a whole one. 0 when done, else what went
// wrong (the failure screen's line).
static const char *writeFlashPart(int set, int v, int part, const char *dir)
{
    const FlashSlot &sl = flashSlot[part];
    const uint32_t size = cps_part_size((cps_set_id_t)set, v, (cps_part_t)part);
    if (!sl.base || size > sl.room)
        return "It needs more flash than this board has.";
    const uint32_t win = size < FLASH_PART_WINDOW ? size : FLASH_PART_WINDOW;
    uint8_t *const buf = (uint8_t *)psramAlloc(win);
    if (!buf)
        return "It does not fit this board's PSRAM.";
    FlashPartHeader h;
    flashPartHeaderFor(&h, set, v, part);
    mz_ulong crc = MZ_CRC32_INIT;
    const uint32_t ofs = (uint32_t)(sl.base - XIP_BASE);
    const uint32_t span = (FLASH_PART_HEADER + size + 0xfff) & ~0xfffu;
    printf("Copying the %s of %s into flash: %lu KB\n", part == CPS_P_MAIN ? "program" : "graphics",
           cps_sets[set].title, (unsigned long)(size / 1024));
    Frens::flashProgressBegin("Copying game data to flash memory", cps_sets[set].title);
    // Erased 64 KB at a time ahead of the data, the header's sector first;
    // programmed through SRAM in 4 KB pieces (while flash is programmed the
    // QMI is out of XIP mode, and PSRAM, on the same QMI, cannot be read; the
    // arena is free until cps_start()). The USB host stack is run between
    // the steps, as pico_shared does when it writes a ROM into flash (the
    // interrupts are off during each), though the board restarts after the
    // copy all the same (startSet()).
    uint8_t *const bounce = arena;
    const uint32_t STEP = 0x10000, PIECE = 4096;
    static_assert(sizeof(arena) >= 4096, "the copy's bounce buffer");
    uint32_t erased = 0;
    const char *failed = nullptr;
    for (uint32_t w = 0; w < size && !failed; w += win)
    {
        const uint32_t n = size - w < win ? size - w : win;
        if (!cps_load_window((cps_set_id_t)set, v, &romIo, dir, (cps_part_t)part, w, n, buf))
        {
            failed = "Its files could not be read.";
            break;
        }
        crc = mz_crc32(crc, buf, n);
        for (uint32_t k = 0; k < n; k += PIECE)
        {
            const uint32_t at = FLASH_PART_HEADER + w + k; // in the slot
            while (erased < span && erased < at + PIECE)
            {
                const uint32_t e = span - erased < STEP ? span - erased : STEP;
                Frens::flashEraseSafe(ofs + erased, e);
                tuh_task();
                erased += e;
            }
            const uint32_t len = n - k < PIECE ? n - k : PIECE;
            const uint32_t padded = (len + 0xff) & ~0xffu; // whole pages
            memset(bounce + len, 0xff, padded - len);
            memcpy(bounce, buf + k, len);
            Frens::flashProgramSafe(ofs + at, bounce, padded);
            tuh_task();
            if (((at + PIECE) & (STEP - 1)) == 0 || k + PIECE >= n)
                Frens::flashProgressUpdate(at + len, span);
        }
    }
    psramFree(buf);
    if (!failed)
    {
        h.crcData = (uint32_t)crc;
        memset(bounce, 0xff, 256);
        memcpy(bounce, &h, sizeof(h));
        Frens::flashProgramSafe(ofs, bounce, 256);
    }
    xip_cache_invalidate_range(ofs, span);
    if (!failed && !flashPartValid(set, v, part))
        failed = "It could not be copied into flash.";
    Frens::flashProgressEnd(!failed);
    return failed;
}

// Whether the parts in mask fit PSRAM as the loader takes them (each its own
// block, in order), with room for its scratch buffers: tried, then given back.
static bool partsFit(int set, int v, unsigned mask)
{
    void *blk[CPS_P_COUNT + 1] = {};
    bool ok = true;
    for (int p = 0; p < CPS_P_COUNT && ok; p++)
        if (mask >> p & 1)
        {
            const uint32_t n = cps_part_size((cps_set_id_t)set, v, (cps_part_t)p);
            if (n && !(blk[p] = psramAlloc(n)))
                ok = false;
        }
    if (ok && !(blk[CPS_P_COUNT] = psramAlloc(96 * 1024)))
        ok = false;
    for (int p = 0; p <= CPS_P_COUNT; p++)
        if (blk[p])
            psramFree(blk[p]);
    return ok;
}

static void startSet(int set)
{
    const int v = available[set];
    char dir[48];
    setDir(set, dir, sizeof(dir));
    const uint8_t *parts[CPS_P_COUNT];
    uint32_t sizes[CPS_P_COUNT];
    const uint64_t t0 = Frens::time_us();
    waitSound(); // the sound board is not running on core1 while it is set up
    drawLoadingScreen(set); // at once: the load takes some seconds
    freePsramParts();

    // the part that goes into flash, if the set does not fit PSRAM
    const unsigned all = (1u << CPS_P_COUNT) - 1;
    int inFlash = -1;
    if (!partsFit(set, v, all))
    {
        if (partsFit(set, v, all & ~(1u << CPS_P_MAIN)))
            inFlash = CPS_P_MAIN;
        else if (partsFit(set, v, all & ~(1u << CPS_P_GFX)))
            inFlash = CPS_P_GFX;
        const uint32_t need = inFlash >= 0 ? cps_part_size((cps_set_id_t)set, v, (cps_part_t)inFlash) : 0;
        if (inFlash < 0 || !flashSlot[inFlash].base || need > flashSlot[inFlash].room)
        {
            drawFailedScreen(set, inFlash < 0 ? "It does not fit this board's PSRAM."
                                              : "It needs more flash than this board has.");
            state = State::Failed;
            return;
        }
        if (!flashPartValid(set, v, inFlash))
        {
            if (const char *why = writeFlashPart(set, v, inFlash, dir))
            {
                drawFailedScreen(set, why);
                state = State::Failed;
                return;
            }
            restartToStart(set); // see restartToStart()
        }
    }
    const unsigned mask = inFlash >= 0 ? all & ~(1u << inFlash) : all;
    cps_load_progress = ArcadeUi::loadingBar;
    const cps_files_t got = cps_load_parts((cps_set_id_t)set, v, &romIo, dir, psramAlloc, psramFree, mask, parts, sizes);
    cps_load_progress = nullptr;
    if (got != cps_parts_files((cps_set_id_t)set, v, mask))
    {
        drawFailedScreen(set, "Its files could not be read.");
        state = State::Failed;
        return;
    }
    for (int p = 0; p < CPS_P_COUNT; p++)
        psramParts[p] = parts[p];
    if (inFlash >= 0)
    {
        parts[inFlash] = (const uint8_t *)(flashSlot[inFlash].base + FLASH_PART_HEADER);
        sizes[inFlash] = cps_part_size((cps_set_id_t)set, v, (cps_part_t)inFlash);
        printf("%s: its %s from flash\n", cps_sets[set].title, inFlash == CPS_P_MAIN ? "program" : "graphics");
    }
    arenaUsed = 0;
    cpuFast = readSpeed(set);
    cps_set_fast_cpu(cpuFast);
    cps_start((cps_set_id_t)set, v, parts, sizes, fastAlloc, psramAlloc);
    loadEeprom(set);
    startDips(set, v);
    cps_sound_reset();
    cps_render_begin();
    running = set;
    // the Tate setting only for a vertical game
    visibilityOnly[MOPT_TATE_MODE] = visibilityQuit[MOPT_TATE_MODE] =
        cps_sets[set].vertical ? 1 : 0;
    writeLastSet(set);
    printf("Started %s (%s) in %lu ms; %lu bytes kept in SRAM; the 68000 %s\n", cps_sets[set].title,
           cps_sets[set].variant_set[v], (unsigned long)((Frens::time_us() - t0) / 1000),
           (unsigned long)cps_fast_bytes(), cpuFast ? "fast" : "at arcade speed");
#if CPS_FRAME_STATS
    {
        // the graphics' fetch: 2 KB in 128-byte copies, in one copy, in
        // 64-byte copies by the DMA; read by the CPU through the cache in
        // 128-byte tiles
        uint32_t c[5] = {};
        cps_fetch_bench(c);
        const uint32_t mhz = clock_get_hz(clk_sys) / 1000000;
        printf("Fetch test, 2 KB: DMA 128 B pieces %lu us, one piece %lu us, 64 B pieces %lu us; CPU tiles %lu us; "
               "%lu words wrong\n",
               (unsigned long)(c[0] / mhz), (unsigned long)(c[1] / mhz), (unsigned long)(c[2] / mhz),
               (unsigned long)(c[3] / mhz), (unsigned long)c[4]);
    }
#endif
    cps_pads_reset(&pads);
    state = State::Game;
}

static bool fromSplash = false; // the splash screen is still shown

static void enterChooser()
{
    running = -1;
    menuSetEmulatorOptions(nullptr, 0); // the DIP switches are those of a running set
    int sel = readLastSet();
    if (available[sel] < 0)
        for (int s = 0; s < CPS_SET_COUNT; s++)
            if (available[s] >= 0)
                sel = s;
    cps_pads_reset(&pads);
    setCanvas(CANVAS_MENU); // the pages and the game list are drawn on it
    carouselBegin(carousel, carouselPlace[sel]);
    if (fromSplash)
        carouselReveal();
    fromSplash = false;
    state = State::Chooser;
}

// Where the board goes after booting, when a game is quit, or after a
// failure.
static void enterSets()
{
    if (navailable == 0)
    {
        state = State::NoSets;
        drawNoSetsScreen();
    }
    else if (navailable == 1)
    {
        for (int s = 0; s < CPS_SET_COUNT; s++)
            if (available[s] >= 0)
                startSet(s);
    }
    else
    {
#if FRENS_ATTRACT_APP
        // pico-bootLoader attract mode: a random set, which the carousel
        // runs to before it starts
        if (Frens::attractActive())
        {
            int pick = (int)(get_rand_32() % (uint32_t)navailable);
            for (int s = 0; s < CPS_SET_COUNT; s++)
                if (available[s] >= 0 && pick-- == 0)
                {
                    printf("Attract mode: set %d\n", s);
                    enterChooser();
                    carouselAttract(carousel, carouselPlace[s]);
                    return;
                }
        }
#endif
        enterChooser();
    }
}

// ---------------------------------------------------------------------------
// Audio: the frames' stereo samples to whichever sink is active.
//
// I2S, see pico-galagino's main.cpp (from pico-mooncresta): the ring keeps a
// cushion of AUDIO_CUSHION samples in front of each frame's burst, refilled
// with silence when the sink has drained, and a frame pushes one sample less
// or more when the level drifts. A frame's sound is pushed in parts while the
// next picture is drawn. HDMI: the data-island queue is clocked with the
// display and topped up by time (pushHdmiDue()). Runs from SRAM.
// ---------------------------------------------------------------------------
#define AUDIO_CUSHION 512   // ~12 ms
#define AUDIO_TRIM_BAND 192 // drift tolerated before a frame is trimmed

static inline int16_t applyGain(int x, int gainQ8)
{
    int32_t v = (x * gainQ8) >> 8;
    if (v > 32767)
        v = 32767;
    else if (v < -32768)
        v = -32768;
    return (int16_t)v;
}

static inline int ringQueued()
{
#if EXT_AUDIO_IS_ENABLED
    return I2S_AUDIO_RING_SIZE - 1 - EXT_AUDIO_GET_FREE();
#else
    return 0;
#endif
}

static inline void ringPut(int16_t l, int16_t r)
{
#if EXT_AUDIO_IS_ENABLED
    EXT_AUDIO_ENQUEUE_SAMPLE(l, r);
#else
    (void)l;
    (void)r;
#endif
}

#if CPS_FRAME_STATS
static uint64_t audioSq; // the pushed samples' energy, for the loudness in the stats
static uint32_t audioN;
static uint32_t diLevelMin = UINT32_MAX, diLevelMax; // the HDMI audio queue at a push
#endif

// A frame's sound goes out in parts, between the bands of the picture (see
// presentFrame()): `first` and `last` mark a frame's first and last part. The
// I2S ring's drift trim is decided at the first and applied at the last.
static int pushTrim = 0; // -1: one sample less this frame, +1: one more

static void __noinline __not_in_flash_func(pushAudio)(const int16_t *buf, int n, bool first, bool last)
{
    const bool mute = !settings.flags.audioEnabled;
#if CPS_FRAME_STATS
    for (int i = 0; i < 2 * n; i++)
        audioSq += (uint32_t)(buf[i] * buf[i]);
    audioN += (uint32_t)(2 * n);
#endif

    // the cushion and the drift trim, see above
    if (first)
    {
        const int queued = ringQueued();
        pushTrim = 0;
        if (queued < AUDIO_CUSHION / 4)
        {
            for (int i = queued; i < AUDIO_CUSHION; i++)
                ringPut(0, 0);
        }
        else if (queued > AUDIO_CUSHION + AUDIO_TRIM_BAND)
            pushTrim = -1;
        else if (queued < AUDIO_CUSHION - AUDIO_TRIM_BAND)
            pushTrim = 1;
    }
    const int repeat = last && pushTrim > 0;
    if (last && pushTrim < 0)
        n--;

    int16_t l = 0, r = 0;
    for (int i = 0; i < n; i++)
    {
        l = mute ? 0 : buf[2 * i];
        r = mute ? 0 : buf[2 * i + 1];
#if ENABLE_VU_METER
        if (settings.flags.enableVUMeter)
            addSampleToVUMeter((int16_t)((l + r) / 2));
#endif
        ringPut(applyGain(l, EXT_AUDIO_GAIN_Q8), applyGain(r, EXT_AUDIO_GAIN_Q8));
    }
    if (repeat)
        ringPut(applyGain(l, EXT_AUDIO_GAIN_Q8), applyGain(r, EXT_AUDIO_GAIN_Q8));
}

// The sound goes to the I2S ring (pushAudio(), a frame at a time) or to HDMI.
static inline bool extAudio()
{
#if EXT_AUDIO_IS_ENABLED
    return settings.flags.useExtAudio || Frens::isHeadPhoneJackConnected();
#else
    return false;
#endif
}

// HDMI: the data-island queue (256 packets of 4 samples, 23 ms) is drained
// with the display, and has no cushion to speak of. A frame at a time, it
// would run dry when the frames come irregularly: in the frameskip's
// every-other-picture mode a frame that draws takes the whole frame and the
// one after it starts late. So it is topped up by time instead, to
// HDMI_TARGET samples, often (after each band of the picture, while drawing
// waits for the display, after the game's frame): the longest stretch
// without a top-up is a frame of the 68000, up to about 15 ms where the demo
// play ends. Each frame's sound is taken as soon as it is made. pico_shared
// drops packets above HSTX_AUDIO_DI_HIGH_WATERMARK (200).
#define HDMI_TARGET 768 // 192 packets, 17.4 ms
// The sound and the display run at the same rate, so what is buffered (the
// queue and the frames made, not pushed yet) only grows when the queue runs
// dry: then it is given HDMI_DRY_CUSHION samples of silence, which stay as a
// margin for the frames' sound being made later or sooner (core1 starts on
// a frame's sound when the 68000 is done with the frame).
#define HDMI_DRY_CUSHION 352 // 8 ms
static const int16_t *hdmiSrc = nullptr; // the frame's sound being pushed, from hdmiPos on
static int hdmiPos = 0;

static void __not_in_flash_func(pushHdmi)(const int16_t *buf, int n)
{
    const bool mute = !settings.flags.audioEnabled;
#if CPS_FRAME_STATS
    for (int i = 0; i < 2 * n; i++)
        audioSq += (uint32_t)(buf[i] * buf[i]);
    audioN += (uint32_t)(2 * n);
#endif
    for (int i = 0; i < n; i++)
    {
        const int16_t l = mute ? 0 : buf[2 * i], r = mute ? 0 : buf[2 * i + 1];
#if ENABLE_VU_METER
        if (settings.flags.enableVUMeter)
            addSampleToVUMeter((int16_t)((l + r) / 2));
#endif
        hstx_push_audio_sample(applyGain(l, DVI_AUDIO_GAIN_Q8), applyGain(r, DVI_AUDIO_GAIN_Q8));
    }
}

static const int16_t *hdmiNextFrame();
static void hdmiFrameDone();

static void __not_in_flash_func(pushHdmiDue)()
{
    if (extAudio())
        return;
#if CPS_FRAME_STATS
    const uint32_t lvl = hstx_di_queue_get_level();
    if (lvl < diLevelMin)
        diLevelMin = lvl;
    if (lvl > diLevelMax)
        diLevelMax = lvl;
#endif
    if (hstx_di_queue_get_level() == 0)
    {
        for (int i = 0; i < HDMI_DRY_CUSHION; i++)
            hstx_push_audio_sample(0, 0);
    }
    for (;;)
    {
        const int level = (int)hstx_di_queue_get_level() * 4;
        if (level >= HDMI_TARGET)
            return;
        if (!hdmiSrc)
        {
            hdmiSrc = hdmiNextFrame();
            hdmiPos = 0;
            if (!hdmiSrc)
                return;
        }
        int n = HDMI_TARGET - level;
        if (n > SAMPLES_PER_FRAME - hdmiPos)
            n = SAMPLES_PER_FRAME - hdmiPos;
        pushHdmi(hdmiSrc + 2 * hdmiPos, n);
        hdmiPos += n;
        if (hdmiPos >= SAMPLES_PER_FRAME)
        {
            hdmiSrc = nullptr;
            hdmiFrameDone();
        }
    }
}

// ---------------------------------------------------------------------------
// The sound board on core1, see "The sound board on core1" above.
//
// Frames are handed over through SOUND_SLOTS slots, frame i in slot i mod
// SOUND_SLOTS, with three counters: core0 copies a frame's events into its
// slot and raises `posted`; core1 makes the sound of each frame posted and
// raises `done`; core0 pushes the sound of the frames done and raises
// `pushed`. core0 posts frame k at the end of its own work on it (about 10 ms
// into the frame) and pushes frame k-1 at the start of frame k+2: core1 has
// nearly two frames for each frame, while it also serves the display's
// interrupts, so core0 never has to wait for it. A slot is only written by
// core1 between its post and its sound being done, and by core0 otherwise.
// ---------------------------------------------------------------------------
#define SOUND_SLOTS 3
static bool soundOnCore1 = false;
// the slots' events in PSRAM (the QSound board's are many: CPS_MAX_EVENTS),
// allocated at boot with the core's lasting memory
static cps_event_t *core1Events[SOUND_SLOTS];
static int core1Nevents[SOUND_SLOTS];
static int16_t core1Audio[SOUND_SLOTS][2 * SAMPLES_PER_FRAME];
static volatile uint32_t soundPosted = 0, soundDone = 0;
static uint32_t soundPushed = 0; // core0's own

#if CPS_FRAME_STATS
static void statsStartCounter();
#endif

static void __not_in_flash_func(soundTask)()
{
#if CPS_FRAME_STATS
    static bool counting = false; // the cycle counter is per core
    if (!counting)
    {
        statsStartCounter();
        counting = true;
    }
#endif
    const uint32_t done = soundDone;
    if (done == soundPosted)
        return;
    __dmb();
    const int slot = done % SOUND_SLOTS;
#if CPS_NO_SOUND_TEST
    // measuring: no sound board, to see what it costs core0 through the
    // shared XIP cache
    memset(core1Audio[slot], 0, sizeof(core1Audio[slot]));
#else
    cps_sound_frame(core1Events[slot], core1Nevents[slot], core1Audio[slot], SAMPLES_PER_FRAME);
#endif
    __dmb();
    soundDone = done + 1;
}

// Waits until core1 has made the sound of frames up to `frames`. A core1 that
// does not answer (it should within a frame) makes the sound go back to core0.
static void __not_in_flash_func(waitSoundDone)(uint32_t frames)
{
    const uint64_t t0 = Frens::time_us();
    while ((int32_t)(soundDone - frames) < 0)
    {
        if (Frens::time_us() - t0 > 100000)
        {
            printf("Sound on core1 does not answer: on core0 from now on\n");
            video_output_set_background_task(nullptr);
            soundOnCore1 = false;
            soundDone = soundPosted;
            break;
        }
        tight_loop_contents();
    }
    __dmb();
}

// core1 idle, nothing pending: before the sound board is reset or set up,
// and around the settings menu. The sound not pushed yet is dropped.
static void waitSound()
{
    hdmiSrc = nullptr;
    if (!soundOnCore1)
        return;
    waitSoundDone(soundPosted);
    soundPushed = soundPosted;
}

static void __not_in_flash_func(postSound)(const cps_event_t *events, int n)
{
    if (soundPosted - soundPushed >= SOUND_SLOTS)
    {
        // the slot is still taken (not pushed yet): drop that frame's sound
        waitSoundDone(soundPushed + 1);
        if (hdmiSrc == core1Audio[soundPushed % SOUND_SLOTS])
            hdmiSrc = nullptr; // HDMI was pushing it
        soundPushed++;
    }
    const int slot = soundPosted % SOUND_SLOTS;
    cps_event_t *dst = core1Events[slot];
    for (int i = 0; i < n; i++)
        dst[i] = events[i];
    core1Nevents[slot] = n;
    __dmb();
    soundPosted = soundPosted + 1;
}

// The sound to push at the start of a frame: two frames before the one posted
// last, or nothing when there is none yet.
static const int16_t *__not_in_flash_func(core1SoundToPush)()
{
    if (soundPosted - soundPushed < SOUND_SLOTS)
        return nullptr;
    waitSoundDone(soundPushed + 1);
    if (!soundOnCore1)
        return nullptr;
    const int16_t *audio = core1Audio[soundPushed % SOUND_SLOTS];
    soundPushed++;
    return audio;
}

// The sound of the frame just run: made here, or handed to core1.
static void __not_in_flash_func(makeSound)()
{
    const cps_event_t *events;
    const int n = cps_take_events(&events);
    if (soundOnCore1)
    {
        postSound(events, n);
        return;
    }
    cps_sound_frame(events, n, audioBuf, SAMPLES_PER_FRAME);
    audioPending = true;
}

// At the start of a frame: the sound of an earlier frame to the audio sinks.
// HDMI's next frame of sound: the oldest one made and not pushed yet, or
// none. Its slot stays taken (`pushed` is raised by hdmiFrameDone()) while it
// is pushed.
static const int16_t *__not_in_flash_func(hdmiNextFrame)()
{
    if (soundOnCore1)
    {
        if (soundDone == soundPushed)
            return nullptr;
        __dmb();
        return core1Audio[soundPushed % SOUND_SLOTS];
    }
    return audioPending ? audioBuf : nullptr;
}

static void __not_in_flash_func(hdmiFrameDone)()
{
    if (soundOnCore1)
        soundPushed++;
    else
        audioPending = false;
}

// The sound switched from HDMI to I2S (the headphone jack): the frame HDMI
// was pushing is dropped.
static void __not_in_flash_func(hdmiRelease)()
{
    if (hdmiSrc)
    {
        hdmiSrc = nullptr;
        hdmiFrameDone();
    }
}

// I2S: the sound to push in this frame, an earlier frame's, or none yet.
static const int16_t *__not_in_flash_func(frameSoundToPush)()
{
    if (soundOnCore1)
        return core1SoundToPush();
    if (!audioPending)
        return nullptr;
    audioPending = false;
    return audioBuf;
}

// I2S: part `part` of PUSH_PARTS of a frame's sound. In parts between the
// bands, so that the push does not hold up one band (see presentFrame()).
#define PUSH_PARTS 4
static void __not_in_flash_func(pushSoundPart)(const int16_t *audio, int part)
{
    const int a = SAMPLES_PER_FRAME * part / PUSH_PARTS, b = SAMPLES_PER_FRAME * (part + 1) / PUSH_PARTS;
    pushAudio(audio + 2 * a, b - a, part == 0, part == PUSH_PARTS - 1);
}

// The sound, in a frame that does not draw: HDMI topped up, or for I2S a
// frame's sound at once.
static void __not_in_flash_func(pushFrameSound)()
{
    if (!extAudio())
    {
        pushHdmiDue();
        return;
    }
    hdmiRelease();
    const int16_t *audio = frameSoundToPush();
    if (audio)
        for (int part = 0; part < PUSH_PARTS; part++)
            pushSoundPart(audio, part);
}

// ---------------------------------------------------------------------------
// Video: draw the picture from the machine's RAM as it is, plus the FPS
// digits. Called right after the frame pace returns, i.e. at the start of
// output VBLANK, before the next frame of the main CPU runs, so the
// single-buffered framebuffer is rewritten ahead of scan-out, band by band.
// The sprites and colours were prepared (cps_render_begin) at the end of the
// frame before, and an earlier frame's sound is pushed in four parts, after
// bands 1, 3, 5 and 7: nothing comes between the pace and the first rows,
// which the display reaches about 1.1 ms after the pace, and the push (1.25
// ms for the HDMI audio packets of a frame) is spread where the bands drawn
// are ahead of the display, so that no band waits for all of it. The borders above and below the
// picture are painted only when they need it.
// ---------------------------------------------------------------------------
static bool bordersValid = false;
static bool fpsShown = false;
static bool skipDraw = false; // the last frame ran late: this one is not drawn

// Frameskip. In a heavy stretch of play the 68000 (up to about 16,600
// instructions a frame) and the drawing do not fit a frame together. Left to
// lateness alone, pictures would be left out irregularly, and the late
// frames' bands would race the display. So after late frames (see
// LATE_PAIR) every other picture is drawn, regularly (the game still runs
// every frame), until a
// window of frames shows that every picture would fit again: the emulation
// and the drawing work (with the sound push) together under FIT_US on
// average. In that mode the pictures are drawn behind the display
// (presentFrame), so the frames that draw run late: that is expected there
// and does not count.
#define FIT_US 13500u
#define FIT_WINDOW 60
// Late frames in a row, the game's own work in a frame or two (Mega Man
// copies a stage's map into the graphics RAM in one), leave out their own
// pictures only. The mode starts with a late frame after one that drew,
// within LATE_PAIR frames of another late one: drawing that does not fit is
// late, leaves a picture out, draws and is late again.
#define LATE_PAIR 30
static uint32_t framesSinceLate = LATE_PAIR;
static bool halfRate = false;
static bool halfRateExit = false; // the window says the pictures fit again
static bool prevDrawn = false;
static uint32_t lastEmuUs = 0;
static bool drewThisFrame = false;
static uint32_t windowEmuSum = 0, windowDrawSum = 0, windowDrawn = 0, windowFrames = 0;

// Called at the end of a game frame: the frameskip's window.
static void frameskipUpdate(uint32_t drawUs)
{
    windowEmuSum += lastEmuUs;
    if (drewThisFrame)
    {
        windowDrawSum += drawUs;
        windowDrawn++;
    }
    if (++windowFrames >= FIT_WINDOW)
    {
        if (halfRate && windowDrawn && windowEmuSum / windowFrames + windowDrawSum / windowDrawn < FIT_US)
            halfRateExit = true; // at the next frame that is on time (paceFrame)
        windowFrames = 0;
        windowEmuSum = windowDrawSum = windowDrawn = 0;
    }
}

#if CPS_FRAME_STATS
#include "hardware/structs/m33.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/clocks.h"

// cps_internal.h's profiling: cycles per part of a frame, from the DWT cycle
// counter
extern "C" uint32_t cps_prof[15];

// Musashi's instruction hook (CPS_M68K_PROFILE): the 68000's instructions,
// for the frame with the longest run
static uint32_t m68kInsns = 0;
extern "C" void __not_in_flash_func(cps_m68k_profile_hook)(unsigned int pc)
{
    (void)pc;
    m68kInsns++;
}
extern "C" uint32_t cps_m68k_spins;
extern "C" uint32_t __not_in_flash_func(cps_cycles)(void)
{
    return m33_hw->dwt_cyccnt;
}

static void statsStartCounter()
{
    m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
    m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;
}

// A window of 300 game frames. Its frame rates are measured against the
// clock: the game frames run, the pictures drawn and the frames the display
// showed, from the time the window took. The printout itself blocks core0 for
// about 30 ms (stdio on the UART); the pacing is set back on the display
// afterwards, so it does not show as a late frame in the next window.
static struct
{
    uint32_t frames, emu_sum, emu_max, draw_sum, draw_max;
    uint32_t idle_sum, idle_min, late, skipped; // paceFrame(): the wait for the display
    uint32_t behind;                           // of the late frames: in the right display frame, too late to draw
    uint32_t torn;                             // bands finished after the display had passed them
    uint16_t torn_band[16];                    // per band (upright: of uprightBandEnd)
    uint32_t predrawn;                         // upright: bands drawn ahead (preDraw)
    int32_t slack_min[16];                     // per band: the least time left before its deadline, us
    uint32_t run_max, post_max, begin_max, push_max; // the parts' longest, us
    uint32_t m68k_max, mcu_max, slow_max;            // of run_max's parts in one frame, us
    uint32_t max_insns, max_spins, med_insns;        // the 68000's instructions and spins skipped in its longest frame
    uint32_t dropped;                          // display frames the game did not run (lagging more than a frame)
    uint64_t t0;                               // the window's start
    uint32_t disp0;                            // the display's frame counter then
    uint32_t underruns0;                       // the HDMI audio underruns then
    uint32_t underruns60;                      // and after the window's first second
    uint32_t xip_emu_acc, xip_emu_miss, xip_draw_acc, xip_draw_miss; // XIP cache accesses and misses (both cores)
} stats = {0, 0, 0, 0, 0, 0, UINT32_MAX, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

static void paceFrame(bool init);
static inline uint32_t displayFrameCounter();

static void statsWindowStart()
{
    memset(&stats, 0, sizeof(stats));
    stats.idle_min = UINT32_MAX;
    stats.t0 = Frens::time_us();
    stats.disp0 = displayFrameCounter();
    stats.underruns0 = hstx_di_queue_get_underrun_count();
}

// x frames in us microseconds, as frames a second with two decimals
static void printRate(const char *what, uint32_t x, uint64_t us)
{
    const uint32_t r = us ? (uint32_t)(((uint64_t)x * 100000000ull + us / 2) / us) : 0;
    printf("%s %lu.%02lu", what, (unsigned long)(r / 100), (unsigned long)(r % 100));
}

// The last window's numbers, for the frame rate line on screen (the serial
// console is not always there): emulation, drawing and the sound board
// (core1) per frame, and the least time left, in tenths of ms.
static char statsLine[40];
// the frame rate shown on screen: the time between its passes in the window
static uint32_t overlayDtMin = UINT32_MAX, overlayDtMax, overlayPasses;

static void statsAdd(uint32_t emu, uint32_t draw)
{
    if (stats.t0 == 0)
        statsWindowStart();
    stats.emu_sum += emu;
    stats.draw_sum += draw;
    if (emu > stats.emu_max)
        stats.emu_max = emu;
    if (draw > stats.draw_max)
        stats.draw_max = draw;
    if (++stats.frames == 60)
        stats.underruns60 = hstx_di_queue_get_underrun_count();
    if (stats.frames == 300)
    {
        const uint64_t us = Frens::time_us() - stats.t0;
        const uint32_t underrunsEnd = hstx_di_queue_get_underrun_count();
        const uint32_t disp = displayFrameCounter() - stats.disp0;
        printRate("frame rate: game", stats.frames, us);
        printRate(", drawn", stats.frames - stats.skipped, us);
        printRate(", display", disp, us);
        printf(" fps; %lu display frames dropped (%lu frames in %lu ms)\n", (unsigned long)stats.dropped,
               (unsigned long)stats.frames, (unsigned long)(us / 1000));
        printf("  overlay: %lu passes, %lu to %lu us apart, shows %lu\n", (unsigned long)overlayPasses,
               (unsigned long)(overlayPasses ? overlayDtMin : 0), (unsigned long)overlayDtMax, (unsigned long)fps);
        overlayDtMin = UINT32_MAX;
        overlayDtMax = 0;
        overlayPasses = 0;
        if (stats.frames)
            printf("  xip a frame: emulate %lu accesses %lu misses, draw %lu accesses %lu misses\n",
                   (unsigned long)(stats.xip_emu_acc / stats.frames),
                   (unsigned long)(stats.xip_emu_miss / stats.frames),
                   (unsigned long)(stats.xip_draw_acc / stats.frames),
                   (unsigned long)(stats.xip_draw_miss / stats.frames));
        printf("frame stats: emulate %lu us (max %lu), draw %lu us (max %lu)\n",
               (unsigned long)(stats.emu_sum / stats.frames), (unsigned long)stats.emu_max,
               (unsigned long)(stats.draw_sum / stats.frames), (unsigned long)stats.draw_max);
        const uint32_t mhz = clock_get_hz(clk_sys) / 1000000;
        printf("  max us: 68000 %lu (its runs %lu, of it slow bus %lu; -- %lu), sound hand-off %lu, "
               "sprite set-up %lu, sound push %lu; the 68000's longest frame: %lu instructions, %lu spins skipped "
               "(a frame in the middle of the window: %lu)\n",
               (unsigned long)stats.run_max, (unsigned long)stats.m68k_max, (unsigned long)stats.slow_max,
               (unsigned long)stats.mcu_max, (unsigned long)stats.post_max, (unsigned long)stats.begin_max,
               (unsigned long)stats.push_max, (unsigned long)stats.max_insns, (unsigned long)stats.max_spins,
               (unsigned long)stats.med_insns);
        printf("  idle us: avg %lu min %lu, late frames %lu (%lu of them less than a frame), frames not drawn %lu, "
               "bands torn %lu\n",
               (unsigned long)(stats.idle_sum / stats.frames), (unsigned long)stats.idle_min,
               (unsigned long)stats.late, (unsigned long)stats.behind, (unsigned long)stats.skipped,
               (unsigned long)stats.torn);
        if (stats.torn || shownView == CPS_VIEW_UPRIGHT)
        {
            printf("  bands drawn ahead %lu; bands (torn/least us to spare):", (unsigned long)stats.predrawn);
            for (int b = 0; b < 16 && (b < 9 || shownView != CPS_VIEW_UPRIGHT); b++)
                if (stats.torn_band[b] || stats.slack_min[b] != 0)
                    printf(" %d:%u/%ld", b, stats.torn_band[b], (long)stats.slack_min[b]);
            printf("\n");
        }
        printf("  parts us: 68000 %lu (palette copies %lu), sound board %lu (YM2151 %lu, OKI6295 %lu), draw %lu "
               "(scroll1 %lu, scroll2 %lu, scroll3 %lu, sprites %lu)\n",
               (unsigned long)(cps_prof[0] / mhz / stats.frames), (unsigned long)(cps_prof[9] / mhz / stats.frames),
               (unsigned long)(cps_prof[1] / mhz / stats.frames),
               (unsigned long)(cps_prof[2] / mhz / stats.frames), (unsigned long)(cps_prof[3] / mhz / stats.frames),
               (unsigned long)(cps_prof[4] / mhz / stats.frames), (unsigned long)(cps_prof[5] / mhz / stats.frames),
               (unsigned long)(cps_prof[6] / mhz / stats.frames), (unsigned long)(cps_prof[7] / mhz / stats.frames),
               (unsigned long)(cps_prof[8] / mhz / stats.frames));
        {
            // the drawing per picture drawn (the parts above are per frame)
            const uint32_t pics = stats.frames > stats.skipped ? stats.frames - stats.skipped : 1, q = mhz * pics;
            printf("  a picture us: draw %lu (listing %lu, waits for the graphics %lu; scroll1 %lu, scroll2 %lu, "
                   "scroll3 %lu, sprites %lu), %lu pictures\n",
                   (unsigned long)(cps_prof[4] / q), (unsigned long)(cps_prof[13] / q),
                   (unsigned long)(cps_prof[14] / q), (unsigned long)(cps_prof[5] / q),
                   (unsigned long)(cps_prof[6] / q), (unsigned long)(cps_prof[7] / q), (unsigned long)(cps_prof[8] / q),
                   (unsigned long)pics);
        }
        {
            const uint32_t e = stats.emu_sum / stats.frames / 100, d = stats.draw_sum / stats.frames / 100;
            const uint32_t i = stats.idle_min / 100, so = cps_prof[1] / mhz / stats.frames / 100;
            const uint32_t t = (cps_prof[5] + cps_prof[6] + cps_prof[7]) / mhz / stats.frames / 100,
                           p = cps_prof[8] / mhz / stats.frames / 100;
            snprintf(statsLine, sizeof(statsLine), "e%lu.%lu d%lu.%lu t%lu.%lu p%lu.%lu i%lu.%lu s%lu.%lu",
                     (unsigned long)(e / 10), (unsigned long)(e % 10), (unsigned long)(d / 10),
                     (unsigned long)(d % 10), (unsigned long)(t / 10), (unsigned long)(t % 10),
                     (unsigned long)(p / 10), (unsigned long)(p % 10), (unsigned long)(i / 10),
                     (unsigned long)(i % 10), (unsigned long)(so / 10), (unsigned long)(so % 10));
        }
        memset(cps_prof, 0, sizeof(uint32_t) * 15);
        const cps_stats_t *st = cps_stats();
        printf("  machine: pc %06lx/%04lx, sprites %lu, latch writes %lu, sound events max %lu, spins %lu/%lu, "
               "palette copies %lu, audio rms %lu\n",
               (unsigned long)st->main_pc, (unsigned long)st->sound_pc, (unsigned long)st->sprites_drawn,
               (unsigned long)st->latch_writes, (unsigned long)st->max_events, (unsigned long)st->m68k_spins,
               (unsigned long)st->z80_spins, (unsigned long)st->palette_copies,
               (unsigned long)(audioN ? (uint32_t)__builtin_sqrt((double)audioSq / audioN) : 0));
        // The HDMI audio: packets the display wanted when the queue was empty
        // (heard as a gap), counted over the window (the printout itself
        // holds core0 for about two frames, which the display then misses;
        // see statsWindowStart), and the queue's level at a push
        // (the printout holds core0 for two frames, whose sound the queue
        // then lacks: underruns in the window's first second)
        printf("  hdmi audio: %lu underruns (%lu after the first second), queue at a push min %lu max %lu\n",
               (unsigned long)(underrunsEnd - stats.underruns0), (unsigned long)(underrunsEnd - stats.underruns60),
               (unsigned long)diLevelMin, (unsigned long)diLevelMax);
        diLevelMin = UINT32_MAX;
        diLevelMax = 0;
        audioSq = 0;
        audioN = 0;
        paceFrame(true); // the printout took ~30 ms: not the game's lateness
        statsWindowStart();
    }
}
#endif

static uint32_t lastDrawUs = 0;
static uint32_t lastDrawWorkUs = 0; // lastDrawUs without the waits for the display
static uint32_t drawWaited = 0;

// Where the display is. The frame counter advances at the start of the
// vertical sync (480p: line 10 of 525); the picture's row y is sent
// 2 + 33 + 2 * (PIC_Y + y) lines later. A frame that had to wait for the
// counter knows that moment exactly (frameStartUs); the frames after it are
// DISPLAY_FRAME_US apart (59.94 Hz, as measured on the Fruit Jam).
#define DISPLAY_FRAME_US 16683u
#define DISPLAY_LINE_NS ((DISPLAY_FRAME_US * 1000u) / 525u)
static inline uint32_t rowSentUs(int y) // after the frame's start
{
    return ((uint32_t)(2 + 33 + 2 * (PIC_Y + y)) * DISPLAY_LINE_NS) / 1000u;
}
// The same for row v of the upright canvas: its 384 rows on the 480 lines,
// a row first shown (blended) on line 5v/4 - 1, and wholly sent two lines
// later (hstx_scale_row in pico_shared).
static inline uint32_t uprightRowSentUs(int v)
{
    const int line = v > 0 ? (5 * v) / 4 - 1 : 0;
    return ((uint32_t)(2 + 33 + line) * DISPLAY_LINE_NS) / 1000u;
}

// The view of the game running: the raster (0), or for a vertical game what
// the settings' Tate mode asks for: Off the upright picture, "Bottom left"
// (a monitor turned clockwise) the raster as it is (MAME's ROT270 puts the
// picture's bottom at the raster's left), "Bottom right" the raster turned
// 180 degrees.
static int gameView()
{
    if (running < 0 || !cps_sets[running].vertical)
        return 0;
    switch (settings.flags.tateMode)
    {
    case 1:
        return 0;
    case 2:
        return CPS_VIEW_FLIP;
    default:
        return CPS_VIEW_UPRIGHT;
    }
}

// Where the upright view's bands end. The wider a band, the faster it is
// drawn (cps_render_view), but it must be done before the display sends its
// first row: row 0 is sent about 1.1 ms after the frame starts, then a row
// every 40 us, and a row takes 25-30 us to draw, so the display gains on the
// drawing only slowly. Each band below is done with ~0.4 ms to spare at
// 30 us a row (the measured torn bands of 64-row bands from row 64 on).
static const uint16_t uprightBandEnd[] = {16, 32, 64, 96, 128, 192, 256, 320, CPS_W};

// The upright view's first bands of the coming picture, drawn ahead
// (preDraw): how many, and the time it took (counted with the picture's
// drawing).
static int preDrawn = 0;
static uint32_t preDrawUs = 0;
static uint32_t frameStartUs = 0; // the start of the display frame being drawn
// The latest a picture may start drawing after its display frame began: the
// first band (the slowest ~1 ms) must be done before row 0 is sent.
#define DRAW_START_LIMIT_US 500u
// drawing behind the display: a band after the display has sent it, plus this
#define BEAM_MARGIN_US 30u

// The game's canvas: the picture fills it, and the display shows black
// around it (stretch35_line in pico_shared's HSTX driver).
static void paintBorders(int view)
{
    setCanvas(view == CPS_VIEW_UPRIGHT ? CANVAS_UPRIGHT : CANVAS_WIDE);
    shownView = view;
}

// The frame rate and the HSTX auto-resyncs since boot, over the top left of
// the picture (which fills the display): "60", and below it "R0" ("R" and a
// digit, "R+" from 10 on; the serial log gives the exact total with each
// resync). Drawn right after the first band, before the display reaches it
// (as pico-rastan).
static void drawFps()
{
    char s[3] = {(char)('0' + (fps / 10) % 10), (char)('0' + fps % 10), 0};
    overlayText(0, 0, s, rgb(255, 255, 255), rgb(0, 0, 0));
#if FRENS_HDMI // the LCD (FRENS_LCD) has no resyncs
    const int n = get_video_output_resync_count();
    char r[3] = {'R', (char)(n < 10 ? '0' + n : '+'), 0};
    overlayText(0, 1, r, rgb(255, 255, 255), rgb(0, 0, 0));
#endif
}

static void __noinline __not_in_flash_func(presentFrame)()
{
    if (state != State::Game)
    {
        pushFrameSound(); // the silence of the menus
        return;
    }
    const uint64_t t0 = Frens::time_us();
    const bool showFps = settings.flags.displayFrameRate;
    drawWaited = 0;

    const int view = gameView();
    if (!bordersValid || (fpsShown && !showFps) || view != shownView)
    {
        paintBorders(view);
        bordersValid = true;
        skipDraw = false;
    }
    fpsShown = showFps;

    if (!skipDraw)
    {
        // In bands of rows, each complete (layers and sprites) before the
        // display, which started scanning the picture at the pace, reaches
        // it. Between the bands: an earlier frame's sound, in four parts.
        //
        // In the frameskip's every-other-picture mode, a picture takes about
        // as long to draw as the display takes to send it: drawn ahead of
        // the display it would be overtaken (torn). There each band is drawn
        // behind the display instead, once it has sent the band: this frame
        // still shows the last picture whole, the next one this picture,
        // whole (the display comes back to a band a frame later).
        const bool behind = halfRate;
        const bool ext = extAudio();
        if (ext)
            hdmiRelease();
        const int16_t *pushing = nullptr;
        uint32_t &waited = drawWaited;
        waited = 0;
        const bool upright = view == CPS_VIEW_UPRIGHT;
        const int rows = upright ? CPS_W : CPS_H;
        // the upright view in the bands of uprightBandEnd, after those drawn
        // ahead (preDraw); the frame rate then too
        const int b0 = upright ? preDrawn : 0;
        int band = b0, here = 0, parts = 0;
        bool asked = false;
        if (b0 && showFps)
            drawFps();
        for (int y = b0 ? uprightBandEnd[b0 - 1] : 0, n; y < rows; y += n, band++, here++)
        {
            n = !upright ? DRAW_BAND : uprightBandEnd[band] - y;
            if (behind)
            {
                const uint32_t sent = (upright ? uprightRowSentUs(y + n + 2) : rowSentUs(y + n)) + BEAM_MARGIN_US,
                               w0 = time_us_32();
                while (time_us_32() - frameStartUs < sent)
                {
                    if (!ext)
                        pushHdmiDue();
                    tight_loop_contents();
                }
                waited += time_us_32() - w0;
            }
            if (view)
                cps_render_view(view, fbLine(y), upright ? CPS_H : CPS_W, y, y + n);
            else
            {
#if FRENS_LCD
                cps_render_rows(bandBuf, CPS_W, y, y + n);
                for (int i = 0; i < n; i++)
                    memcpy(fbLine(y + i), bandBuf + i * CPS_W, CPS_W * sizeof(uint16_t));
#else
                cps_render_rows(fbLine(y), CPS_W, y, y + n);
#endif
            }
#if CPS_FRAME_STATS
            if (!behind && band < 16)
            {
                const int32_t slack = (int32_t)(upright ? uprightRowSentUs(y) : rowSentUs(y)) -
                                      (int32_t)(time_us_32() - frameStartUs);
                if (slack < 0)
                {
                    stats.torn++;
                    stats.torn_band[band]++;
                }
                if (stats.slack_min[band] == 0 || slack < stats.slack_min[band])
                    stats.slack_min[band] = slack ? slack : -1;
            }
#endif
            if (y == 0 && showFps)
                drawFps();
            // the sound: HDMI topped up after every band; for I2S an earlier
            // frame's sound in parts, after the bands 1, 3, 5 and 7 drawn here
            // (the rest after the last)
#if CPS_FRAME_STATS
            const uint32_t p0 = time_us_32();
#endif
            if (!ext)
                pushHdmiDue();
            else if ((here & 1) && parts < PUSH_PARTS)
            {
                if (!asked)
                {
                    pushing = frameSoundToPush();
                    asked = true;
                }
                if (pushing)
                    pushSoundPart(pushing, parts);
                parts++;
            }
#if CPS_FRAME_STATS
            const uint32_t pt = time_us_32() - p0;
            if (pt > stats.push_max)
                stats.push_max = pt;
#endif
        }
        if (ext)
        {
            if (!asked)
                pushing = frameSoundToPush();
            for (; pushing && parts < PUSH_PARTS; parts++)
                pushSoundPart(pushing, parts);
        }
    }
    else
    {
        pushFrameSound();
#if CPS_FRAME_STATS
        stats.skipped++;
#endif
    }
    lastDrawUs = (uint32_t)(Frens::time_us() - t0) + preDrawUs;
    lastDrawWorkUs = lastDrawUs - drawWaited;
    preDrawn = 0;
    preDrawUs = 0;
}

// The upright view: the first bands of the coming picture, drawn as soon as
// it is ready (after the 68000's frame and cps_render_begin), behind the
// display, which sent those rows of this picture long ago. That gives the
// race with the display (presentFrame) a head start: with only the ~1.1 ms
// between the frame's start and its row 0, the upright view's narrow first
// bands could not keep ahead. Only while the next frame is to be drawn whole
// ahead of the display (not in the every-other-picture mode), and only bands
// that fit before the next display frame starts.
static void __not_in_flash_func(preDraw)()
{
    preDrawn = 0;
    preDrawUs = 0;
    // in the every-other-picture mode only before the frame that leaves it
    // (paceFrame: it draws ahead of the display again, after one that did not
    // draw)
    const bool leaving = halfRate && halfRateExit && !drewThisFrame;
    if ((halfRate && !leaving) || !bordersValid || shownView != CPS_VIEW_UPRIGHT || gameView() != CPS_VIEW_UPRIGHT)
        return;
    const uint32_t t0 = time_us_32();
    int b = 0;
    while (b < 5)
    {
        const int y = b ? uprightBandEnd[b - 1] : 0, y1 = uprightBandEnd[b];
        const uint32_t now = time_us_32() - frameStartUs;
        // the display done with these rows in this frame, and room (1.5 ms,
        // more than a band takes) before the next frame starts
        if (now < uprightRowSentUs(y1 + 2) + BEAM_MARGIN_US || now + 1500u > DISPLAY_FRAME_US)
            break;
        cps_render_view(CPS_VIEW_UPRIGHT, fbLine(y), CPS_H, y, y1);
        if (y == 0 && settings.flags.displayFrameRate)
            drawFps();
        b++;
    }
    preDrawn = b;
    preDrawUs = time_us_32() - t0;
#if CPS_FRAME_STATS
    stats.predrawn += (uint32_t)b;
#endif
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

// One GPIO port's pad in io::GamePadState button bits; see pico-outrun's
// nespadGameBits() for why the pad type is read as "SNES or not".
static uint32_t nespadGameBits(uint16_t n, uint8_t type)
{
    typedef io::GamePadState::Button B;
    uint32_t b = 0;
    if (n & (1u << 2)) b |= B::SELECT;
    if (n & (1u << 3)) b |= B::START;
    if (n & (1u << 4)) b |= B::UP;
    if (n & (1u << 5)) b |= B::DOWN;
    if (n & (1u << 6)) b |= B::LEFT;
    if (n & (1u << 7)) b |= B::RIGHT;
    if (type != NESPAD_TYPE_SNES)
    {
        if (n & (1u << 0)) b |= B::A;
        if (n & (1u << 1)) b |= B::B;
    }
    else
    {
        if (n & (1u << 0)) b |= B::B;
        if (n & (1u << 1)) b |= B::Y;
        if (n & (1u << 8)) b |= B::A;
        if (n & (1u << 9)) b |= B::X;
        if (n & (1u << 10)) b |= B::L;
        if (n & (1u << 11)) b |= B::R;
    }
    return b;
}

// io::GamePadState buttons to cps_input.h's pad bits.
static uint32_t padBits(uint32_t b)
{
    typedef io::GamePadState::Button B;
    uint32_t p = 0;
    if (b & B::A) p |= CPS_PAD_A;
    if (b & B::B) p |= CPS_PAD_B;
    if (b & B::X) p |= CPS_PAD_X;
    if (b & B::Y) p |= CPS_PAD_Y;
    if (b & B::SELECT) p |= CPS_PAD_SELECT;
    if (b & B::START) p |= CPS_PAD_START;
    if (b & B::UP) p |= CPS_PAD_UP;
    if (b & B::DOWN) p |= CPS_PAD_DOWN;
    if (b & B::LEFT) p |= CPS_PAD_LEFT;
    if (b & B::RIGHT) p |= CPS_PAD_RIGHT;
    if (b & B::L) p |= CPS_PAD_L;
    if (b & B::R) p |= CPS_PAD_R;
    if (b & B::C) p |= CPS_PAD_C;
    if (b & B::Z) p |= CPS_PAD_Z;
    return p;
}

// A Mega Drive pad (pico_shared's names): A, B, C below X, Y, Z.
static bool megaDrivePad(const io::GamePadState &gp)
{
    const char *n = gp.GamePadShortName;
    return n && (!strcmp(n, "GM1") || !strcmp(n, "GM2") || !strcmp(n, "MD"));
}

// The two players' controllers: *p1 and *p2 the pads' own buttons (coin,
// start, the menu, the games that read them by position), *g1 and *g2 by
// role, which the games with up to three buttons play (cps_pads_roles(): the
// Button Layout setting applies to the pads with four face buttons).
// Player 1: the first USB pad, the first GPIO pad and the Wii pad; player 2:
// the second USB pad and the second GPIO pad.
static void readPads(uint16_t wii, uint32_t *p1, uint32_t *p2, uint32_t *g1, uint32_t *g2)
{
    typedef io::GamePadState::Button B;
    const int snesLayout = settings.flags.snesButtonLayout;
    uint32_t a = 0, b = 0, ga = 0, gb = 0;
    // One pad: its buttons, and the same by role.
    auto add = [snesLayout](uint32_t &p, uint32_t &g, uint32_t buttons, bool fourFaceButtons) {
        const uint32_t bits = padBits(buttons);
        p |= bits;
        g |= cps_pads_roles(bits, snesLayout && fourFaceButtons);
    };
    auto &gp = io::getCurrentGamePadState(0);
    if (gp.connected)
        add(a, ga, gp.buttons, gp.snesFaceButtons);
    auto &gp2 = io::getCurrentGamePadState(1);
    if (gp2.connected)
        add(b, gb, gp2.buttons, gp2.snesFaceButtons);
#if NES_PIN_CLK != -1
    add(a, ga, nespadGameBits(nespad_states_ext[0], nespad_padtype[0]), nespad_padtype[0] == NESPAD_TYPE_SNES);
#endif
#if NES_PIN_CLK_1 != -1
    add(b, gb, nespadGameBits(nespad_states_ext[1], nespad_padtype[1]), nespad_padtype[1] == NESPAD_TYPE_SNES);
#endif
    uint32_t w = 0;
    if (wii & (1u << 0)) w |= B::A;
    if (wii & (1u << 1)) w |= B::B;
    if (wii & (1u << 2)) w |= B::SELECT;
    if (wii & (1u << 3)) w |= B::START;
    if (wii & (1u << 4)) w |= B::UP;
    if (wii & (1u << 5)) w |= B::DOWN;
    if (wii & (1u << 6)) w |= B::LEFT;
    if (wii & (1u << 7)) w |= B::RIGHT;
    if (wii & (1u << 8)) w |= B::X;
    if (wii & (1u << 9)) w |= B::Y;
    if (wii & (1u << 10)) w |= B::L;
    if (wii & (1u << 11)) w |= B::R;
    add(a, ga, w, true); // the Wii Classic controller has four, as pico-infonesPlus takes it
    // the face buttons' layout (the six-button games): the Mega Drive's two
    // rows for its pads, else a diamond (SNES, PlayStation, Xbox, the GPIO
    // pads, the Wii Classic controller, a keyboard)
    *p1 = a | (gp.connected && megaDrivePad(gp) ? 0 : CPS_PAD_DIAMOND);
    *p2 = b | (gp2.connected && megaDrivePad(gp2) ? 0 : CPS_PAD_DIAMOND);
    *g1 = ga;
    *g2 = gb;
}

// ---------------------------------------------------------------------------
// Wii Classic controller (I2C): started here before the game and retried
// about once a second while no pad answers. From pico-mooncresta.
// ---------------------------------------------------------------------------
#if WII_PIN_SDA >= 0 and WII_PIN_SCL >= 0
static void wiipadPoll()
{
    static int frames = 0;
    if (wiipad_is_connected() || ++frames < 60)
        return;
    frames = 0;
    wiipad_begin();
}
#endif

// ---------------------------------------------------------------------------
// Frame pacing: one game frame per displayed frame, from the display's frame
// counter (see pico-galagino's main.cpp). A frame that overruns a displayed
// frame is caught up by starting the next one at once, so no sound is lost,
// and the next picture is not drawn, which gives the time back; one more than
// a frame behind, the missed frames are dropped.
// ---------------------------------------------------------------------------
static inline uint32_t displayFrameCounter()
{
    return hstx_getframecounter();
}

#define PACE_PUSH_GUARD_US 600u // no HDMI top-up this close to a frame's start

static void paceFrame(bool init)
{
    static uint32_t target = 0;
    static uint32_t syncCount = 0, syncUs = 0; // the last display frame start seen as it happened
    static bool synced = false;
    if (init)
    {
        target = displayFrameCounter();
        skipDraw = false;
        synced = false;
        return;
    }
    target++;
    const int32_t lag = (int32_t)(displayFrameCounter() - target);
#if CPS_FRAME_STATS
    const uint64_t w0 = Frens::time_us();
#endif
    skipDraw = false;
    if (lag < 0)
    {
        // HDMI is topped up while this waits (so that the top-up after the
        // first band, which has the least time to spare, is small), but not
        // close to the display frame's start, where the drawing begins
        const uint32_t due = syncUs + (target - syncCount) * DISPLAY_FRAME_US;
        while ((int32_t)(displayFrameCounter() - target) < 0)
        {
            if (synced && (int32_t)(due - time_us_32()) > (int32_t)PACE_PUSH_GUARD_US)
                pushHdmiDue();
            __compiler_memory_barrier(); // the counter is advanced by core1
        }
        frameStartUs = syncUs = time_us_32();
        syncCount = target;
        synced = true;
    }
    else if (lag > 0)
    {
        target = displayFrameCounter();
        skipDraw = true;
        synced = false;
#if CPS_FRAME_STATS
        stats.late++;
        stats.dropped += (uint32_t)lag; // display frames without a game frame of their own
#endif
    }
    else
    {
        // The display frame this one was meant for has begun. Drawn now,
        // the picture would be overwritten while the display sends it (torn
        // lines), unless it began only just now.
        frameStartUs = syncUs + (target - syncCount) * DISPLAY_FRAME_US;
        // with bands drawn ahead (preDraw), the first band left has until
        // its first row is sent, less a band's worth of drawing
        uint32_t startLimit = DRAW_START_LIMIT_US;
        if (preDrawn)
        {
            const uint32_t due = uprightRowSentUs(uprightBandEnd[preDrawn - 1]);
            if (due > 1500u + DRAW_START_LIMIT_US)
                startLimit = due - 1500u;
        }
        if (!synced || time_us_32() - frameStartUs > startLimit)
        {
            skipDraw = true;
#if CPS_FRAME_STATS
            stats.late++;
            stats.behind++;
#endif
        }
    }
    // the frameskip: a late frame starts the every-other-picture mode; in
    // it, the frame after one that drew does not draw. The mode ends on a
    // frame after one that did not draw: one that drew, behind the display,
    // took the whole frame, so the frame after it is late by design and
    // would start the mode again at once.
    if (halfRate && halfRateExit && !prevDrawn && !skipDraw)
    {
        halfRate = false;
        halfRateExit = false;
    }
    if (skipDraw && !halfRate)
    {
        if (framesSinceLate < LATE_PAIR && prevDrawn)
        {
            halfRate = true;
            halfRateExit = false;
            windowFrames = 0;
            windowEmuSum = windowDrawSum = windowDrawn = 0;
        }
        framesSinceLate = 0;
    }
    else if (halfRate && prevDrawn)
        skipDraw = true;
    if (framesSinceLate < LATE_PAIR)
        framesSinceLate++;
    drewThisFrame = !skipDraw;
    prevDrawn = drewThisFrame;
#if CPS_FRAME_STATS
    const uint32_t idle = (uint32_t)(Frens::time_us() - w0);
    stats.idle_sum += idle;
    if (idle < stats.idle_min)
        stats.idle_min = idle;
#endif
}

// ---------------------------------------------------------------------------
// Once per frame
// ---------------------------------------------------------------------------
static void processPerFrame()
{
    paceFrame(false);

    // The frame rate: the game's frames counted over a second. The time
    // between two frame starts would not do: with the frameskip, the frame
    // after a picture drawn behind the display starts at once, to catch up.
    if (settings.flags.displayFrameRate)
    {
        static uint64_t fpsStart = 0;
        static uint32_t fpsFrames = 0;
        uint64_t now = Frens::time_us();
        uint64_t dt = now - lastFrameUs;
        lastFrameUs = now;
        if (fpsStart == 0 || now - fpsStart > 3000000)
        {
            fpsStart = now; /* first pass, or back from a menu */
            fpsFrames = 0;
        }
        else if (++fpsFrames, now - fpsStart >= 1000000)
        {
            fps = (uint32_t)(((uint64_t)fpsFrames * 1000000 + (now - fpsStart) / 2) / (now - fpsStart));
            fpsStart = now;
            fpsFrames = 0;
        }
#if CPS_FRAME_STATS
        if (dt < overlayDtMin)
            overlayDtMin = (uint32_t)dt;
        if (dt > overlayDtMax)
            overlayDtMax = (uint32_t)dt;
        overlayPasses++;
#endif
    }

#if CPS_FRAME_STATS
    xip_ctrl_hw->ctr_acc = 0; // saturating counters: cleared before each part
    xip_ctrl_hw->ctr_hit = 0;
#endif
    presentFrame(); // and, after its second band, the sound of an earlier frame
    if (state == State::Chooser)
        carouselRender(carousel); // ahead of the scan-out
#if CPS_FRAME_STATS
    {
        const uint32_t a = xip_ctrl_hw->ctr_acc, h = xip_ctrl_hw->ctr_hit;
        stats.xip_draw_acc += a;
        stats.xip_draw_miss += a - h;
    }
#endif

    Frens::pollHeadPhoneJack();

#if ENABLE_VU_METER
    // Fruit Jam Button 2 toggles the VU meter, as in the sibling emulators.
    if (isVUMeterToggleButtonPressed())
    {
        settings.flags.enableVUMeter = !settings.flags.enableVUMeter;
        FrensSettings::savesettings();
        turnOffAllLeds();
    }
#endif

    nespad_read_start();
    Frens::blinkLed((displayFrameCounter() >> 5) & 1);
    nespad_read_finish();

    tuh_task();
    uint16_t wii = 0;
#if WII_PIN_SDA >= 0 and WII_PIN_SCL >= 0
    wiipadPoll();
    wii = wiipad_read(); // boards without the Wii port do not link wiipad at all
#endif

    uint32_t p1 = 0, p2 = 0, g1 = 0, g2 = 0;
    readPads(wii, &p1, &p2, &g1, &g2);
    int settingsCombo = 0, fpsToggle = 0;
    const cps_set_info_t *rs = &cps_sets[running >= 0 ? running : 0];
    const uint32_t in = cps_pads_map(&pads, p1, p2, g1, g2, rs->buttons, rs->controls, settings.flags.rapidFireOnB,
                                     &settingsCombo, &fpsToggle);
    if (fpsToggle)
        settings.flags.displayFrameRate = !settings.flags.displayFrameRate;
    // Outside a game SELECT pressed and let go alone, a coin in a game, opens
    // the settings menu too: as in the other emulators' lists
    if (settingsCombo || (state != State::Game && (in & (CPS_IN_COIN1 | CPS_IN_COIN2))))
        showSettings = true;

    if (showSettings)
    {
        showSettings = false;
        // the menu can return to pico-bootLoader: an EEPROM's change not
        // yet written, the battery RAM always
        if (eepromSaveIn || cps_backup_bytes() > CPS_EEPROM_BYTES)
            saveEeprom();
        waitSound(); // core1 idle: Reset Game resets the sound board from here
        audioPending = false;
        g_settings_visibility = state != State::Game ? visibilityList
                                : navailable > 1     ? visibilityQuit
                                                     : visibilityOnly;
        menuCanvas(); // the menu draws on the 320x240 canvas
        int rval = showSettingsMenu(true);

        // menu.cpp saves only down the SAVE path; `settings` only ever holds
        // committed values, so writing again can never persist a cancelled edit.
        FrensSettings::savesettings();
        scaleMode8_7_ = Frens::applyScreenMode(settings.screenMode);
        Frens::setVolume(settings.volumeLevel);

        // Without a set there is nothing to return to. Reboot, so a set just
        // copied onto the card in USB drive mode is picked up.
        if (state == State::NoSets)
        {
            printf("Rebooting to look for the ROM sets again...\n");
            watchdog_reboot(0, 0, 0);
            while (true)
                tight_loop_contents();
        }
        if (state == State::Game)
        {
            const bool newDips = dipsChanged;
            dipsChanged = false;
            if (newDips)
            {
                cps_set_dips(dipPorts);
                cps_set_fast_cpu(cpuFast); // the 68000's speed too: reset below
            }
            if (testRequested)
            {
                testRequested = false;
                testHold = 60; // a second: the game opens its test menu
            }
            if (rval == 3 && navailable > 1) // Quit game: back to the set menu
                enterChooser();
            else if (rval == 5 || newDips) // Reset Game, or the DIP switches changed
            {
                cps_reset();
                cps_sound_reset();
                cps_render_begin();
            }
        }
        else if (state == State::Chooser)
        {
            carouselRedraw();
        }
        else if (state == State::Failed)
        {
            enterSets();
        }
        cps_pads_reset(&pads);
        bordersValid = false; // the menu drew over the whole screen
        paceFrame(true);
        lastFrameUs = Frens::time_us();
        return;
    }

    switch (state)
    {
    case State::Game:
    {
        const uint64_t t0 = Frens::time_us();
#if CPS_FRAME_STATS
        const uint32_t q11 = cps_prof[11], q12 = cps_prof[12], q7 = cps_prof[7];
        const uint32_t spins0 = cps_m68k_spins;
        m68kInsns = 0;
#endif
#if CPS_FRAME_STATS
        xip_ctrl_hw->ctr_acc = 0;
        xip_ctrl_hw->ctr_hit = 0;
#endif
        cps_run_frame(testHold > 0 ? in | CPS_IN_TEST : in);
        if (testHold > 0)
            testHold--;
        eepromFrame();
#if CPS_FRAME_STATS
        {
            const uint32_t a = xip_ctrl_hw->ctr_acc, h = xip_ctrl_hw->ctr_hit;
            stats.xip_emu_acc += a;
            stats.xip_emu_miss += a - h;
        }
#endif
#if CPS_FRAME_STATS
        const uint32_t ta = time_us_32();
        {
            const uint32_t mhz = clock_get_hz(clk_sys) / 1000000;
            const uint32_t c68 = (cps_prof[11] - q11) / mhz, cs = (cps_prof[12] - q12) / mhz,
                           c51 = (cps_prof[7] - q7) / mhz;
            if (c68 > stats.m68k_max)
            {
                stats.m68k_max = c68;
                stats.max_insns = m68kInsns;
                stats.max_spins = cps_m68k_spins - spins0;
            }
            if (stats.frames == 150)
                stats.med_insns = m68kInsns;
            if (cs > stats.slow_max)
                stats.slow_max = cs;
            if (c51 > stats.mcu_max)
                stats.mcu_max = c51;
        }
#endif
        makeSound();
        pushHdmiDue(); // before the wait for the display (see HDMI_TARGET)
#if CPS_FRAME_STATS
        const uint32_t tb = time_us_32();
#endif
        cps_render_begin(); // the next draw's sprites and colours, from this frame
        lastEmuUs = (uint32_t)(Frens::time_us() - t0);
        frameskipUpdate(lastDrawWorkUs);
        preDraw(); // the upright view's first bands of the next picture
#if CPS_FRAME_STATS
        {
            const uint32_t tc = time_us_32(), run = ta - (uint32_t)t0, post = tb - ta, begin = tc - tb;
            if (run > stats.run_max)
                stats.run_max = run;
            if (post > stats.post_max)
                stats.post_max = post;
            if (begin > stats.begin_max)
                stats.begin_max = begin;
        }
        statsAdd((uint32_t)(Frens::time_us() - t0), lastDrawUs);
#else
        (void)t0;
#endif
        break;
    }
    case State::Chooser:
    {
        // silence: pushed as audioBuf, core1 making nothing
        memset(audioBuf, 0, sizeof(audioBuf));
        if (!soundOnCore1)
            audioPending = true;
        const int place = carouselFrame(carousel, carouselButtons(p1));
        const int set = place >= 0 ? carouselOrder[place] : -1;
        if (set >= 0)
        {
            startSet(set);
            bordersValid = false;
            paceFrame(true);
        }
        break;
    }
    case State::Failed:
#if FRENS_ATTRACT_APP
        // Attract mode: the reason on screen for a few seconds, then the
        // loader's next application
        {
            static int attractFailedFrames = 0;
            if (Frens::attractActive() && ++attractFailedFrames >= 5 * 60)
                Frens::attractNext();
        }
#endif
        if (p1 & CPS_PAD_START)
        {
            enterSets();
            bordersValid = false;
        }
        else
            ArcadeUi::settingsLine();
        break;
    case State::NoSets:
#if FRENS_ATTRACT_APP
        if (Frens::attractActive())
            Frens::attractNext(); // nothing to show
#endif
        ArcadeUi::settingsLine(NO_SETS_MORE);
        break;
    }

}

int main()
{
    // The clock is fixed (see CPS_CLOCKFREQ_KHZ): with the two limits equal
    // there is nothing to choose; initAll() reconciles the setting with
    // FlashParams.
    Frens::setOverclockLimits(CPS_CLOCKFREQ_KHZ, CPS_CLOCKFREQ_KHZ, CPS_VOLTAGE, CPS_VOLTAGE);
    Frens::setClocksAndStartStdio(CPS_CLOCKFREQ_KHZ, CPS_VOLTAGE);

    printf("==========================================================================================\n");
    printf("picoCPS1 %s\n", SWVERSION);
    printf("Build date: %s %s\n", __DATE__, __TIME__);
    printf("HW_CONFIG=%d  HSTX=%d  CPU freq: %lu kHz\n", HW_CONFIG, HSTX, (unsigned long)(clock_get_hz(clk_sys) / 1000));
    printf("==========================================================================================\n");

#if CPS_FRAME_STATS
    statsStartCounter();
#endif
    FrensSettings::initSettings(FrensSettings::ARCADE);
    cps_init(CPS_FMT_RGB555, SAMPLERATE);

    // No ROM is ever selected through the browser; the sets are read below.
    char dummyRom[FF_MAX_LFN];
    dummyRom[0] = 0;
    clearRestartMark();
    sdOk = Frens::initAll(dummyRom, CPS_CLOCKFREQ_KHZ, 0, 0, AUDIOBUFFERSIZE, false, true);

    if (sdOk)
    {
        // loadsettings() inside initAll resets every setting when
        // settings.currentDir does not exist. There is no ROM browser to
        // create it, so make it (FR_EXIST later on is fine) and load again.
        f_mkdir("/roms");
        f_mkdir(ROMROOT);
        FrensSettings::loadsettings();
    }
    // All arcade games share /settings_ARC.dat and with it currentDir. Keep it
    // at /roms/arcade, which every arcade game creates.
    strcpy(settings.currentDir, ROMROOT);
    g_settings_visibility = visibilityList;
    g_available_screen_modes = g_available_screen_modes_ct;
    if (!g_available_screen_modes[static_cast<int>(settings.screenMode)])
        settings.screenMode = ScreenMode::NOSCANLINE_1_1;
    scaleMode8_7_ = Frens::applyScreenMode(settings.screenMode);
    // The saved volume, on the DAC or the PWM output (initAll() sets it as well).
    Frens::setVolume(settings.volumeLevel);

#if WII_PIN_SDA >= 0 and WII_PIN_SCL >= 0
    // after initAll(), so after the DAC: see wiipadPoll()
    if (!wiipad_is_connected())
        wiipad_begin();
#endif

    video_output_set_background_task(soundTask);
    soundOnCore1 = true;
    printf("Sound board on core1\n");

    printf("PSRAM: %s\n", Frens::isPsramEnabled() ? "yes" : "no: the game cannot run");
    // the core's lasting memory first, so that the sets' data has PSRAM in
    // one piece
    if (Frens::isPsramEnabled() && !cps_reserve(psramAlloc))
        printf("PSRAM: the graphics RAM could not be had\n");
    for (int i = 0; i < SOUND_SLOTS && Frens::isPsramEnabled(); i++)
        if (!(core1Events[i] = (cps_event_t *)psramAlloc(CPS_EVENTS_BYTES)))
            soundOnCore1 = false; // no PSRAM to spare: no game will start either
    openFlashPart();
    sortCarousel();
    // started again after copying a set's data into flash: that set at once
    const int restartSet = takeRestartStart();
    if (restartSet < 0)
        fromSplash = ArcadeUi::splash();
    probeSets();
    if (restartSet >= 0 && available[restartSet] >= 0)
        startSet(restartSet);
    else
        enterSets();

    paceFrame(true);
    lastFrameUs = Frens::time_us();
    while (true)
        processPerFrame();
}
