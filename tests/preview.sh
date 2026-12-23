#!/bin/bash
# Anteprime di Files sul Mac: PNG in preview/ (cartella non tracciata). Ogni scena parte da una "scheda" finta nuova
# (tests/make_fixture.py) in una cartella temporanea: i file veri del Mac non si toccano mai.
# Compilazione (Mac): gcc -std=gnu11 -O1 -Wall -Wextra -Iui $(pkg-config --cflags sdl2 SDL2_ttf SDL2_image) \
#   -o build/files-ui-mac ui/files_ui.c $(pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lm
# Uso: tests/preview.sh [scena ...]   (senza argomenti: tutte). Variabili: FILES_BIN, FILES_FONTS, TMPDIR.
set -e
cd "$(dirname "$0")/.."
BIN="${FILES_BIN:-build/files-ui-mac}"
export FILES_FONTS="${FILES_FONTS:?set FILES_FONTS to a folder with title.ttf and menu.ttf (Lexend)}"
OUT=preview/files
mkdir -p "$OUT"
BASE="$(mktemp -d "${TMPDIR:-/tmp}/files-preview-XXXXXX")"
case "$BASE" in */files-preview-*) ;; *) echo "cartella temporanea inattesa"; exit 1 ;; esac
export FILES_ZIPHELPER="$PWD/zmanager/zip_helper.py"   # l'aiutante ZIP
export R36S_ACCENT="190,242,60" R36S_THEME_DEFAULT=2

shot() {   # nome tasti [VAR=valore ...]
  local name="$1" keys="$2"; shift 2
  local sd="$BASE/$name/SD"
  mkdir -p "$BASE/$name"; cp zmanager/icon.png "$BASE/$name/icon.png"   # la pagina Informazioni mostra l'icona dell'app
  python3 tests/make_fixture.py "$sd" "$BASE/$name/SD2" "$BASE/$name/BOOT"
  if [ -n "${CFG_TEXT:-}" ]; then printf '%b' "${CFG_TEXT//@SD@/$(cd "$sd" && pwd -P)}" > "$BASE/$name/files.cfg"; fi   # scorciatoie gia' salvate
  env FILES_TEST=1 FILES_ROOT="$sd" FILES_ROOT2="$BASE/$name/SD2" FILES_BOOT="$BASE/$name/BOOT" FILES_START="$sd" FILES_SHOT="$BASE/$name/shot.bmp" FILES_KEYS="$keys" FILES_CFG="$BASE/$name/files.cfg" "$@" "$BIN" "$BASE/$name"
  sips -s format png "$BASE/$name/shot.bmp" --out "$OUT/$name.png" > /dev/null
  echo "$OUT/$name.png"
}

S="${*:-all}"
run() { [[ "$S" == all || " $S " == *" $1 "* ]]; }

