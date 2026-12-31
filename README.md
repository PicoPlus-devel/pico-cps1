# pico-cps1

**pico-cps1** is an emulator of Capcom's CP System arcade board (CPS1, 1988-1995) for RP2350-based microcontroller boards with PSRAM, with video and audio over HDMI. Besides HDMI, LCD screens are supported, starting with the [Fruit Jam Touch Deck](#fruit-jam-touch-deck). It runs 36 games of the board, from **Ghouls'n Ghosts** (Daimakaimura, 1988) to **Ganbare! Marine Kun** (2000), each in its MAME versions, the vertical shooters among them shown upright; see [Game data](#game-data). One binary holds all games: the board offers those found on the SD card in a carousel. It emulates the board: the 68000 main CPU at 10 or 12 MHz, the CPS-A and CPS-B custom chips with their three scrolling tile layers, 256 sprites in blocks of 16x16 tiles, the layer priorities and the palette with its brightness, and the sound board, a Z80 with a Yamaha YM2151 and an OKI MSM6295, or in the later games the QSound board, an encrypted Z80 with Capcom's QSound DSP and an EEPROM, as well as the EEPROM of Pang! 3 and the battery-backed timekeeper RAM of Ganbare! Marine Kun. The emulation is based on the cps1 driver of [MAME](https://www.mamedev.org/), the 68000 core [Musashi](https://github.com/kstenerud/Musashi), and MAME's Z80, YM2151, MSM6295 and QSound emulations.

It runs on the [Adafruit Fruit Jam](https://www.adafruit.com/product/6200), the [Pimoroni Pico Plus 2](https://shop.pimoroni.com/products/pimoroni-pico-plus-2?variant=42092668289107) with the Adafruit DVI breakout, the [Murmulator M2](https://murmulator.ru), the [Adafruit Feather RP2350 with HSTX Port](https://www.adafruit.com/product/6130) with PSRAM, the [Olimex RP2040-PICO-PC](https://www.olimex.com/Products/MicroPython/PICO/RP2040-PICO-PC/) with a Pimoroni Pico Plus 2, the [Pico Computer 3](https://github.com/UKTailwind/Pico-Computer-3), and the [PCB for the Waveshare RP2350-PiZero](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-waveshare-rp2350-pizero) with PSRAM; see [Supported hardware](#supported-hardware).

The Adafruit Fruit Jam can also be used with the [Fruit Jam Touch Deck 2.8"](https://www.adafruit.com/product/6562) display instead of a monitor; see [Fruit Jam Touch Deck](#fruit-jam-touch-deck).

It uses the same menu, display, audio and controller framework as this family of emulators:

- NES: [pico-infonesPlus](https://github.com/PicoPlus-devel/pico-infonesPlus)
- Super Nintendo: [pico-snesPlus](https://github.com/PicoPlus-devel/pico-snesPlus)
- Sega Master System / Game Gear: [pico-smsplus](https://github.com/PicoPlus-devel/pico-smsplus)
- Game Boy / Game Boy Color: [pico-peanutGB](https://github.com/PicoPlus-devel/pico-peanutGB)
- Sega Mega Drive / Genesis: [pico-genesisPlus](https://github.com/PicoPlus-devel/pico-genesisPlus)
- OutRun: [pico-outrun](https://github.com/PicoPlus-devel/pico-outrun)
- 1943 and 1943 Kai: [pico-1943](https://github.com/PicoPlus-devel/pico-1943)
- Salamander and Lifeforce: [pico-salamander](https://github.com/PicoPlus-devel/pico-salamander)
- Double Dragon and Double Dragon II: [pico-ddragon](https://github.com/PicoPlus-devel/pico-ddragon)
- Contra: [pico-contra](https://github.com/PicoPlus-devel/pico-contra)
- Rastan: [pico-rastan](https://github.com/PicoPlus-devel/pico-rastan)
- Teenage Mutant Ninja Turtles and M.I.A.: [pico-tmnt](https://github.com/PicoPlus-devel/pico-tmnt)
- Golden Axe, Altered Beast and other System 16 games: [pico-system16](https://github.com/PicoPlus-devel/pico-system16)
- RoboCop: [pico-robocop](https://github.com/PicoPlus-devel/pico-robocop)
- RoboCop 2: [pico-robocop2](https://github.com/PicoPlus-devel/pico-robocop2)
- Phoenix: [pico-phoenix](https://github.com/PicoPlus-devel/pico-phoenix)
- Moon Cresta: [pico-mooncresta](https://github.com/PicoPlus-devel/pico-mooncresta)
- Pac-Man, Galaga, 1942 and other games: [pico-galagino](https://github.com/PicoPlus-devel/pico-galagino)

**The ROM sets are not included and must be supplied by the user.** They are copyright Capcom and are not distributed with this project.

**updateAll can download the ROM sets.** updateAll, the ROM set installer included in every release as `updateAll.exe` (Windows; a Python version for Linux and macOS is available in pico-bootLoader), downloads the sets from a third-party database when they are not at hand and installs them on the SD card. The user remains responsible for holding the rights to the sets. See [Game data](#game-data).

The emulator can also be started from [pico-bootLoader](https://github.com/PicoPlus-devel/pico-bootLoader), where it appears in the Arcade category.

***

## Getting started

1. **Flash the emulator.** Download the `.uf2` for your board from the [Releases](https://github.com/PicoPlus-devel/pico-cps1/releases) page; the possible configurations are listed under [Supported hardware](#supported-hardware), with the file name for each board and a link to the wiring instructions. Hold BOOTSEL, connect the board over USB, and copy the `.uf2` onto the `RP2350` drive that appears.
2. **Prepare the SD card.** Format a microSD card as FAT32 (recommended) or exFAT. The board creates the folder `/roms/arcade` the first time it starts with the card inserted.
3. **Copy the ROM sets.** Copy each game's MAME zip into a folder of its own in `/roms/arcade`, named after the zip in capitals: `ffight.zip` into `/roms/arcade/FFIGHT`, `ghouls.zip` into `/roms/arcade/GHOULS`, and so on, with a card reader or through [USB drive mode](#usb-drive-mode). The ROM sets are not part of this project, and holding the rights to them is the user's responsibility; [Game data](#game-data) lists the games and folders, and describes which versions are accepted and how the files are recognised, and how `updateAll`, included in every release, installs the sets from a Windows computer.
4. **Play.** Insert the card and power on the board. When more than one game is on the card, a carousel shows them in alphabetical order, the title screen of each with its name and version to the right of it and the selected game in colour in the middle: **UP** and **DOWN** move one game, **LEFT** and **RIGHT** three, and **A** or **START** starts the selected one, and **SELECT** opens the settings menu. The bottom line shows the buttons with the names they have on the connected controller, such as O on a DualShock 4. With **Pictures in list** turned off in the settings menu, the carousel is a list of names only, 17 on the screen, and **LEFT** and **RIGHT** move ten games. The carousel opens at the game played last and waits until a game is chosen. When pico-bootLoader's attract mode starts the emulator, the carousel runs on to a randomly chosen game, which blinks and then starts; any button stops it. Loading a game takes a few seconds, shown on a screen with the game's name and a bar that fills as its files are read; the board then runs the game's own power-on test. Press **SELECT** to insert a coin and **START** to start a game. Quitting a game from the settings menu returns to the carousel.

***

## Screenshots

The [graphical menu](#graphical-menu) of the program:

<table>
  <tr>
    <td><img width="250" alt="The splash screen, with an arcade cabinet and the credits" src="docs/screenshots/menu-splash.png" /></td>
    <td><img width="250" alt="The game list, with the title screens of the games" src="docs/screenshots/menu-list.png" /></td>
    <td><img width="250" alt="The settings menu over a running game" src="docs/screenshots/menu-settings.png" /></td>
  </tr>
  <tr>
    <td align="center">Splash screen</td>
    <td align="center">Game list</td>
    <td align="center">Settings over the running game</td>
  </tr>
</table>

The games as the emulator draws them. The pictures were captured with the [host test harness](#host-test-harness), which runs the same emulation as the firmware, and are shown as the display shows them: the 384 x 224 picture stretched to 640 x 448, and the vertical games' upright 224 x 384 picture to 374 x 480. `tools/screenshots.sh` makes them again from your own ROM set.

<table>
  <tr>
    <td><img width="320" alt="Ghouls'n Ghosts: Arthur and the princess in the castle, in the introduction of the attract mode" src="docs/screenshots/ghouls-intro.png" /></td>
    <td><img width="320" alt="Ghouls'n Ghosts: the title screen" src="docs/screenshots/ghouls-title.png" /></td>
  </tr>
  <tr>
    <td><img width="320" alt="Ghouls'n Ghosts: Arthur in the graveyard of the first stage, a scythe-wielding reaper on the left" src="docs/screenshots/ghouls-graveyard.png" /></td>
    <td><img width="320" alt="Ghouls'n Ghosts: Arthur jumping between platforms with skulls in the first stage" src="docs/screenshots/ghouls-platforms.png" /></td>
  </tr>
</table>

<table>
  <tr>
    <td><img width="320" alt="Strider: Hiryu among the golden domes of the first stage" src="docs/screenshots/strider.png" /></td>
    <td><img width="320" alt="Forgotten Worlds: the soldier with his satellite under the stars and a moon" src="docs/screenshots/forgottn.png" /></td>
  </tr>
  <tr>
    <td><img width="320" alt="Dynasty Wars: the riders on the battlefield of the first stage" src="docs/screenshots/dynwar.png" /></td>
    <td><img width="320" alt="Willow: the forest of the first stage" src="docs/screenshots/willow.png" /></td>
  </tr>
  <tr>
    <td><img width="320" alt="U.N. Squadron: a fighter over the desert base of the first stage" src="docs/screenshots/unsquad.png" /></td>
    <td><img width="320" alt="Final Fight: Cody in the streets of Metro City" src="docs/screenshots/ffight.png" /></td>
  </tr>
  <tr>
    <td><img width="320" alt="Magic Sword: the hero on a castle bridge" src="docs/screenshots/msword.png" /></td>
    <td><img width="320" alt="Mega Twins: the twins among the trees of the first stage" src="docs/screenshots/mtwins.png" /></td>
  </tr>
  <tr>
    <td><img width="320" alt="Nemo: a train ride through the town in the clouds" src="docs/screenshots/nemo.png" /></td>
    <td><img width="320" alt="Carrier Air Wing: a squadron over the clouds" src="docs/screenshots/cawing.png" /></td>
  </tr>
  <tr>
    <td><img width="320" alt="Three Wonders: Midnight Wanderers, the first stage" src="docs/screenshots/3wonders.png" /></td>
    <td><img width="320" alt="The King of Dragons: the fighter in the forest of the first stage" src="docs/screenshots/kod.png" /></td>
  </tr>
  <tr>
    <td><img width="320" alt="Captain Commando: the first stage in the city" src="docs/screenshots/captcomm.png" /></td>
    <td><img width="320" alt="Knights of the Round: Arthur in the village of the first stage" src="docs/screenshots/knights.png" /></td>
  </tr>
</table>

<table>
  <tr>
    <td><img width="213" alt="Street Fighter II: Ryu against Dhalsim in India" src="docs/screenshots/sf2.png" /></td>
    <td><img width="213" alt="Street Fighter II': Champion Edition: E. Honda against Chun-Li in China" src="docs/screenshots/sf2ce.png" /></td>
    <td><img width="213" alt="Street Fighter II': Hyper Fighting: Ryu against Zangief in the USSR" src="docs/screenshots/sf2hf.png" /></td>
  </tr>
</table>

<table>
  <tr>
    <td><img width="320" alt="Mega Man: The Power Battle: Mega Man against Ice Man" src="docs/screenshots/megaman.png" /></td>
    <td><img width="320" alt="Street Fighter Zero: Ryu against Nash" src="docs/screenshots/sfzch.png" /></td>
  </tr>
</table>

<table>
  <tr>
    <td><img width="213" alt="Warriors of Fate: a warrior on horseback in the forest" src="docs/screenshots/wof.png" /></td>
    <td><img width="213" alt="Cadillacs and Dinosaurs: Hannah throws the poachers" src="docs/screenshots/dino.png" /></td>
    <td><img width="213" alt="The Punisher: a fight in the bar of the first stage" src="docs/screenshots/punisher.png" /></td>
  </tr>
  <tr>
    <td><img width="213" alt="Saturday Night Slam Masters: a match in the ring" src="docs/screenshots/slammast.png" /></td>
    <td><img width="213" alt="Muscle Bomber Duo: a tag team match" src="docs/screenshots/mbombrd.png" /></td>
    <td><img width="213" alt="Tenchi wo Kurau II: a general on horseback in the forest" src="docs/screenshots/wofch.png" /></td>
  </tr>
</table>

<table>
  <tr>
    <td><img width="213" alt="Quiz &amp; Dragons: a question with its four answers" src="docs/screenshots/qad.png" /></td>
    <td><img width="213" alt="Capcom World 2: a question on the game board" src="docs/screenshots/cworld2j.png" /></td>
    <td><img width="213" alt="Quiz Tonosama no Yabou 2: a question to the army of Oda Nobunaga" src="docs/screenshots/qtono2j.png" /></td>
  </tr>
  <tr>
    <td><img width="213" alt="Pokonyan! Balloon: balloons over the sea" src="docs/screenshots/pokonyan.png" /></td>
    <td><img width="213" alt="Gulun.Pa!: the puzzle in its space stage" src="docs/screenshots/gulunpa.png" /></td>
    <td><img width="213" alt="Pang! 3: the first stage, a lion over a sleeping figure in the desert" src="docs/screenshots/pang3.png" /></td>
  </tr>
  <tr>
    <td><img width="213" alt="Ganbare! Marine Kun: the submarine under the sea" src="docs/screenshots/ganbare.png" /></td>
  </tr>
</table>

<table>
  <tr>
    <td><img width="187" alt="1941: Counter Attack: the P-38 over the sea, upright" src="docs/screenshots/1941.png" /></td>
    <td><img width="187" alt="Mercs: the mercenary on the beach of the first stage, upright" src="docs/screenshots/mercs.png" /></td>
    <td><img width="187" alt="Varth: the fighter over the ruined city, upright" src="docs/screenshots/varth.png" /></td>
  </tr>
</table>

***

## Status and limitations

> [!NOTE]
> This is work in progress. The games run with sound on the Adafruit Fruit Jam; the other boards need more testing.

Worth knowing before you start:

- **PSRAM is required, 8 MB.** A game's data, between 2.9 and 7.4 MB, is built in PSRAM each time it starts, next to the board's 192 KB of graphics RAM. A board without PSRAM shows a screen that says so.
- **Eight games use the board's flash memory.** Their data does not fit PSRAM, so part of it is copied into flash, after the emulator itself, and read from there: the program of Street Fighter II': Champion Edition and Hyper Fighting, Cadillacs and Dinosaurs and The Punisher (1.5 MB), and the graphics of Mega Man: The Power Battle and Street Fighter Zero (8 MB), Saturday Night Slam Masters and Muscle Bomber Duo (6 MB). The copy is made when the game is started and the flash does not hold it yet, that is the first time and after another version or another game of the same kind was played. A program and a set of graphics are kept in separate places, so a game of the one kind does not replace the copy of a game of the other. The copy shows a progress screen and takes about 8 seconds for a program and 35 to 45 seconds for a set of graphics; then the board restarts and starts the game. The games with their program in flash need a board with at least 4 MB of flash, those with their graphics in flash one with 16 MB.
- **The picture is 384 x 224 pixels**, wider than the 320 x 240 picture of the other emulators of this family. It is stretched to the full width of the 640 x 480 HDMI output, every three pixels shown as five, and each line is shown twice, with a black border of 16 lines above and below. The menus keep the 320 x 240 picture.
- **The vertical games are shown upright.** 1941, Mercs and Varth were played on a monitor turned on its side; their picture is shown upright, 224 x 384 pixels, in the middle of the display: every three pixels across shown as five and the 384 rows scaled to the 480 lines, which keeps the shape of the arcade picture. *Tate mode* in the settings menu shows it for a monitor turned on its side instead: *Bottom left* for a monitor turned clockwise, *Bottom right* for one turned counterclockwise, both at the full size of the display.
- **The games run at 60 Hz**, the refresh rate of the HDMI output, one frame of the arcade board per frame of the display. The arcade board runs at 59.64 Hz, so the games run about 0.6% faster than in the arcade. The sound chips keep their pitch.
- **When a stage is set up, a few pictures can be left out.** A game that copies a stage's map into the graphics RAM over a few frames is drawn every other picture for about half a second, while the game and its sound keep running at full speed. Each picture is drawn behind the display's beam, so it is never shown half drawn.
- **The busiest parts of some games are drawn at half rate.** Drawn upright, the busiest stretches of 1941, Mercs and Varth can take longer than a frame, and so do the matches of Saturday Night Slam Masters and Muscle Bomber Duo; there every other picture is drawn, for some seconds at a time, while the game and its sound keep running at full speed. Capcom World 2 leaves out some pictures in the busiest scenes of its attract mode, also at full game speed. The heaviest scenes measured in the other games, such as the fights of Final Fight, Knights of the Round, Warriors of Fate, Cadillacs and Dinosaurs and The Punisher, keep 60 pictures a second.
- **The QSound board's sound CPU runs a frame behind the 68000.** It hears every write of the 68000 at its time, but the 68000 sees what the sound CPU writes back two frames late. The games only check there whether a sound command has been taken, so a sound can start up to two frames (33 ms) later than on the board; measured over scripted play, the pictures of all six games are the same as with the sound CPU in step.
- **Some games are silent in their attract mode** until the demonstration play, as on the arcade board, or by their *Demo sounds* switch.
- **Two players**, each with a controller. The King of Dragons and Knights of the Round can be set to three players by a DIP switch, Captain Commando to four; the third and fourth players have no controller. Ghouls'n Ghosts has a 4-way joystick, as on its cabinet: of a diagonal, the direction pressed last counts.
- **No save states, and high scores are not kept.** A high score survives until the board is reset or powered off.
- **The DIP switches start at MAME's defaults.** They can be changed in the settings menu; see [DIP switches](#dip-switches). The QSound games and Pang! 3 keep their settings in an EEPROM instead, and Ganbare! Marine Kun in battery-backed RAM; they change them in their own test menu, which the settings menu opens (see [DIP switches](#dip-switches)). Each game writes its default settings on its first start; with those, Warriors of Fate, Cadillacs and Dinosaurs, The Punisher and Tenchi wo Kurau II play their attract mode without sound.
- **The 68000 has a quarter more time a frame than on the board by default.** Busy scenes that slow down on the arcade board run at full speed; the settings menu can set the 68000 to the arcade's speed instead; see [DIP switches](#dip-switches). Capcom World 2 starts at the arcade's speed.
- Development and testing take place on the host test harness and on the Adafruit Fruit Jam. The other supported boards are built by the release workflow but need more testing.

***

## Game data

Thirty-six MAME sets are supported, each in the versions listed:

| Game | MAME set | SD card folder |
| --- | --- | --- |
| Ghouls'n Ghosts | `ghouls` (World), or its clones `ghoulsu` (USA), `daimakai` (Japan) and `daimakair` (Japan resale) | `/roms/arcade/GHOULS` |
| Strider | `strider` (USA), or its clones `striderua` (USA, alternate), `striderj` (Japan) and `striderjr` (Japan resale) | `/roms/arcade/STRIDER` |
| Forgotten Worlds | `forgottn` (World), or its clones `forgottnu` (USA), `lostwrld` (Japan) and `forgottnj` (Japan, Forgotten) | `/roms/arcade/FORGOTTN` |
| Dynasty Wars | `dynwar` (USA), or its clones `dynwarj` (Japan) and `dynwarjr` (Japan resale) | `/roms/arcade/DYNWAR` |
| Willow | `willow` (World), or its clones `willowu` (USA), `willowuo` (USA, old) and `willowj` (Japan) | `/roms/arcade/WILLOW` |
| U.N. Squadron | `unsquad` (USA), or its clones `area88` (Japan) and `area88r` (Japan resale) | `/roms/arcade/UNSQUAD` |
| Final Fight | `ffight` (World), or its clones `ffighta` (World, set 2), `ffightu` (USA), `ffightu1` (USA, set 2), `ffightj` (Japan) and `ffightj1` (Japan 900112) | `/roms/arcade/FFIGHT` |
| Magic Sword | `msword` (World), or its clones `mswordr1` (World, older), `mswordu` (USA) and `mswordj` (Japan) | `/roms/arcade/MSWORD` |
| Mega Twins | `mtwins` (World), or its clone `chikij` (Japan) | `/roms/arcade/MTWINS` |
| Nemo | `nemo` (World), or its clones `nemor1` (World, older) and `nemoj` (Japan) | `/roms/arcade/NEMO` |
| Carrier Air Wing | `cawing` (World), or its clones `cawingu` (USA) and `cawingj` (Japan) | `/roms/arcade/CAWING` |
| Three Wonders | `3wonders` (World), or its clones `3wondersu` (USA) and `wonder3` (Japan) | `/roms/arcade/3WONDERS` |
| The King of Dragons | `kod` (World), or its clones `kodu` (USA) and `kodj` (Japan) | `/roms/arcade/KOD` |
| Captain Commando | `captcomm` (World), or its clones `captcommr1` (World, older), `captcommu` (USA) and `captcommj` (Japan) | `/roms/arcade/CAPTCOMM` |
| Knights of the Round | `knights` (World), or its clones `knightsu` (USA) and `knightsj` (Japan) | `/roms/arcade/KNIGHTS` |
| 1941: Counter Attack | `1941` (World), or its clones `1941r1` (World, older), `1941u` (USA) and `1941j` (Japan) | `/roms/arcade/1941` |
| Mercs | `mercs` (World), or its clones `mercsu` (USA), `mercsur1` (USA, older) and `mercsj` (Senjou no Ookami II, Japan) | `/roms/arcade/MERCS` |
| Varth | `varth` (World), or its clones `varthr1` (World, older), `varthu` (USA), `varthj` (Japan) and `varthjr` (Japan resale) | `/roms/arcade/VARTH` |
| Street Fighter II: The World Warrior | `sf2` (World 910522), or its clones `sf2um` (USA 920312), `sf2ub` (USA 910214), `sf2j` (Japan 911210) and `sf2jl` (Japan 920312) | `/roms/arcade/SF2` |
| Street Fighter II': Champion Edition | `sf2ce` (World 920513), or its clones `sf2ceea` (World 920313), `sf2ceub` (USA 920513), `sf2ceuc` (USA 920803), `sf2cejb` (Japan 920513) and `sf2cejc` (Japan 920803) | `/roms/arcade/SF2CE` |
| Street Fighter II': Hyper Fighting | `sf2hf` (World 921209), or its clones `sf2hfu` (USA 921209) and `sf2hfj` (Street Fighter II' Turbo, Japan 921209) | `/roms/arcade/SF2HF` |
| Mega Man: The Power Battle | `megaman` (USA 951006), or its clones `megamana` (Asia 951006) and `rockmanj` (Rockman: The Power Battle, Japan 950922) | `/roms/arcade/MEGAMAN` |
| Street Fighter Zero | `sfzch` (CPS Changer, Japan 951020), or its clones `sfach` (Street Fighter Alpha: Warriors' Dreams, CPS Changer, USA 950727) and `sfzbch` (CPS Changer, Brazil 950727) | `/roms/arcade/SFZCH` |
| Warriors of Fate | `wof` (World 921031), or its clones `wofr1` (World 921002), `wofu` (USA 921031), `wofa` (Sangokushi II, Asia 921005) and `wofj` (Tenchi wo Kurau II, Japan 921031); and `qsound.zip` | `/roms/arcade/WOF` |
| Cadillacs and Dinosaurs | `dino` (World 930201), or its clones `dinou` (USA 930201), `dinoa` (Asia TW 930223) and `dinoj` (Cadillacs: Kyouryuu Shin Seiki, Japan 930201); and `qsound.zip` | `/roms/arcade/DINO` |
| The Punisher | `punisher` (World 930422), or its clones `punisheru` (USA 930422), `punisherh` (Hispanic 930422) and `punisherj` (Japan 930422); and `qsound.zip` | `/roms/arcade/PUNISHER` |
| Saturday Night Slam Masters | `slammast` (World 930713), or its clones `slammastu` (USA 930713) and `mbomberj` (Muscle Bomber: The Body Explosion, Japan 930713); and `qsound.zip` | `/roms/arcade/SLAMMAST` |
| Muscle Bomber Duo | `mbombrd` (Ultimate Team Battle, World 931206), or its clone `mbombrdj` (Heat Up Warriors, Japan 931206); and `qsound.zip` | `/roms/arcade/MBOMBRD` |
| Tenchi wo Kurau II | `wofch` (CPS Changer, Japan 921031); and `qsound.zip` | `/roms/arcade/WOFCH` |
| Quiz & Dragons | `qad` (Capcom Quiz Game, USA 920701), or its clone `qadjr` (Japan resale 940921) | `/roms/arcade/QAD` |
| Capcom World 2 | `cworld2j` (Adventure Quiz Capcom World 2, Japan 920611), or its clones `cworld2ja` (Japan 920611, no battery) and `cworld2jb` (Japan 920611, B-Board 91634B-2) | `/roms/arcade/CWORLD2J` |
| Quiz Tonosama no Yabou 2 | `qtono2j` (Zenkoku-ban, Japan 950123) | `/roms/arcade/QTONO2J` |
| Pokonyan! Balloon | `pokonyan` (Japan 940322) | `/roms/arcade/POKONYAN` |
| Gulun.Pa! | `gulunpa` (Japan 931220, prototype) | `/roms/arcade/GULUNPA` |
| Pang! 3 | `pang3` (Europe 950601), or its clones `pang3r1` (Europe 950511) and `pang3j` (Kaitou Tachi no Karei na Gogo, Japan 950511) | `/roms/arcade/PANG3` |
| Ganbare! Marine Kun | `ganbare` (Japan 2K0411) | `/roms/arcade/GANBARE` |

The first complete version of a game is used, in the order of the table. The versions differ in their program ROMs; some are laid out on other ROM boards, and the Japanese ones show their Japanese titles (Daimakaimura, Lost Worlds, Area 88, Chiki Chiki Boys, Wonder 3, Senjou no Ookami II, Rockman, Tenchi wo Kurau II, Cadillacs: Kyouryuu Shin Seiki, Muscle Bomber). The Japan resale versions, and all versions of Varth, Street Fighter II': Champion Edition and Hyper Fighting, Mega Man, Street Fighter Zero, the QSound games, the three quiz games and Pang! 3, run on a later board with a 12 MHz 68000. Street Fighter Zero and Tenchi wo Kurau II are the versions for the CPS Changer, Capcom's home system built on the CPS1 board; they have no coin slots, and a game is started with START. Pokonyan! Balloon is a game for young children and Ganbare! Marine Kun a medal game; the zip of Ganbare! Marine Kun also holds the contents of its battery-backed RAM, which it starts from. Gulun.Pa! is an unreleased prototype; one of its graphics ROMs is a bad dump, which is patched as MAME patches it, and MAME lists its graphics as imperfect.

The six QSound games also need `qsound.zip`, MAME's ROM of the QSound DSP (`dl-1425.bin`), in the game's folder next to its zip, or the file itself unzipped; without it the game is not listed. Bootlegs and hacks are not supported. MAME's merged zips take between 0.4 MB (`gulunpa.zip`) and 46 MB (`sf2ce.zip`, which also holds many bootlegs) on the card.

Copy the set to its folder in either form:

- **The zip as it is**: `ghouls.zip`. Merged, split and non-merged sets all work. In MAME's merged zip the clones are in subfolders of the archive; they are found there. A split clone set, such as `ghoulsu.zip`, needs its parent's zip, `ghouls.zip`, in the same folder.
- **The files, unzipped.** Subfolders named after the set or its clones (`ghouls`, `daimakai`, ...), which unzipping commonly produces, are searched as well.

Files are recognised by their size and CRC32, so a corrupt or different file is never loaded, and their names do not matter. Unzipped files under their MAME names, as updateAll installs them, are found faster: their CRC32 is checked when the game is started rather than when the board starts. The PALs of the sets are not needed.

**updateAll installs the sets.** `updateAll.exe`, a program for Windows 10 and 11, is included in every release of pico-cps1, among the files at the end of the release page. It runs on a computer with the SD card inserted: it takes each game's MAME zip from a folder of your choice, or downloads them when they are not there, and writes the sets, unzipped, into the game's folder, such as `/roms/arcade/GHOULS` for `ghouls.zip`. It installs the first version of each game, always MAME's parent set, such as Ghouls'n Ghosts (World), `ghouls`; for the QSound games it also takes or downloads `qsound.zip`. `ganbare.zip` is not in the download database: Ganbare! Marine Kun is installed only from a zip in the zip folder, and is otherwise reported as skipped. It is a single file and needs no installation. The program is not signed, so Windows may show "Windows protected your PC" the first time it is started; select **More info**, then **Run anyway**.

1. Start `updateAll.exe`. It selects a removable drive by itself; under **SD card**, check that it is the card, or choose another.
2. Under **Zip folder**, choose the folder with the MAME zips you already have, if any.
3. Under **Sets to install**, untick the sets that are not wanted. updateAll also installs the sets of other applications of this family, such as pico-galagino and pico-outrun; pico-cps1 needs only the sets of its 36 games, from **Ghouls'n Ghosts** to **Ganbare! Marine Kun**, or some of them. The **Status** column shows which sets are already complete on the card.
4. Select **Install**.

By default, zips that are not in the zip folder are downloaded from [ArcadeROMsDB_MiSTer](https://github.com/zakk4223/ArcadeROMsDB_MiSTer), a third-party database that is not part of this project. The user is responsible for holding the rights to the ROM sets, whether they are supplied as zips or downloaded. To use only your own zips, untick **Download missing files**.

updateAll is maintained in [pico-bootLoader](https://github.com/PicoPlus-devel/pico-bootLoader), whose SD-card archive carries it as well. The same installer is also available there as a Python script, `updateAll.py`, for Linux and macOS, and as a PowerShell script, `updateAll.ps1`. The [updateAll README](https://github.com/PicoPlus-devel/pico-bootLoader/blob/main/updateAll/README.md) describes all three and their options.

When no game is complete, the board shows a screen that says how to copy the sets and names the files a partly copied game lacks. **SELECT** opens the settings menu from that screen; its *USB drive mode* shows the SD card on a computer, so the ROM set can be copied to it without removing the card. After leaving the menu, the board restarts and looks for the set again.

***

## Supported hardware

An RP2350 board with 8 MB of PSRAM is required, and video must run over HSTX or go to the display of the [Fruit Jam Touch Deck](#fruit-jam-touch-deck). Only the eight hardware configurations below are built; the build stops with an error for RP2040 boards and for the configurations that use the bit-banged PicoDVI driver.

| HW_CONFIG | Hardware | Binary |
| --- | --- | --- |
| 2 | [Pimoroni Pico Plus 2](https://shop.pimoroni.com/products/pimoroni-pico-plus-2?variant=42092668289107) with the [Adafruit DVI Breakout](https://www.adafruit.com/product/4984) and a microSD breakout, on a breadboard or on the [PicoNES PCB](https://github.com/PicoPlus-devel/pico_shared/blob/main/PCB/README.md). A Raspberry Pi Pico 2 has no PSRAM and cannot run the games. | `picoCPS1_AdafruitDVISD_pico2_arm.uf2` |
| 8 | [Adafruit Fruit Jam](https://www.adafruit.com/product/6200) | `picoCPS1_AdafruitFruitJam_arm_piousb.uf2` |
| 13 | [Murmulator M2](https://murmulator.ru) | `picoCPS1_MurmulatorM2_arm.uf2` |
| 14 | [Adafruit Feather RP2350 with HSTX Port](https://www.adafruit.com/product/6130) with 8 MB PSRAM, TLV320DAC3100 I2S DAC and microSD breakout | `picoCPS1_AdafruitFeatherRP2350_TLV320DAC3100_arm_piousb.uf2` |
| 15 | [Olimex RP2040-PICO-PC](https://www.olimex.com/Products/MicroPython/PICO/RP2040-PICO-PC/) with a Pimoroni Pico Plus 2 | `picoCPS1_OlimexPicoPC_arm.uf2` |
| 17 | [Pico Computer 3](https://github.com/UKTailwind/Pico-Computer-3) | `picoCPS1_PicoComputer3_arm.uf2` |
| 18 | [PCB for the Waveshare RP2350-PiZero](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-waveshare-rp2350-pizero), with PSRAM fitted | `picoCPS1_WaveShareRP2350PiZeroLiuPCB_arm_piousb.uf2` |
| 19 | [Adafruit Fruit Jam](https://www.adafruit.com/product/6200) with the [Fruit Jam Touch Deck 2.8"](https://www.adafruit.com/product/6562) | `picoCPS1_AdafruitFruitJamTouchDeck_arm_piousb.uf2` |

Notes per configuration:

- **HW_CONFIG 8**: no additional hardware is required apart from one or two USB game controllers. Button 2 switches the NeoPixel VU meter on and off.
- **HW_CONFIG 14**: the Feather RP2350 is sold [with 8 MB PSRAM onboard](https://www.adafruit.com/product/6130) and [without PSRAM](https://www.adafruit.com/product/6000); only the variant with PSRAM, or one with an 8 MB PSRAM chip soldered on, runs the games.
- **HW_CONFIG 15**: a board with 8 MB of PSRAM is required, with its chip select on GPIO 8 or GPIO 47. A NES or SNES controller can be connected to the UEXT connector: clock on GPIO 5, latch on GPIO 9 and data on GPIO 20.
- **HW_CONFIG 17**: the Pico Computer 3 has 8 MB of PSRAM on the board. Up to two NES or SNES controllers and a Wii Classic controller connect to its I/O header H4; see [Pico Computer 3](https://github.com/PicoPlus-devel/pico-infonesPlus#pico-computer-3) in the pico-infonesPlus readme.
- **HW_CONFIG 18**: a PCB for the [Waveshare RP2350-PiZero](https://www.waveshare.com/rp2350-pizero.htm), designed by Liu Szuping ([szuping](https://github.com/szuping)). An 8 MB PSRAM chip has to be soldered onto the RP2350-PiZero; a board that combines it with a non-Winbond flash chip needs the [flash_config fix](https://github.com/PicoPlus-devel/pico-infonesPlus#psram-with-a-non-winbond-flash-chip) first. During play, some TVs and monitors lose the picture for a few seconds at a time, while others show it without interruption. This is a limitation of the RP2350-PiZero at 384 MHz. See [PCB with Waveshare RP2350-PiZero](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-waveshare-rp2350-pizero) in the pico-infonesPlus readme.
- **HW_CONFIG 19**: the Adafruit Fruit Jam with the [Fruit Jam Touch Deck 2.8"](https://www.adafruit.com/product/6562) display in place of a monitor; see [Fruit Jam Touch Deck](#fruit-jam-touch-deck).
- **Audio** is sent over HDMI by default. Configurations 8, 13, 14, 17 and 18 also have an I2S audio output, selected with *External Audio* in the settings menu; on the Fruit Jam, plugging in headphones selects it automatically. Configuration 2 has HDMI audio only. Configuration 15 plays the sound through HDMI and the board's audio jack at the same time. Configuration 19 has no HDMI output and always plays the sound through the speaker or the headphone jack of the Fruit Jam.

For wiring and assembly instructions, see the setup sections of the [pico-infonesPlus README](https://github.com/PicoPlus-devel/pico-infonesPlus#setup). Flashing works the same for every board: hold BOOTSEL while connecting the board over USB, then copy the `.uf2` file onto the USB drive that appears.

***

## Overclocking

All eight configurations run at **384 MHz at 1.35 V**, as pico-salamander and pico-outrun do. The clock is fixed, and the *Overclock* entry of the settings menu is not shown. The 68000 and the drawing run on the first core; the second core feeds the display, stretching each line to its width, and runs the sound board in between, a frame behind. When a frame takes longer than the display allows, pictures are left out (see [Status and limitations](#status-and-limitations)), so the game and its sound keep their speed.

Use this software at your own risk. I am not responsible in any way for damage to your board and/or connected peripherals caused by using this software or by incorrect wiring or voltages.

***

## Fruit Jam Touch Deck

<img src="docs/images/TouchDeck.jpg" width="400" alt="The Fruit Jam Touch Deck 2.8-inch display (Rev A) on a Fruit Jam">

The [Adafruit Fruit Jam Touch Deck 2.8"](https://www.adafruit.com/product/6562) is a 320 x 240 display that plugs onto the Fruit Jam and is used instead of a monitor. There is no HDMI output. Flash `picoCPS1_AdafruitFruitJamTouchDeck_arm_piousb.uf2` instead of the Fruit Jam binary.

- The 384 x 224 picture of the games is scaled to the 320 pixels across the display, as it is stretched across a monitor; a column of the display that falls between two columns of the picture shows a mix of both. The 224 lines are shown one to one, with black lines above and below. The menus are shown pixel for pixel.
- 1941, Mercs and Varth, with *Tate mode* off, are shown upright in the middle of the display, scaled to its height in the shape they have on a monitor. *Bottom left* and *Bottom right* show them as the horizontal games, for the Fruit Jam turned on its side; see [Status and limitations](#status-and-limitations).
- The settings menu does not offer the screen mode, the scanline type, *External Audio* or the overscan fix for the menus: the display has no scanlines and no overscan, and the sound always comes from the speaker or the headphone jack of the Fruit Jam.
- The touch screen and the buttons of the Touch Deck are not used.
- The USB-C port of the Fruit Jam appears on a computer as a serial port that carries the emulator's log messages, and in [USB drive mode](#usb-drive-mode) also as a drive.

***

## SD card setup

The SD card holds the ROM sets and the settings, and is required.

1. **The ROM sets.** Format the card as FAT32 (recommended) or exFAT and copy each set into its folder; see [Game data](#game-data). The folders are created automatically on first start.
2. **Settings.** Screen mode, audio output and the other options of the settings menu are stored in `/settings_ARC.dat` in the root of the card. The file is shared by all arcade games of this family. The DIP switches are kept in `/SAVES/CPS1/<folder>.DIP`, for example `/SAVES/CPS1/GHOULS.DIP`.

There are no save files: the games have no save states, and high scores are not written to the card.

***

### Graphical menu

<img src="docs/screenshots/menu.png" alt="The splash screen, the game list, the settings over a running game and the list with another game selected">

- The game list, the settings and the messages have the same look, with the colors selected with **Theme** in the settings menu: *Dark*, *Light* or *NES grey*. The settings open in a panel; during a game, the game remains visible around and through it.
- Changed settings are saved when the settings are closed, also when that is done with an entry such as *Reset Game*. **UNDO** takes back the changes made since the settings were opened, and **DEFAULT** restores the default values; SELECT goes to these two buttons. A change that restarts the board or the game asks for confirmation first.
- The monitor of the cabinet on the splash screen shows a title screen and a few seconds of the game, repeated for as long as the splash screen is shown.
- A short tune is played with the splash screen, and the line under the title ends in a firework on its last chord. The game list then opens as a circle from the firework. The tune starts 4 seconds after the video signal, because a monitor needs a few seconds before it shows a picture. Any button closes the splash screen and ends the tune. The tune can be turned off with **Startup tune** in the settings menu. The splash screen is not shown when the emulator is started from pico-bootLoader.
- With **Pictures in list** in the settings menu, opened from the game list, the title screens in the list are turned on or off. Without them more names fit on the screen.
- With **Button clicks** in the settings menu, a short click is heard when a button is pressed in the game list or the settings. It is off by default.
- **System info** in the settings menu shows the version, the board the program was built for, a QR code that links to this repository, and the available space and size of the SD card, the flash memory, the internal SRAM and PSRAM.

***

## USB drive mode

The SD card can be handed to a computer as an ordinary USB mass storage device, so the ROM sets can be copied onto it without moving the card to a card reader.

Open the settings menu (**SELECT** in the carousel, **SELECT + START** during a game), select **USB drive mode**, and connect the board's USB port to a computer. The card is unmounted and appears on the computer as a removable drive. Copy or delete files, then eject the drive on the computer: the card is remounted and the game resumes.

**B** also leaves the screen. If no computer has claimed the drive within twenty seconds, it closes by itself. The entry is also available on the screen that reports missing game data; after leaving the menu from that screen, the board restarts and looks for the sets again.

On the Fruit Jam with the [Touch Deck](#fruit-jam-touch-deck) (HW_CONFIG 19), the USB-C port is also the serial port for log messages. Entering and leaving USB drive mode disconnects and reconnects the port for about a second, as the drive is added to it and removed again.

***

## Controllers

| Controller | What works |
| --- | --- |
| USB gamepad (XInput, DualShock 4 / DualSense, generic HID, 8BitDo) | Everything. The *Button Layout* setting chooses the buttons; see [In-game controls](#in-game-controls). |
| USB keyboard | Everything: the arrow keys move, **Z** is button 1, **X** or **C** button 2, **V** button 3 in the games with three and button 1 in the others, **Q** or **W** button 3, **S** is Start and **A** is Coin. In the menus, Enter selects and Esc goes back. |
| SNES controller on the GPIO port | Everything. |
| NES controller (USB or GPIO port) | The games with one or two buttons: **B** is button 1 and **A** button 2. The third button and the games with more buttons (the Street Fighter games, the quiz games) need a controller with more buttons. |
| Wii Classic / SNES-Classic-mini pad (I2C port) | Everything, with the same button labels as the SNES controller. Player 1 only. |

The first USB controller or keyboard, the controller on the first GPIO port and the Wii Classic controller are combined into player 1; the second USB controller and the controller on the second GPIO port into player 2.

***

## In-game controls

The games use a joystick and two buttons for each player: button 1 is the attack or fire button, button 2 jumps or, in the shooting games, fires the special weapon (in Dynasty Wars the two buttons attack to the left and to the right).

On a NES controller, **B** is button 1 and **A** button 2. On a controller with four face buttons (SNES, Xbox, PlayStation, Wii Classic), the *Button Layout* setting in the settings menu chooses the buttons, as in pico-infonesPlus. **NES**, the default, uses them as a NES controller: the bottom button is button 1, the right one button 2 and the left one button 3. **SNES** uses them as Super Ghouls'n Ghosts does on the SNES: the left button is button 1, the bottom one button 2 and the right one button 3. In the games with two buttons, the third face button is button 1 as well; the top face button is always button 2. All arcade games share the setting. The Street Fighter games, the quiz games and Forgotten Worlds read the buttons by position, whatever the setting (see below).

| Action | NES controller | Button Layout SNES | Button Layout NES | Keyboard |
| --- | --- | --- | --- | --- |
| Button 1 (attack, fire) | B | Y | B | Z |
| Button 2 (jump, special weapon) | A | B or X | A or X | X or C |
| Button 3 (Mega Man, Slam Masters, Pokonyan); button 1 in the other games | - | A | Y | V |

The two layout columns name the buttons as on a SNES controller. On an Xbox pad, SNES Y, B, A and X are X, A, B and Y; on a PlayStation pad they are Square, Cross, Circle and Triangle.

| Action | SNES / Wii Classic | Xbox pad | PlayStation pad | Keyboard |
| --- | --- | --- | --- | --- |
| Move | D-pad | D-pad | D-pad | Arrow keys |
| 1 player start | Start | Menu | Options | S |
| 2 player start | Start on the second controller | Menu on the second controller | Options on the second controller | - |
| Insert a coin | Select (on release) | View | Share | A |
| Frame rate display on/off | Start + A | Menu + B | Options + Circle | S + X |
| Settings menu | Select + Start | View + Menu | Share + Options | A + S |

**The Street Fighter II games and Street Fighter Zero** have six buttons, three punches and three kicks. They are laid out by position as on the SNES version: the punches on the left and top face buttons and the left shoulder button, the kicks on the bottom and right face buttons and the right shoulder button. A Mega Drive pad with six buttons has the punches on its upper row (X, Y, Z) and the kicks on its lower row (A, B, C).

| Street Fighter | SNES / Wii Classic | Xbox pad | PlayStation pad | Mega Drive 6-button | Keyboard |
| --- | --- | --- | --- | --- | --- |
| Jab punch | Y | X | Square | X | V |
| Strong punch | X | Y | Triangle | Y | C |
| Fierce punch | L | LB | L1 or L2 | Z | Q |
| Short kick | B | A | Cross | A | Z |
| Forward kick | A | B | Circle | B | X |
| Roundhouse kick | R | RB | R1 or R2 | C | W |

**Mega Man: The Power Battle** has a third button, which changes Mega Man's weapon: the third face button of the table above, the shoulder buttons (L or R, LB or RB, L1/L2 or R1/R2), C on a Mega Drive pad, V, Q or W on the keyboard. Buttons 1 and 2 shoot and jump.

**Saturday Night Slam Masters** and **Muscle Bomber Duo** have three buttons: button 1 attacks and button 2 jumps, as in the other games, and the third button is the third face button of the table above, the shoulder buttons (L or R, LB or RB, L1/L2 or R1/R2), C on a Mega Drive pad, V, Q or W on the keyboard.

**The quiz games** (Quiz & Dragons, Capcom World 2, Quiz Tonosama no Yabou 2) have four answer buttons and no joystick. They are the four face buttons, clockwise from the left:

| Quiz games | SNES / Wii Classic | Xbox pad | PlayStation pad | Mega Drive pad | Keyboard |
| --- | --- | --- | --- | --- | --- |
| Answer 1 | Y | X | Square | A | V |
| Answer 2 | X | Y | Triangle | B | C |
| Answer 3 | A | B | Circle | C | X |
| Answer 4 | B | A | Cross | X | Z |

**Pang! 3** has one button, which fires the harpoon: any face button. **Pokonyan! Balloon** has three buttons; the third is on the same buttons as in Mega Man. **Ganbare! Marine Kun** is played with left and right and two buttons.

**Forgotten Worlds** has a rotary dial on its joystick that turns the soldier's aim, and one fire button. On a controller the left face button (Y) turns the aim counterclockwise and the right one (A) clockwise, while held; the bottom and top face buttons (B, X) fire. This is the layout of the Mega Drive version, where the outer buttons turn and the middle one fires. On the keyboard, V turns counterclockwise and X clockwise; Z and C fire. The game fires while the button is held, so rapid fire does not apply.

A coin is inserted when SELECT is released, and only when no other button was pressed while it was held, so opening the settings menu does not insert a coin. Each controller's SELECT feeds its own coin slot. While START is held, A switches the frame rate display (in the top left corner of the picture) on or off. Button 1 has a rapid fire setting, *Rapid Fire on B*, named after the NES controller's button.

**SELECT + START** opens the settings menu while the game keeps its state; in the carousel, **SELECT** alone does. With more than one game on the card, *Quit game* returns to the carousel of games. For the vertical games it also offers *Tate mode* (see [Status and limitations](#status-and-limitations)). The menu also offers the screen mode (with or without scanlines) and the scanline type, the frame rate display, audio on/off, the button layout, rapid fire on B, the external audio output on boards that have one, the volume of the speaker or audio jack on the Fruit Jam, the Feather RP2350 with the TLV320DAC3100 and the Olimex RP2040-PICO-PC (a short tune plays while it is selected), the NeoPixel VU meter on the Fruit Jam, *Reset Game*, the controller test screen, [USB drive mode](#usb-drive-mode), BOOTSEL mode, the [theme, startup tune and button clicks](#graphical-menu) of the menu, *System info*, the overscan fix for the menus and the [DIP switches](#dip-switches) of the game. When started from pico-bootLoader, it also offers *Return to boot loader*. Changes are saved when the menu is closed, see [Graphical menu](#graphical-menu).

### DIP switches

While a game is running, the settings menu also lists its DIP switches, under a heading of their own, as MAME describes them for that version: typically the coinage, the difficulty, the lives, the bonus lives, the demo sounds and the continues, and the game's own switches. Ghouls'n Ghosts, for example, offers:

| Setting | Choices |
| --- | --- |
| Coin A, Coin B | 4 coins 1 credit, 3 coins 1 credit, 2 coins 1 credit, 1 coin 1 credit, up to 1 coin 6 credits |
| Cabinet | Upright with one control panel (the players take turns on it), or with two |
| Difficulty | 1 (easiest) to 8 (hardest); MAME's default is 2 |
| Bonus life | 10K, 30K and every 30K; 20K, 50K and every 70K; 30K, 60K and every 70K; 40K, 70K and every 80K |
| Lives | 3, 4, 5, 6 (USA version: 2, 3, 4, 5) |
| Starting level | Japan resale version only, in place of the lives: the level and half of it, with 3 to 6 lives |
| Demo sounds | Off, On |
| Continues | No, Yes |

Under the same heading, every game also has the row **68000 speed**. *Fast*, the default, gives the 68000 a quarter more time a frame than the board gives it, so that the busiest scenes keep their full speed; *Arcade* gives it the board's time, as MAME does, and those scenes slow down as on the board. Measured with scripted play, Arcade slows Ghouls'n Ghosts down noticeably (about 5% of its frames), and Carrier Air Wing, Willow and Street Fighter II a little; the other games are as good as unchanged. Capcom World 2 starts at *Arcade*: its wait loop does work on every turn, so *Fast* only costs time. The QSound games and Pang! 3 have no DIP switches. Their settings are in the game's EEPROM, and the row **Test menu** opens the game's own test menu: set it to *Open* and close the settings, and the game shows its test menu, as with the test switch of the arcade cabinet. Its settings are under *SYSTEM CONFIGURATION* (Warriors of Fate) or its game's equivalent: the joystick chooses, button 1 selects, and *EXIT* restarts the game. The EEPROM is kept per version in `/SAVES/CPS1/<version>.EEP` on the SD card, written two seconds after the game changes it.

Ganbare! Marine Kun keeps its settings and bookkeeping in battery-backed RAM, in `/SAVES/CPS1/ganbare.NV` on the SD card, written when the settings menu opens. Its DIP switches offer the payout rate and the demo sounds; it is set to credit mode, in which won medals become credits, as the medal hopper of its cabinet is not emulated. Its test menu, also opened by the row **Test menu**, is worked with the switches of the cabinet: up or down on the d-pad is the service switch, which moves to the next item, and START the hopper switch, which selects; most tests are left with both at once, and the test menu with the row **Test menu** again. In play, up or down inserts a service credit, as the service switch does.

A changed switch or speed restarts the game; the menu asks for confirmation first. **DEFAULT** selects MAME's defaults and *Fast*. The choices are kept per version of the game, in a file per game in `/SAVES/CPS1` on the SD card. The flipped picture of a cocktail table, the freeze switch, the test mode of the other games, the switches for the coin, medal and prize mechanisms of Pokonyan! Balloon and Ganbare! Marine Kun, and the switches MAME lists as unused or unknown are not offered.

***

## Building from source

Requirements: the Raspberry Pi Pico SDK (`PICO_SDK_PATH`), Pico-PIO-USB (`PICO_PIO_USB_PATH`) for the configurations that use it, the `arm-none-eabi` toolchain and `picotool`.

```sh
git clone --recursive https://github.com/PicoPlus-devel/pico-cps1.git
cd pico-cps1
./bld.sh -c 8 -2        # one configuration: HW_CONFIG 8 (Fruit Jam)
./bld.sh -b -c 8 -2     # the same, built for pico-bootLoader (releases_bl/)
./buildAll.sh           # every supported configuration (releases/)
./bld.sh -h             # all options
```

Every configuration must be built with `-2` (RP2350). `EXTRA_CMAKE_ARGS=-DCPS_FRAME_STATS=1` prints over the serial console, every five seconds, the frame rate, the pictures drawn, the time a frame takes per part (the 68000, the sound board and its chips, drawing per layer), the time left before the display needs the next frame and the HDMI audio queue. The printout itself holds the first core for about two frames, which is seen as a dip of the frame rate and heard as a short gap in the sound every five seconds; the normal build has none. For timing on the board, `-DCPS_FORCE_SET=FFIGHT` starts that game (by its folder name) after ten seconds in the carousel, whatever was played last, so that runs from power-on can be compared window for window; `-DCPS_NO_FETCH=ON` draws from the graphics in PSRAM instead of fetching each band's graphics into SRAM first; `-DCPS_ARENA_SIZE=N` sets the SRAM kept for the 68000 program's most used pages (24 KB).

The graphics a band of 16 rows needs are copied from PSRAM into SRAM by the DMA through the XIP streaming FIFO while the band's tiles are drawn (`cps1/cps_fetch.c`). Read through the XIP bus directly, each word would hold the DMA's read port for the QSPI transfer, and the HSTX video's DMA, which needs a word every 79 ns, would fall behind. The DMA's access to the XIP control registers, off by default, is turned on for this.

The 384-pixel picture needs the framebuffer of pico_shared's HSTX driver to be that wide: `CMakeLists.txt` sets `HSTX_MAX_FRAME_WIDTH=384` and `HSTX_FRAMEBUFFER_BYTES`, and the driver stretches each line to the display (`stretch35_line` in `pico_shared/drivers/pico_hdmi/hstx.c`); the vertical games' upright 224 x 384 picture is set up with `hstx_setFrameSizeStretched`, which stretches it the same way and scales its rows to the display's 480 lines.

Generated files are checked in, so the build does not need Python. `cps1/cps_gen.h` holds the games' table, their files, the hardware of each version, their DIP switches and the B-boards' gfx mappers, and `cps1/cps_games.h` the games' names; `tools/mkcps1.py` generates both from MAME's `cps1.cpp` and `cps1_v.cpp` and the list of games and versions in `tools/cps1_games.py` (the DIP switches through `tools/cps1_inputs.py`, from MAME's input ports). `cps1/musashi/m68kops.c` holds Musashi's 68000 opcode handlers with the dispatch tables of `tools/m68k_dispatch.py` in place of the jump table Musashi builds at run time; the script also marks the handlers the games run most (`cps1/musashi/hot_handlers.txt`, from the host harness's `--profile` of each game) for placement in SRAM. `cps1/z80_ops.h`, the Z80's instruction loop, comes from `cps1/z80.lst` through `tools/z80gen.py`:

```sh
tools/mkcps1.py /path/to/cps1-mame cps1
cd /path/to/Musashi && gcc -o m68kmake m68kmake.c && ./m68kmake . m68k_in.c && cd -
tools/m68k_dispatch.py /path/to/Musashi/m68kops.c cps1/musashi --hot cps1/musashi/hot_handlers.txt
tools/z80gen.py cps1/z80.lst cps1/z80_ops.h
```

The folder given to `tools/mkcps1.py` holds MAME's `src/mame/capcom/cps1.cpp` and `cps1_v.cpp` and a file `MAME_COMMIT` with the commit they were taken from.

The built-in screensaver image (`DefaultSS444.c`, `DefaultSS555.c`) is made from the title screen by `tools/mkdefaultss.py`, the screenshots of this README by `tools/screenshots.sh`, and the menu artwork of pico-bootLoader by `tools/mkartwork.py` from the frames of `tools/capture_footage.sh`; all take the pictures from your own ROM set through the host harness. The pictures of the game carousel (`carousel_art.c`) are made from each game's title screen by `tools/carousel_frames.sh` with pico_shared's `tools/mkcarousel.py`, also from your own ROM set. The picture of the splash screen (`splash_picture.h`) is made from `assets/SplashPicture.png` with pico_shared's `tools/mkpicture8.py`; its cabinet shows the picture of Street Fighter II from the carousel. The moving picture on the cabinet's monitor is made by the same tool from frames of Street Fighter II': Hyper Fighting, captured with the host harness. `tools/mkupdateall.py` writes the sets into pico-bootLoader's `updateAll/updateAll.json` from `tools/cps1_games.py` and `cps1/cps_gen.h`.

### Host test harness

The emulated board in `cps1/` is plain C without Pico dependencies, and also builds for Linux. `hosttest/build.sh` builds `hosttest/cps_host`, which runs a game on a PC, writes frames as PPM (`hosttest/ppm2png.py --board` converts them as the display shows them) and the sound as WAV, profiles the 68000 (`--profile`), plays the sound commands one by one (`--sndcmds`) with a choice of sound chips (`--sndmask`), draws a vertical game upright or turned as the board does (`--view`), or plays it live in a window with SDL2 (`--live`). Run it without arguments for its usage; the options are described at the top of `hosttest/cps_host.c`.

```sh
hosttest/build.sh
./hosttest/cps_host ~/roms/arcade ghouls 3000 200 out --coin 1100 --start 1200 --play 1300 --wav out/ghouls.wav
./hosttest/cps_host ~/roms/arcade ghouls --live
```

***

## Credits and licence

- pico-cps1, and the [pico_shared](https://github.com/PicoPlus-devel/pico_shared) framework it is built on: [Frank Hoedemakers](https://github.com/fhoedemakers), who also maintains the sister projects listed at the top of this README.
- cps1 driver: the MAME project, by Paul Leaman. Z80 CPU core: Juergen Buchmueller. MSM6295: Mirko Buffoni and Aaron Giles. QSound DSP (HLE): superctr and Valley Bell. Kabuki decryption: Nicola Salmoria. Serial EEPROM: Aaron Giles. Timekeeper: Aaron Giles and smf. These parts are under the BSD-3-Clause licence.
- YM2151 emulation: MAME's `ym2151.cpp` (MAME 0.229), by Jarek Burczynski and Ernesto Corvi, by way of pico-system16 and pico-salamander; GPL-2.0-or-later.
- 68000 CPU core: Musashi, by Karl Stenerud; MIT licence. By way of pico-robocop2, pico-robocop, pico-system16, pico-tmnt, pico-rastan and pico-salamander.
- See [cps1/LICENSE](cps1/LICENSE) for which file comes from where.
- The menu, HDMI driver, PSRAM allocator, SD card and controller code in pico_shared are shared with the sister projects. HSTX video driver and I2S audio: [@fliperama86](https://github.com/fliperama86) and [@frenskefrens](https://github.com/fhoedemakers). (S)NES and Wii controller support: [@PaintYourDragon](https://github.com/PaintYourDragon) and [Adafruit](https://www.adafruit.com). Olimex RP2040-PICO-PC support: [DnCraptor](https://github.com/DnCraptor). Pico Computer 3 support: [javavi](https://github.com/javavi).
- The ROM loader, the drawing in bands, the sound board on the second core and the host harness follow pico-robocop2, pico-robocop, pico-system16, pico-tmnt, pico-rastan, pico-contra, pico-ddragon, pico-salamander, pico-1943 and pico-galagino.
- miniz (inflate and CRC32): Rich Geldreich and others; see the licence text in [third_party/miniz/miniz.c](third_party/miniz/miniz.c).
- updateAll, the ROM set installer included in the releases as `updateAll.exe`: [pico-bootLoader](https://github.com/PicoPlus-devel/pico-bootLoader/tree/main/updateAll), under the GNU General Public License v3.0, built with miniz and cJSON (MIT licence). Its source is in that repository.

### Use of AI

The emulation core (the board's memory map, the CPS-A and CPS-B, the video, the sound board and the graphics decoding), the stretched picture of the HSTX driver, the board glue and the host harness were developed by Frank Hoedemakers with the help of [Anthropic Claude](https://www.anthropic.com/claude) (Opus 5.5).

### Licence

The project is distributed under the GNU General Public License v3.0; see [LICENSE](LICENSE).

The games are copyright Capcom Co., Ltd. and their licensors. CPS and CP System are trademarks of their rights holders. This project is not affiliated with its rights holders or with the MAME project.
