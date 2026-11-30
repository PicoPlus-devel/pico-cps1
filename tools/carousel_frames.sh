#!/usr/bin/env bash
# Makes carousel_art.c and carousel_art.h, the pictures of the set menu (the
# game carousel), from your own ROM sets (the sets are not part of this
# project, so neither are pictures of the games):
#
#   tools/carousel_frames.sh <romroot> <outdir>
#
# <romroot> holds the games' folders (GHOULS, STRIDER, ...) as on the SD
# card. The host harness runs each game's attract mode to its title screen,
# the frame tools/carousel.txt names, into <outdir>/<game>/; then
# pico_shared/tools/mkcarousel.py scales them to the carousel's pictures. The
# frames were chosen with each set's default version; another version may
# show something else at the same frame.
set -euo pipefail
cd "$(dirname "$0")/.."

[ $# -eq 2 ] || { sed -n 2,13p "$0"; exit 1; }
roms=$1
out=$2

[ -x hosttest/cps_host ] || hosttest/build.sh

# shot <set> <frame> [harness options]: that frame into $out/<set>
shot() {
    local set=$1 frame=$2
    shift 2
    mkdir -p "$out/$set"
    ./hosttest/cps_host "$roms" "$set" "$((frame + 1))" "$frame" "$out/$set" "$@" > /dev/null 2>&1
    echo "$set frame $frame"
}
shot ghouls 3200
shot strider 400
shot forgottn 750
shot dynwar 1150
shot willow 3350
shot unsquad 450
shot ffight 5100 # after the story of the introduction
shot msword 800
shot mtwins 950
shot nemo 1350
shot cawing 1600
shot 3wonders 1550 # the game select screen: the three games
shot kod 1200
shot captcomm 1250
shot knights 1500
shot 1941 1300 --view upright
shot mercs 5800 --view upright
shot varth 1250 --view upright
shot sf2 2000
shot sf2ce 2000
shot sf2hf 2000
shot megaman 2200
shot sfzch 2000
shot wof 800
shot dino 500
shot punisher 4000 # after the story of the introduction
shot slammast 900
shot mbombrd 1000
shot wofch 700
shot qad 4100 # after the story of the introduction
shot cworld2j 4600
shot qtono2j 3200
shot pokonyan 1500
shot gulunpa 400
shot pang3 1000
shot ganbare 1500

python3 pico_shared/tools/mkcarousel.py tools/carousel.txt "$out" .