run 01-list-light       && shot 01-list-light "down,down"
run 02-select-cartone     && shot 02-select-cartone "y,y,down,y,down,down" FILES_THEME=3
run 03-menu-cartone       && shot 03-menu-cartone "y,y,x,down,down,down" FILES_THEME=3
run 04-delete-cartone     && shot 04-delete-cartone "pick:notes.txt,y,pick:changelog.md,y,x,down,down,down,down,a" FILES_THEME=3
run 05-progress-copy      && shot 05-progress-copy "pick:Saves,a,pick:game-save.bin,x,down,a,b,pick:Docs,a,x,down,down,down,a" FILES_SHOT_PCT=45
run 06-error-protected    && shot 06-error-protected "pick:ZyperOS,x,down,down,down,a,right,a"
run 07-list-light         && shot 07-list-light "down,down,y,y" FILES_THEME=1
run 08-list-dark          && shot 08-list-dark "down,down,y,y" FILES_THEME=2
run 09-list-dark-accent   && shot 09-list-dark-accent "down,down" FILES_THEME=2 R36S_ACCENT="116,176,255"
run 10-list-cartone-blue  && shot 10-list-cartone-blue "down,down" FILES_THEME=3 R36S_ACCENT="116,176,255"
run 11-list-it            && shot 11-list-it "down,down,y,y" FILES_LANG=it
run 12-menu-it            && shot 12-menu-it "pick:notes.txt,x" FILES_LANG=it
run 13-delete-it          && shot 13-delete-it "pick:notes.txt,y,pick:changelog.md,y,x,down,down,down,down,a" FILES_THEME=3 FILES_LANG=it
run 14-keyboard-newdir    && shot 14-keyboard-newdir "x,down,down,down,down,down,down,a,type:Foto_nuove"
run 15-keyboard-rename    && shot 15-keyboard-rename "pick:notes.txt,x,down,down,down,down,down,down,down,a"
run 16-readonly-zyperos   && shot 16-readonly-zyperos "pick:ZyperOS,a"
run 17-settings           && shot 17-settings "start,down"
run 18-folder-docs        && shot 18-folder-docs "pick:Docs,a"
run 19-paste-replace      && shot 19-paste-replace "pick:Saves,a,pick:slot 1.sav,x,down,a,b,pick:Docs,a,x,down,down,down,a,x,down,down,down,a"
CFG_TEXT='trash=0\n' run 20-progress-delete-it && CFG_TEXT='trash=0\n' shot 20-progress-delete-it "pick:Roms,y,x,down,down,down,down,a,right,a" FILES_SHOT_PCT=60 FILES_LANG=it
run 21-root-light       && shot 21-root-light "" FILES_START=
run 22-root-dark          && shot 22-root-dark "down" FILES_START= FILES_THEME=2
run 23-root-it            && shot 23-root-it "down,down" FILES_START= FILES_LANG=it
run 24-boot-readonly      && shot 24-boot-readonly "down,down,a,down" FILES_START=
run 25-sd2-folder         && shot 25-sd2-folder "down,a" FILES_START=
run 26-exit-hint          && shot 26-exit-hint "bhint" FILES_START=
run 27-exit-bar           && shot 27-exit-bar "bhold:1200" FILES_START=
run 28-exit-bar-dark-it   && shot 28-exit-bar-dark-it "bhold:1800" FILES_START= FILES_THEME=2 FILES_LANG=it
run 29-viewer-light     && shot 29-viewer-light "pick:Docs,a,pick:Toolbox report.txt,a,down,down,down"
run 30-viewer-dark        && shot 30-viewer-dark "pick:Docs,a,pick:Toolbox report.txt,a,pgdn" FILES_THEME=2
run 31-viewer-it          && shot 31-viewer-it "pick:Docs,a,pick:Toolbox report.txt,a,down,down" FILES_LANG=it
run 32-viewer-huge        && shot 32-viewer-huge "pick:Docs,a,pick:huge.log,a,pgdn,pgdn,pgdn"
run 33-viewer-binary      && shot 33-viewer-binary "pick:Roms,a,pick:gba,a,pick:Advance Wars.gba,a,a"
run 34-menu-view          && shot 34-menu-view "pick:Docs,a,pick:Toolbox report.txt,x"
run 35-boot-locked        && shot 35-boot-locked "down,down,a" FILES_START=
run 36-boot-unlock-hint   && shot 36-boot-unlock-hint "down,down,a,uhint" FILES_START=
run 37-boot-unlock-bar    && shot 37-boot-unlock-bar "down,down,a,ubar:1800" FILES_START=
run 38-boot-unlock-warn   && shot 38-boot-unlock-warn "down,down,a,unlock" FILES_START=
run 39-boot-writable      && shot 39-boot-writable "down,down,a,rw:170" FILES_START=
run 40-boot-menu          && shot 40-boot-menu "down,down,a,rw:170,pick:config.txt,x" FILES_START=
run 41-boot-delete-warn   && shot 41-boot-delete-warn "down,down,a,rw:95,pick:config.txt,x,down,down,down,down,a" FILES_START=
run 42-boot-writable-it   && shot 42-boot-writable-it "down,down,a,rw:42" FILES_START= FILES_LANG=it FILES_THEME=2
run 43-boot-replace-warn  && shot 43-boot-replace-warn "pick:Docs,a,pick:config.txt,x,down,a,b,b,down,down,a,rw:120,x,down,down,down,a"
run 44-anim-plate-20      && shot 44-anim-plate-20 "mark,down" FILES_SHOT_ANIM_PCT=20
run 45-anim-scroll-40     && shot 45-anim-scroll-40 "down,down,down,down,down,mark,down" FILES_SHOT_ANIM_PCT=40
run 46-anim-viewer-50     && shot 46-anim-viewer-50 "pick:Docs,a,pick:Toolbox report.txt,a,mark,down" FILES_SHOT_ANIM_PCT=50 FILES_THEME=2
run 47-boot-outside-rw    && shot 47-boot-outside-rw "rw:95"
run 48-boot-vroot-rw      && shot 48-boot-vroot-rw "rw:42" FILES_START= FILES_THEME=2 FILES_LANG=it
run 49-boot-relocked-msg  && shot 49-boot-relocked-msg "rw:30,expire" FILES_KEEP_NOTICE=1
run 50-boot-reenter-rw    && shot 50-boot-reenter-rw "down,down,a,rw:100,b,a" FILES_START=
run 51-theme-light        && shot 51-theme-light "pick:Docs,x" FILES_THEME=1
run 52-theme-cartone      && shot 52-theme-cartone "pick:Docs,x" FILES_THEME=3
run 53-theme-dark         && shot 53-theme-dark "pick:Docs,x" FILES_THEME=2
run 54-theme-cartone-it   && shot 54-theme-cartone-it "pick:Docs,a,pick:Toolbox report.txt,a" FILES_THEME=3 FILES_LANG=it
run 55-cartone-confirm    && shot 55-cartone-confirm "pick:Docs,x,down,down,down,down,a" FILES_THEME=3
run 56-cartone-progress   && shot 56-cartone-progress "pick:game-save.bin,x,down,a,b,pick:Backups,a,x,down,down,down,down,a" FILES_THEME=3 FILES_SHOT_PCT=60
run 57-cartone-boot       && shot 57-cartone-boot "down,down,a,rw:100" FILES_START= FILES_THEME=3
run 60-trash-root         && shot 60-trash-root "" FILES_START=
run 61-trash-list         && shot 61-trash-list "down,down,down,a" FILES_START=
run 62-trash-menu         && shot 62-trash-menu "down,down,down,a,x" FILES_START=
run 63-trash-purge-ask    && shot 63-trash-purge-ask "down,down,down,a,x,down,a" FILES_START=
run 64-trash-empty-ask    && shot 64-trash-empty-ask "down,down,down,a,x,down,down,a" FILES_START= FILES_THEME=3
run 65-trash-restored     && shot 65-trash-restored "down,down,down,a,x,a" FILES_START= FILES_KEEP_NOTICE=1
run 66-delete-ask-trash   && shot 66-delete-ask-trash "pick:Photos,x,down,down,down,down,a"
run 67-settings-trash     && shot 67-settings-trash "start,down,down,down,down" FILES_THEME=2
run 68-trash-root-it      && shot 68-trash-root-it "" FILES_START= FILES_LANG=it FILES_THEME=2
run 70-shortcuts-default  && shot 70-shortcuts-default "down,down,down,down" FILES_START=
run 71-shortcut-missing   && CFG_TEXT='theme=0\nshortcuts=1\nshortcut=@SD@/Roms\nshortcut=@SD@/Gone folder\nshortcut=@SD@/Music\n' shot 71-shortcut-missing "down,down,down,down,down,down" FILES_START=
run 72-shortcut-menu      && shot 72-shortcut-menu "down,down,down,down,x" FILES_START=
run 73-folder-menu-pin    && shot 73-folder-menu-pin "pick:Music,a,x,down,down,down,down,down,down,down,down,down"
run 74-pinned-notice      && shot 74-pinned-notice "pick:Music,a,x,down,down,down,down,down,down,down,down,down,a" FILES_KEEP_NOTICE=1
run 75-pinned-home-it     && shot 75-pinned-home-it "pick:Music,a,x,down,down,down,down,down,down,down,down,down,a,msgclose,b,b,down,down,down,down,down,down" FILES_LANG=it FILES_THEME=2
run 80-zip-menu-compress  && shot 80-zip-menu-compress "pick:Docs,y,pick:Music,y,x,down,down,down,down,down"
run 81-zip-progress       && shot 81-zip-progress "pick:Docs,y,pick:Music,y,x,down,down,down,down,down,a" FILES_SHOT_PCT=14
run 82-zip-created        && shot 82-zip-created "pick:Docs,x,down,down,down,down,down,a" FILES_KEEP_NOTICE=1
run 83-zip-browse         && shot 83-zip-browse "pick:Backups,a,pick:Photos 2025.zip,a"
run 84-zip-subfolder      && shot 84-zip-subfolder "pick:Backups,a,pick:Photos 2025.zip,a,a,a"
run 85-zip-menu           && shot 85-zip-menu "pick:Backups,a,pick:Photos 2025.zip,a,x"
run 86-zip-extracted-it   && shot 86-zip-extracted-it "pick:Backups,a,pick:Photos 2025.zip,a,x,a" FILES_LANG=it FILES_THEME=2 FILES_KEEP_NOTICE=1
run 87-zip-extracted-list && shot 87-zip-extracted-list "pick:Backups,a,pick:Photos 2025.zip,x,down,down,down,down,down,down,a,msgclose" FILES_THEME=3
run 88-zip-unsafe         && shot 88-zip-unsafe "pick:Backups,a,pick:evil.zip,x,down,down,down,down,down,down,a" FILES_KEEP_NOTICE=1
run 89-zip-progress-it    && shot 89-zip-progress-it "pick:Backups,a,pick:Photos 2025.zip,a,x,a" FILES_SHOT_PCT=45 FILES_LANG=it
run 90-repin-roms         && shot 90-repin-roms "down,down,down,down,x,a,msgclose,up,up,up,up,a,pick:Roms,x,down,down,down,down,down,down,down,down,down,a" FILES_START= FILES_KEEP_NOTICE=1
run 91-back-from-shortcut && shot 91-back-from-shortcut "down,down,down,down,a,b" FILES_START=
run 92-settings-it        && shot 92-settings-it "start,down,down,down,left" FILES_LANG=it
CFG_TEXT='trash=0\n' run 93-trash-off-home && CFG_TEXT='trash=0\n' shot 93-trash-off-home "down,down,down,down" FILES_START= FILES_LANG=it
CFG_TEXT='trash=0\n' run 94-trash-off-click && CFG_TEXT='trash=0\n' shot 94-trash-off-click "down,down,down,a" FILES_START= FILES_KEEP_NOTICE=1
run 95-pinned-notice-it   && shot 95-pinned-notice-it "pick:Roms,x,down,down,down,down,down,down,down,down,down,a" FILES_LANG=it FILES_KEEP_NOTICE=1
run 96-exit-bar-cartone   && shot 96-exit-bar-cartone "bhold:1200" FILES_START= FILES_THEME=3
run 97-about              && shot 97-about "start,down,down,down,down,down,a"
run 98-about-it-cartone    && shot 98-about-it-cartone "start,down,down,down,down,down,a" FILES_LANG=it FILES_THEME=3
run 99-settings-about-row  && shot 99-settings-about-row "start,down,down,down,down,down" FILES_THEME=2
run 100-eject-menu        && shot 100-eject-menu "down,x" FILES_START= FILES_UMOUNT=true
run 101-eject-done        && shot 101-eject-done "down,x,a" FILES_START= FILES_UMOUNT=true FILES_KEEP_NOTICE=1
run 102-eject-busy-it     && shot 102-eject-busy-it "down,x,a" FILES_START= FILES_UMOUNT=false FILES_KEEP_NOTICE=1 FILES_LANG=it
run 103-eject-sd1-none    && shot 103-eject-sd1-none "x" FILES_START= FILES_UMOUNT=true
echo "fatto: la cartella temporanea $BASE resta li' (toglila a mano)"
