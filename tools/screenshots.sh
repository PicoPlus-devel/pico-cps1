#!/usr/bin/env bash
# Makes the screenshots of the README (docs/screenshots/*.png) from your own
# ROM set with the host harness:
#
#   hosttest/build.sh
#   tools/screenshots.sh <romroot>      # the folder with GHOULS, STRIDER, ...
#
# Ghouls'n Ghosts: the intro and the title of the attract mode, then the game
# played with scripted input (a coin, start, then mostly right, attacking and
# jumping). The other games: one picture of the same scripted play (a coin
# at frame 2400, start at 2500, play from 2600). The 384x224 picture as the
# display shows it, 640x448 (hosttest/ppm2png.py --board); the vertical games'
# upright view, 224x384, as 374x480. The frames were chosen with each game's
# first version (cps1/cps_gen.h).
#
# From pico-robocop2's tools/screenshots.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
ROMROOT=${1:?usage: tools/screenshots.sh <romroot>}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
mkdir -p docs/screenshots
./hosttest/cps_host "$ROMROOT" ghouls 3301 60 "$OUT/attract" > /dev/null 2>&1
./hosttest/cps_host "$ROMROOT" ghouls 2881 60 "$OUT/play" --coin 1100 --start 1200 --play 1300 > /dev/null 2>&1
shot() { # <run> <frame> <name>
  local f
  f=$(printf '%s/%s/frame_%05d' "$OUT" "$1" "$2")
  python3 hosttest/ppm2png.py --board "$f.ppm" > /dev/null
  mv "$f.png" "docs/screenshots/$3.png"
}
shot attract 1500 ghouls-intro
shot attract 3300 ghouls-title
shot play 1800 ghouls-graveyard
shot play 2400 ghouls-platforms
# <set> <frame>: a picture of each other game's play
for gf in strider:3200 forgottn:3200 dynwar:3000 willow:3400 unsquad:3600 ffight:3200 msword:3400 \
          mtwins:3400 nemo:3600 cawing:3600 3wonders:3600 kod:3600 captcomm:3200 knights:3800; do
  g=${gf%%:*}
  f=${gf##*:}
  ./hosttest/cps_host "$ROMROOT" "$g" $((f + 1)) 200 "$OUT/$g" --coin 2400 --start 2500 --play 2600 > /dev/null 2>&1
  shot "$g" "$f" "$g"
done
# the Street Fighter II games: a fighter picked (button 1) at the select
# screen, in Champion Edition the next one to the right (E. Honda)
for gf in sf2:3300 sf2ce:3300 sf2hf:3300; do
  g=${gf%%:*}
  f=${gf##*:}
  pick=()
  [ "$g" = sf2ce ] && pick=(--keys 2680:1)
  ./hosttest/cps_host "$ROMROOT" "$g" $((f + 1)) 150 "$OUT/$g" --coin 2400 --start 2500 "${pick[@]}" --keys 2700:10 \
    --play 2800 > /dev/null 2>&1
  shot "$g" "$f" "$g"
done
# Mega Man in the stage of the whale; Street Fighter Zero, a CPS Changer game,
# has no coins: started, a fighter picked (button 1)
./hosttest/cps_host "$ROMROOT" megaman 3726 25 "$OUT/megaman" --coin 1500 --start 1600 --keys 1700:10 --play 1800 \
  > /dev/null 2>&1
shot megaman 3725 megaman
./hosttest/cps_host "$ROMROOT" sfzch 3501 100 "$OUT/sfzch" --start 1500 --keys 1600:10 --play 1700 > /dev/null 2>&1
shot sfzch 3500 sfzch
# the QSound games: Tenchi wo Kurau II, a CPS Changer game, has no coins
for gf in wof:3400 dino:3000 punisher:3200 slammast:3000 mbombrd:3100 wofch:3500; do
  g=${gf%%:*}
  f=${gf##*:}
  coin=(--coin 2400)
  [ "$g" = wofch ] && coin=()
  ./hosttest/cps_host "$ROMROOT" "$g" $((f + 1)) 100 "$OUT/$g" "${coin[@]}" --start 2500 --play 2600 > /dev/null 2>&1
  shot "$g" "$f" "$g"
done
# the quiz games at a question, Pokonyan!, Gulun.Pa!, Pang! 3 and Ganbare!
# Marine Kun in play
for gf in qad:3300 cworld2j:3300 qtono2j:3300 pokonyan:3300 gulunpa:3300 pang3:3300 ganbare:2400; do
  g=${gf%%:*}
  f=${gf##*:}
  ./hosttest/cps_host "$ROMROOT" "$g" $((f + 1)) 100 "$OUT/$g" --coin 2000 --start 2100 --play 2200 > /dev/null 2>&1
  shot "$g" "$f" "$g"
done
# the vertical games, upright
for gf in 1941:3300 mercs:2850 varth:3000; do
  g=${gf%%:*}
  f=${gf##*:}
  ./hosttest/cps_host "$ROMROOT" "$g" $((f + 1)) 150 "$OUT/$g" --coin 2400 --start 2500 --play 2600 --view upright \
    > /dev/null 2>&1
  shot "$g" "$f" "$g"
done
ls -l docs/screenshots
