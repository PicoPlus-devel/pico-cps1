// The splash screen of the graphical menu
#include "menu_gfx.h"
#if FRENS_GFX_MENU
#include "splash_picture.h"
#include "repo_code.h"

void splashPage(MenuGfx::Splash &page)
{
    static const MenuGfx::Credit credits[] = {
        {"Based on", "MAME, P. Leaman"},
        {nullptr, "M. Buffoni, A. Giles"},
        {"68000, Z80", "K. Stenerud, J. Buchmueller"},
        {"YM2151, QSound", "J. Burczynski, E. Corvi"},
        {nullptr, "superctr, Valley Bell"},
        {"Pico port", "@frenskefrens"},
        {"HDMI driver", "fliperama86"},
        {"NES/WII controllers", "@PaintYourDragon"},
        {nullptr, "@adafruit"},
    };
    page.picture = &splashPicture;
    page.clip = &splashPictureClip;
    page.title = "Pico-CPS1";
    page.subtitle = "Capcom CPS1 arcade games";
    page.credits = credits;
    page.creditCount = sizeof(credits) / sizeof(credits[0]);
    page.link = "github.com/PicoPlus-devel/pico-cps1";
    page.repo = &repoCode;
}
#endif
