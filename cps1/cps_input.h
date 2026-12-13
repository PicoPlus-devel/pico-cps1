/*
 * The controllers onto the cabinet, shared by the board (main.cpp) and the
 * host harness, so that both behave the same.
 *
 * The games with up to three buttons read the face buttons by role
 * (cps_pads_roles()), named here as a pad with four face buttons has them in
 * the SNES button layout, as Super Ghouls'n Ghosts has them on the SNES:
 *
 *   d-pad        joystick (8-way, or 4-way for the games that have one)
 *   Y            button 1 (Ghouls'n Ghosts: attack)
 *   B            button 2 (jump); in a game with one button (Pang! 3),
 *                button 1
 *   A            button 3 in the games that play it (CPS_CTRL_3B: Mega Man,
 *                the weapon); else button 1, as Y
 *   X            as B
 *   L, R         button 3 in those games, as a Mega Drive pad's C and Z
 *
 * A pad with two face buttons (NES), a Mega Drive pad or a keyboard plays Y
 * on its B and B on its A, so that B attacks and A jumps; so does a pad with
 * four in the NES button layout (the Button Layout setting, NES by default),
 * which plays A on its Y.
 *
 * The other games read the pad's own buttons, by position:
 *   Forgotten Worlds, which has a rotary dial and one button: Y turns the
 *   aim counterclockwise, A clockwise, B or X fires (as the Mega Drive
 *   version has them: the left and right buttons turn, the middle one
 *   fires); rapid fire does not apply, the game fires while held.
 *   Street Fighter II, six buttons by position: the jab, strong and fierce
 *   punches on Y, X and L, the short, forward and roundhouse kicks on B, A
 *   and R, as the SNES version has them; on a Mega Drive pad with six
 *   buttons the punches on X, Y and Z, the kicks on A, B and C.
 *   The quiz games, four answer buttons: Y, X, A and B (clockwise from
 *   the left); on a Mega Drive pad A, B, C and X.
 *   Ganbare! Marine Kun: up and down press the service switch, which moves
 *   through the game's own test menu (START confirms there).
 * And in every game:
 *   SELECT       coin, when released, unless another button was pressed
 *                while it was held (SELECT + START opens the settings menu)
 *   START        1 player start; START on the second controller: 2 players
 *   START + A    shows or hides the frame rate; while START is held, the
 *                face buttons do not play
 *
 * The second controller plays player 2; its SELECT inserts a coin in the
 * second slot, the same way. Rapid fire, when set (Rapid Fire on B, named for
 * a NES pad), applies to Y in the games with up to three buttons: 4 frames
 * pressed, 4 released.
 */
#ifndef CPS_INPUT_H
#define CPS_INPUT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pad buttons: those of io::GamePadState mapped by the board, the host's
 * keyboard (host_sdl.h uses the same bits). */
#define CPS_PAD_A 0x001
#define CPS_PAD_B 0x002
#define CPS_PAD_X 0x004
#define CPS_PAD_Y 0x008
#define CPS_PAD_SELECT 0x010
#define CPS_PAD_START 0x020
#define CPS_PAD_UP 0x040
#define CPS_PAD_DOWN 0x080
#define CPS_PAD_LEFT 0x100
#define CPS_PAD_RIGHT 0x200
#define CPS_PAD_COIN 0x400   /* a coin key of its own (host: 5) */
#define CPS_PAD_START2 0x800 /* a 2 player start key (host: 2) */
#define CPS_PAD_L 0x1000
#define CPS_PAD_R 0x2000
#define CPS_PAD_C 0x4000 /* a Mega Drive pad's */
#define CPS_PAD_Z 0x8000
/* Not a button: the pad's face buttons are a diamond of four (SNES,
 * PlayStation, Xbox), not the Mega Drive's two rows of three. */
#define CPS_PAD_DIAMOND 0x10000

typedef struct
{
    uint32_t prev, prev2;
    int select_used, select2_used;
    int coin, coin2;
    int wait_release;
    uint32_t frame;
    uint32_t dir_prev[2]; /* the 4-way joysticks: last frame's directions */
} cps_pads_t;

/* Clears the state; buttons held now count only once
 * released (after the settings menu, which returns with buttons still down). */
void cps_pads_reset(cps_pads_t *s);

/* A pad's buttons by role (see above): as they are for a pad with four face
 * buttons in the SNES button layout (snes_layout), else B plays Y, A plays B
 * and Y plays A. The other bits stay as they are. */
uint32_t cps_pads_roles(uint32_t pad, int snes_layout);

/* One frame: the two controllers to CPS_IN_* bits, for a game with `buttons`
 * buttons and the controls `controls` (CPS_CTRL_*). p1 and p2 are the pads'
 * own buttons (coin, start, the menu, the games that read them by position),
 * with CPS_PAD_DIAMOND; g1 and g2 the same by role (cps_pads_roles(), for
 * each pad), which the games with up to three buttons play. *settings is set
 * when SELECT + START was pressed, *fps when START + A was. */
uint32_t cps_pads_map(cps_pads_t *s, uint32_t p1, uint32_t p2, uint32_t g1, uint32_t g2, int buttons, int controls,
                      int rapid, int *settings, int *fps);

#ifdef __cplusplus
}
#endif

#endif
