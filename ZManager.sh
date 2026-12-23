#!/bin/bash
# ZManager (R36S Store): file manager di base con copia, taglia, incolla, elimina, nuova cartella e rinomina, nello stile di ZyperOS.
# Per ora solo ZyperOS. Si scrive solo dentro la scheda SD: "/", ZyperOS e .userdata restano in sola lettura (vedi ui/fileops.h).
HERE="$(cd "$(dirname "$0")" && pwd)"
D="$HERE/zmanager"
if [ ! -d /mnt/SDCARD/ZyperOS ]; then
  printf "\033c\n  ZManager needs ZyperOS.\n" > /dev/tty1; sleep 3; printf "\033c" > /dev/tty1; exit 0
fi
chmod 755 "$D/files-ui" 2>/dev/null   # i file copiati via rete possono non avere il permesso di esecuzione
# tasti: li legge la finestra dal pad (SDL); la mappatura della console la da' ZyperOS (portmaster/device.txt)
L=""
[ -r /mnt/SDCARD/ZyperOS/portmaster/device.txt ] && L=$( . /mnt/SDCARD/ZyperOS/portmaster/device.txt > /dev/null 2>&1; printf '%s' "${PM_SDL_LINE:-}" )
printf '%s\n' "$L" > /tmp/gamecontrollerdb.txt
export SDL_GAMECONTROLLERCONFIG_FILE=/tmp/gamecontrollerdb.txt R36S_PAD=1 PYTHONDONTWRITEBYTECODE=1   # niente __pycache__ nella cartella dell'app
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
SDL_VIDEODRIVER=kmsdrm "$D/files-ui" "$D" < /dev/null > "$D/ui.log" 2>&1
# rete di sicurezza: qualunque sia l'uscita del programma, il boot gestito da ZManager non resta scrivibile ne' montato
if awk '$2=="/tmp/files-boot"{f=1} END{exit !f}' /proc/mounts 2>/dev/null; then
  sync
  if awk '$2=="/tmp/files-boot"{print $4}' /proc/mounts | grep -qE '(^|,)rw(,|$)'; then mount -o remount,ro /tmp/files-boot > /dev/null 2>&1; fi
  umount /tmp/files-boot > /dev/null 2>&1
fi
make_icon
exit 0
