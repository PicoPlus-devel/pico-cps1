#!/usr/bin/env bash
# Takes the pictures tools/mkartwork.py lays out from your own ROM set (the
# set is not part of this project, so neither are pictures of the game):
#
#   tools/capture_footage.sh <romroot> <outdir>
#
# <romroot> holds the folders GHOULS, STRIDER, KOD, FFIGHT, SF2HF and
# CAPTCOMM as on the SD card. The host harness plays each game's attract mode, then the game
# with the input of tools/screenshots.sh; each picture is a 384x224 PPM. The
# frames were chosen with each game's first version; another version may
# show something else at the same frame. To change a part of the artwork,
# copy another frame over its name.
#
# From pico-robocop2's tools/capture_footage.sh.
set -euo pipefail
cd "$(dirname "$0")/.."

[ $# -eq 2 ] || { sed -n 2,13p "$0"; exit 1; }
roms=$1
out=$2
mkdir -p "$out"

[ -x hosttest/cps_host ] || hosttest/build.sh
run() { # <set> <frames> <name> [options]: every 200th frame to <out>/<name>
  local set=$1 frames=$2 name=$3
  shift 3
  mkdir -p "$out/$name"
  ./hosttest/cps_host "$roms" "$set" "$frames" 200 "$out/$name" "$@" > /dev/null 2>&1
}
run ghouls 3301 ghouls_attract
run strider 401 strider_attract
run kod 1201 kod_attract
run ghouls 1801 ghouls_play --coin 1100 --start 1200 --play 1300
run ffight 3201 ffight_play --coin 2400 --start 2500 --play 2600
run strider 3201 strider_play --coin 2400 --start 2500 --play 2600
run captcomm 3201 captcomm_play --coin 2400 --start 2500 --play 2600
# frame 3300 itself: Ryu's flying kick (a fighter picked at the select screen)
mkdir -p "$out/sf2hf_play"
./hosttest/cps_host "$roms" sf2hf 3301 3300 "$out/sf2hf_play" --coin 2400 --start 2500 --keys 2700:10 --play 2800 \
  > /dev/null 2>&1
run kod 3601 kod_play --coin 2400 --start 2500 --play 2600

grab() { cp "$out/$1" "$out/$2.ppm"; echo "$1 -> $out/$2.ppm"; }
grab ghouls_attract/frame_03200.ppm title1 # theme 0 badge: the Ghouls'n Ghosts logo
grab strider_attract/frame_00400.ppm title2 # theme 0 badge: the Strider logo
grab kod_attract/frame_01200.ppm title3    # theme 0 badge: The King of Dragons logo
# theme 1: a grid of six games, left to right, top to bottom
grab ffight_play/frame_03200.ppm grid1     # Final Fight, Cody in the street
grab ghouls_play/frame_01800.ppm grid2     # Ghouls'n Ghosts, Arthur in the graveyard
grab strider_play/frame_03200.ppm grid3    # Strider among the domes
grab captcomm_play/frame_03200.ppm grid4   # Captain Commando in the city
grab sf2hf_play/frame_03300.ppm grid5      # Street Fighter II': Hyper Fighting, Ryu's kick at Zangief
grab kod_play/frame_03600.ppm grid6        # The King of Dragons, the forest
