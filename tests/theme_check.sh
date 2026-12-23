#!/bin/bash
# Controllo dei temi (usa il binario Mac e una scheda finta): Auto col sistema chiaro = Chiaro; Auto col sistema scuro = Scuro;
# Cartone e' diverso sia dal Chiaro sia dallo Scuro. Uso: tests/theme_check.sh   (dalla radice del repo o da qualunque cartella)
set -e
cd "$(dirname "$0")/.."
BIN="${FILES_BIN:-build/files-ui-mac}"; export FILES_FONTS="${FILES_FONTS:?set FILES_FONTS to a folder with title.ttf and menu.ttf (Lexend)}"
B="$(mktemp -d "${TMPDIR:-/tmp}/files-theme-XXXXXX")"
python3 tests/make_fixture.py "$B/SD" > /dev/null
shotb() { env FILES_TEST=1 FILES_ROOT="$B/SD" FILES_START="$B/SD" FILES_SHOT="$B/$1.bmp" FILES_CFG="$B/c" R36S_ACCENT="190,242,60" "${@:2}" "$BIN" "$B" > /dev/null; }
shotb auto_light R36S_THEME_DEFAULT=2; shotb light R36S_THEME_DEFAULT=2 FILES_THEME=1
shotb auto_dark R36S_THEME_DEFAULT=1; shotb dark R36S_THEME_DEFAULT=1 FILES_THEME=2
shotb cart R36S_THEME_DEFAULT=2 FILES_THEME=3; shotb cart_dark R36S_THEME_DEFAULT=1 FILES_THEME=3
ok=1
cmp -s "$B/auto_light.bmp" "$B/light.bmp" || { echo "FALLITO: Auto (chiaro) != Chiaro"; ok=0; }
cmp -s "$B/auto_dark.bmp" "$B/dark.bmp" || { echo "FALLITO: Auto (scuro) != Scuro"; ok=0; }
cmp -s "$B/light.bmp" "$B/cart.bmp" && { echo "FALLITO: Cartone uguale a Chiaro"; ok=0; }
cmp -s "$B/dark.bmp" "$B/cart_dark.bmp" && { echo "FALLITO: Cartone uguale a Scuro"; ok=0; }
cmp -s "$B/cart.bmp" "$B/cart_dark.bmp" || { echo "FALLITO: Cartone cambia col sistema"; ok=0; }
[ $ok = 1 ] && echo "temi: 5 controlli ok"; echo "(cartella di prova $B: toglila a mano)"; [ $ok = 1 ]
