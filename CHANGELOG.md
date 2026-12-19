# pico-cps1

**v0.2** shortens the startup with unzipped ROM sets, adds support for the Adafruit Fruit Jam Touch Deck, a *Button Layout* setting and fast scrolling in the game list, extends the volume setting to more boards, lets USB controllers recover by themselves when they briefly stop responding, and fixes copying a game into flash on boards other than the Fruit Jam.

An emulator of Capcom's CPS1 arcade board, for RP2350 boards with HDMI output. Besides HDMI, LCD screens are supported, starting with the Fruit Jam Touch Deck. It runs 36 CPS1 games, from Ghouls'n Ghosts to Ganbare! Marine Kun, the QSound games and the quiz games among them.

# General Info

[Binaries for each configuration are at the end of this page](#downloads___).

[See the readme for the supported boards, the game data and the controls](https://github.com/PicoPlus-devel/pico-cps1#readme)

> [!IMPORTANT]
> An **RP2350** board with HSTX video output **and 8 MB of PSRAM** is required: the Adafruit Fruit Jam, a Pimoroni Pico Plus 2, the Murmulator M2, the Adafruit Feather RP2350 with HSTX port and PSRAM, the Olimex RP2040-PICO-PC with a Pico Plus 2, the Pico Computer 3 or the PCB for the Waveshare RP2350-PiZero. The original RP2040 (Pico 1) and boards without PSRAM, such as the Raspberry Pi Pico 2, are not supported.

# Changelog

## v0.2

- **Faster startup.** With unzipped ROM sets on the SD card, as updateAll installs them, it could take minutes before the list of games appeared. The files are no longer read in full at startup.
- **Copying a game into flash.** On boards other than the Fruit Jam, such as a Pimoroni Pico Plus 2, copying a game into flash could stop the board once the copy passed the first 4 MB of flash. This is fixed.
- **Adafruit Fruit Jam Touch Deck.** The games now run on an Adafruit Fruit Jam with the [Fruit Jam Touch Deck 2.8"](https://www.adafruit.com/product/6562) display instead of a monitor, with sound from the speaker or the headphone jack of the Fruit Jam. *Tate mode* works with the Fruit Jam turned on its side. See [Fruit Jam Touch Deck](https://github.com/PicoPlus-devel/pico-cps1#fruit-jam-touch-deck) in the readme.
- **USB controllers.** A USB controller that briefly stopped responding stayed unresponsive until it was plugged in again. It now recovers by itself.
- **Button layout.** A NES controller now uses B for button 1 (attack) and A for button 2 (jump). Controllers with four face buttons follow the new *Button Layout* setting, as in pico-infonesPlus. NES, the default, uses the bottom button for button 1, the right one for button 2 and the left one for button 3. SNES uses Y, B and A, as Super Ghouls'n Ghosts on the SNES (Mega Man: shoot, jump and change weapon). The Street Fighter games, the quiz games and Forgotten Worlds keep their layout. Rapid fire follows button 1 and is now called *Rapid Fire on B*.
- **Game list.** Holding UP or DOWN for 1.5 seconds scrolls fast through the games until the button is released; LEFT and RIGHT do the same three games at a time. The game played last no longer starts by itself after ten seconds: the list waits until you choose a game.
- **Volume.** *Fruit Jam Volume Control* in the settings menu is now called *Volume* and also sets the level of the Feather RP2350 with the TLV320DAC3100 and the audio jack of the Olimex RP2040-PICO-PC. A short tune plays while it is selected, so you can hear the level.

## v0.1

- First release, with 36 games from MAME's ROM sets, each in its main versions, with music and sound effects: *Ghouls'n Ghosts*, *Strider*, *Forgotten Worlds*, *Dynasty Wars*, *Willow*, *U.N. Squadron*, *Final Fight*, *Magic Sword*, *Mega Twins*, *Nemo*, *Carrier Air Wing*, *Three Wonders*, *The King of Dragons*, *Captain Commando*, *Knights of the Round*, *1941: Counter Attack*, *Mercs*, *Varth*, *Street Fighter II: The World Warrior*, *Street Fighter II': Champion Edition*, *Street Fighter II': Hyper Fighting*, *Mega Man: The Power Battle*, *Street Fighter Zero* (CPS Changer), and the QSound games *Warriors of Fate*, *Cadillacs and Dinosaurs*, *The Punisher*, *Saturday Night Slam Masters*, *Muscle Bomber Duo* and *Tenchi wo Kurau II* (CPS Changer), the quiz games *Quiz & Dragons*, *Capcom World 2* and *Quiz Tonosama no Yabou 2*, and *Pokonyan! Balloon*, *Gulun.Pa!* (prototype), *Pang! 3* and *Ganbare! Marine Kun*. The QSound games also need MAME's `qsound.zip` next to their zip.
- One binary for all games: the games found on the SD card are shown in a carousel with the title screen of each game, and the game played last starts after ten seconds. In pico-bootLoader's attract mode the carousel runs on to the game that is about to start.
- The full 384-pixel-wide picture of the arcade board, stretched to the width of the screen.
- The vertical games (*1941*, *Mercs*, *Varth*) are shown upright. *Tate mode* in the settings menu shows them for a monitor turned on its side.
- Two players, each with a controller. Button 1 is the left or right face button, button 2 the bottom or top one. In *Forgotten Worlds* the left and right face buttons turn the aim and the others fire. The Street Fighter games have six buttons, laid out as on the SNES (punches on Y, X and L, kicks on B, A and R), or on the two rows of a Mega Drive pad with six buttons. In *Mega Man* the shoulder buttons change the weapon. The quiz games have four answer buttons, the four face buttons clockwise from the left.
- Eight games are too large for PSRAM alone (*Street Fighter II': Champion Edition* and *Hyper Fighting*, *Mega Man*, *Street Fighter Zero*, *Cadillacs and Dinosaurs*, *The Punisher*, *Saturday Night Slam Masters* and *Muscle Bomber Duo*): part of their data is copied into the board's flash memory when the game is started for the first time, which takes about 8 seconds, or 35 to 45 seconds for the games that copy their graphics, after which the board restarts. Those that copy their graphics need a board with 16 MB of flash.
- When a stage is set up, and in the busiest parts of the vertical games, every other picture can be drawn, so the game and its sound keep their full speed.
- The DIP switches of each game can be changed in the settings menu. Saving a change restarts the game.
- The settings menu also sets the 68000's speed per game: *Fast* (the default; *Arcade* for *Capcom World 2*) keeps the busiest scenes at full speed, *Arcade* lets them slow down as on the arcade board.
- The settings of the QSound games, *Pang! 3* and *Ganbare! Marine Kun* are changed in their own test menu, which the settings menu opens; they are saved on the SD card.
- The carousel lists the games in alphabetical order, and a loading screen with a progress bar shows while a game loads.
- The games also run from [pico-bootLoader](https://github.com/PicoPlus-devel/pico-bootLoader), including its attract mode.

<a name="downloads___"></a>
## Downloads by configuration

The ROM set installer for Windows: [updateAll.exe](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/updateAll.exe)

Binaries for each configuration are listed below. Only RP2350-based boards with HSTX video output and PSRAM are supported.

Wiring and assembly are the same as for the NES emulator; see the [pico-infonesPlus documentation](https://github.com/PicoPlus-devel/pico-infonesPlus#setup) for the RP2350 boards listed below.

### Standalone boards

| Board | Binary |
|:--|:--|
| Adafruit Fruit Jam | [picoCPS1_AdafruitFruitJam_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_AdafruitFruitJam_arm_piousb.uf2) |
| Adafruit Fruit Jam with the Fruit Jam Touch Deck | [picoCPS1_AdafruitFruitJamTouchDeck_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_AdafruitFruitJamTouchDeck_arm_piousb.uf2) |
| Adafruit Feather RP2350 with TLV320DAC3100 | [picoCPS1_AdafruitFeatherRP2350_TLV320DAC3100_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_AdafruitFeatherRP2350_TLV320DAC3100_arm_piousb.uf2) |

### Breadboard

| Board | Binary |
|:--|:--|
| Pimoroni Pico Plus 2 (a Raspberry Pi Pico 2 has no PSRAM) | [picoCPS1_AdafruitDVISD_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_AdafruitDVISD_pico2_arm.uf2) |

### PicoNES PCB (PCB required)

| Board | Binary |
|:--|:--|
| Pimoroni Pico Plus 2 (a Raspberry Pi Pico 2 has no PSRAM) | [picoCPS1_AdafruitDVISD_pico2_arm.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_AdafruitDVISD_pico2_arm.uf2) |

PCB: [pico_nesPCB_v2.6.zip](https://github.com/PicoPlus-devel/pico-infonesPlus/releases/latest/download/pico_nesPCB_v2.6.zip). [Readme](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-raspberry-pi-pico-or-pico-2-and-pimoroni-pico-plus-2)

3D-printed case: [thingiverse.com/thing:6689537](https://www.thingiverse.com/thing:6689537). When the board is fitted on male headers, use the latest top cover; the older covers assume a Pico soldered flat and leave no room for the USB cable.

### Murmulator M2

| Board | Binary |
|:--|:--|
| Murmulator M2 | [picoCPS1_MurmulatorM2_arm.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_MurmulatorM2_arm.uf2) |

### Olimex RP2040-PICO-PC

| Board | Binary |
|:--|:--|
| Olimex RP2040-PICO-PC with a Pimoroni Pico Plus 2 | [picoCPS1_OlimexPicoPC_arm.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_OlimexPicoPC_arm.uf2) |

### Pico Computer 3

For more info about the Pico Computer 3 see https://github.com/UKTailwind/Pico-Computer-3

| Board | Binary |
|:--|:--|
| Pico Computer 3 (PC3) | [picoCPS1_PicoComputer3_arm.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_PicoComputer3_arm.uf2) |

### PCB Waveshare RP2350-PiZero

For more info about this PCB, designed by Liu Szuping, see [PCB with Waveshare RP2350-PiZero](https://github.com/PicoPlus-devel/pico-infonesPlus#pcb-with-waveshare-rp2350-pizero). The PCB design is not yet available.

| Board | Binary |
|:--|:--|
| Waveshare RP2350-PiZero (*) | [picoCPS1_WaveShareRP2350PiZeroLiuPCB_arm_piousb.uf2](https://github.com/PicoPlus-devel/pico-cps1/releases/latest/download/picoCPS1_WaveShareRP2350PiZeroLiuPCB_arm_piousb.uf2) |

This binary is only for the RP2350-PiZero on this PCB.

(*) If you fitted this board with PSRAM and it has a non-Winbond flash chip, apply the [flash_config fix](https://github.com/PicoPlus-devel/pico-infonesPlus#psram-with-a-non-winbond-flash-chip) before flashing the emulator.
