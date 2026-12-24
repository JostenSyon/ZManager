#!/bin/bash
# ZManager (R36S Store): file manager di base con copia, taglia, incolla, elimina, nuova cartella e rinomina, nello stile di ZyperOS.
# Per ora solo ZyperOS. Si scrive solo dentro la scheda SD: "/", ZyperOS e .userdata restano in sola lettura (vedi ui/fileops.h).
HERE="$(cd "$(dirname "$0")" && pwd)"
D="$HERE/zmanager"
if [ ! -d /mnt/SDCARD/ZyperOS ]; then
  [ -w /dev/tty1 ] && { printf "\033c\n  ZManager needs ZyperOS.\n" > /dev/tty1; sleep 3; printf "\033c" > /dev/tty1; }   # la Brick non ha terminale
  exit 0
fi
chmod 755 "$D/files-ui" 2>/dev/null   # i file copiati via rete possono non avere il permesso di esecuzione
# tasti: li legge la finestra dal pad (SDL); la mappatura della console la da' ZyperOS (portmaster/device.txt)
L=""; PMN=""
if [ -r /mnt/SDCARD/ZyperOS/portmaster/device.txt ]; then
  L=$( . /mnt/SDCARD/ZyperOS/portmaster/device.txt > /dev/null 2>&1; printf '%s' "${PM_SDL_LINE:-}" )
  PMN=$( . /mnt/SDCARD/ZyperOS/portmaster/device.txt > /dev/null 2>&1; printf '%s' "${PM_NAME:-}" )
fi
printf '%s\n' "$L" > /tmp/gamecontrollerdb.txt
export SDL_GAMECONTROLLERCONFIG_FILE=/tmp/gamecontrollerdb.txt R36S_PAD=1 PYTHONDONTWRITEBYTECODE=1   # niente __pycache__ nella cartella dell'app
# copia di sicurezza della partizione di avvio: nella cartella dati di QUESTA console (la da' ZyperOS), non in quella dell'R36S
[ -n "$USERDATA_PATH" ] && export FILES_BACKUP="$USERDATA_PATH/files-boot-backup"
# aspetto: accent, chiaro/scuro, tono dello sfondo e angoli scelti in MENU > Display > Theme (il chiaro e' il tema Cartone)
eval "$(python3 "$D/zy_look.py" 2>/dev/null)"
# lingua: quella di MENU > Language (file "language" nei dati utente di ZyperOS); serve alla voce Auto delle Impostazioni
for LF in "${USERDATA_PATH:-/mnt/SDCARD/.userdata/r36s}/language" /mnt/SDCARD/.userdata/*/language; do
  [ -f "$LF" ] || continue
  case "$(head -1 "$LF" | tr -d '\r\n ')" in it*) export R36S_LANG=it ;; *) export R36S_LANG=en ;; esac
  break
done
# icona dello scaffale in base al tema scelto DENTRO ZManager (theme= in files.cfg): Cartone = cartella di cartone, gli altri = cartella nell'accent di sistema.
# Il tema si cambia dentro l'app, quindi l'icona si rigenera anche dopo l'uscita del programma.
NAME="$(basename "$0" .sh)"
make_icon() {
  V=accent; [ "$(sed -n 's/^theme=//p' "$D/files.cfg" 2>/dev/null | head -1 | tr -d '\r ')" = 3 ] && V=kraft
  mkdir -p "$HERE/images" && python3 "$D/make_icon.py" "$HERE/images/$NAME-image.png" auto "$V" > /dev/null 2>&1 || true
}
make_icon
# video: il driver lo sceglie ZyperOS per ogni console (device.sh: pvrfb sulla Brick, kmsdrm sull'R36S); kmsdrm solo se nessuno l'ha impostato.
# Se SDL non parte (uscita 3) si prova con gli altri, poi con quello di default di SDL.
ZY_DRV="${SDL_VIDEODRIVER:-}"
CRASH="$D/crash.log"
TRIED=""
for DRV in "${SDL_VIDEODRIVER:-kmsdrm}" kmsdrm "-"; do
  case " $TRIED " in *" $DRV "*) continue ;; esac
  TRIED="$TRIED $DRV"
  if [ "$DRV" = "-" ]; then unset SDL_VIDEODRIVER; else export SDL_VIDEODRIVER="$DRV"; fi
  "$D/files-ui" "$D" < /dev/null > "$D/ui.log" 2>&1
  RC=$?
  [ "$RC" = 3 ] || break
done
# se si e' chiuso male (o SDL non e' partito con nessun driver) scrive crash.log: si puo' mandare cosi', senza dati personali
if [ "$RC" != 0 ]; then
  [ -f "$CRASH" ] && mv -f "$CRASH" "$CRASH.1"
  {
    echo "ZManager crash report"
    echo "date: $(date '+%F %T')"
    echo "version: $(head -1 "$D/version.txt" 2>/dev/null)"
    echo "exit code: $RC$( [ "$RC" -gt 128 ] 2>/dev/null && echo " (signal $((RC - 128)): $(kill -l $((RC - 128)) 2>/dev/null))" )"
    echo "device: ${PMN:-unknown} ($(uname -m), kernel $(uname -r))"
    echo "video drivers tried:$TRIED (system said: '${ZY_DRV:-}')"
    echo "SDL_RENDER_DRIVER: ${SDL_RENDER_DRIVER:-}"
    echo "gamecontroller line: $( [ -s /tmp/gamecontrollerdb.txt ] && echo present || echo missing )"
    echo "--- missing libraries"
    if command -v ldd > /dev/null 2>&1; then ldd "$D/files-ui" 2>&1 | grep -i "not found" || echo none; else echo "(no ldd)"; fi
    echo "--- ui.log (last 40 lines)"
    tail -n 40 "$D/ui.log" 2>/dev/null
    echo "--- kernel (last relevant lines)"
    dmesg 2> /dev/null | grep -iE 'segfault|files-ui|killed process|out of memory|drm|pvr|mali|fb[0-9]|sdl' | tail -n 15
  } > "$CRASH" 2>&1
fi
# rete di sicurezza: qualunque sia l'uscita del programma, il boot gestito da ZManager non resta scrivibile ne' montato
if awk '$2=="/tmp/files-boot"{f=1} END{exit !f}' /proc/mounts 2>/dev/null; then
  sync
  if awk '$2=="/tmp/files-boot"{print $4}' /proc/mounts | grep -qE '(^|,)rw(,|$)'; then mount -o remount,ro /tmp/files-boot > /dev/null 2>&1; fi
  umount /tmp/files-boot > /dev/null 2>&1
fi
make_icon
exit 0
