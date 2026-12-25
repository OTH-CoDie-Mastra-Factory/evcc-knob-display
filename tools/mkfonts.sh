#!/bin/sh
# Generates the LVGL fonts in src/fonts/ from Montserrat (SIL Open Font License, see
# tools/Montserrat-OFL.txt). Sizes follow andig/evcc-knob's 240 px design: x2 for the
# 480 px 2.1" board, x1.5 for the 360 px 1.8" board. Needs node (npx) and curl.
#   sh tools/mkfonts.sh
set -e
cd "$(dirname "$0")/.."
T="${TMPDIR:-/tmp}/montserrat-ttf"; mkdir -p "$T"
for w in Medium SemiBold Bold; do
  [ -s "$T/$w.ttf" ] || curl -fsSL -o "$T/$w.ttf" \
    "https://raw.githubusercontent.com/JulietaUla/Montserrat/master/fonts/ttf/Montserrat-$w.ttf"
done
# printable ASCII plus degree, middle dot and German umlauts / sharp s
TEXT="0x20-0x7E,0xB0,0xB7,0xC4,0xD6,0xDC,0xDF,0xE4,0xF6,0xFC"
NUM="0123456789.:-+% "
export T TEXT NUM
# name weight size
{
  for s in 16 22; do echo "font_med_$s Medium $s text"; done
  for s in 20 22 26 30; do echo "font_semibold_$s SemiBold $s text"; done
  for s in 45 60; do echo "font_bold_$s Bold $s text"; done
  for s in 54 72 78 90 96 104 120 138; do echo "font_num_$s Bold $s num"; done
} | xargs -n 4 -P 6 sh -c '
  if [ "$4" = text ]; then set -- "$1" "$2" "$3" --range "$TEXT"; else set -- "$1" "$2" "$3" --symbols "$NUM"; fi
  npx -y lv_font_conv@1.5.3 --no-compress --bpp 4 --size "$3" --font "$T/$2.ttf" "$4" "$5" \
    --format lvgl --lv-include lvgl.h --lv-font-name "$1" -o "src/fonts/$1.c"' sh
echo "fonts written to src/fonts/"
