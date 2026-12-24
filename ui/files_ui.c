/* Files: file manager per R36S con ZyperOS, nello stile nativo (pannello, righe con l'accent, legenda con glifi, conferme a due
 * risposte, avanzamento a pagina intera). 640x480, solo tasti.
 *
 *   A  apre la cartella / sul file apre le azioni      B  su di una cartella; con una selezione la toglie; alla radice esce
 *   X  azioni (Copia, Taglia, Incolla, Elimina, Nuova cartella, Rinomina)     Y  seleziona / deseleziona
 *   L1/R1 pagina su/giu'      Start  impostazioni (tema, lingua, file nascosti)
 *
 * Tema: chiaro/scuro e accent del sistema (R36S_THEME_DEFAULT, R36S_ACCENT, R36S_TONE, R36S_CORNERS, esportati dal launcher
 * con zy_look.py); Auto segue il sistema (chiaro o scuro nativo); il Cartone, la tavolozza dello store, solo se scelto. Dalle impostazioni si puo' forzare chiaro,
 * scuro o Cartone. Lingua: R36S_LANG (dal sistema) o la scelta nelle impostazioni.
 * Le operazioni sui file e le protezioni stanno in fileops.h.
 *
 * Prove senza console (valgono solo con FILES_TEST=1): FILES_ROOT (la "scheda"), FILES_START, FILES_SHOT=file.bmp (disegna senza finestra), FILES_KEYS="down,x,..."
 * (tasti prima dello scatto), FILES_SHOT_PCT=n (scatta la pagina di avanzamento a n%), FILES_THEME=0..3, FILES_LANG=it|en. */
#define _GNU_SOURCE
#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_image.h>
#include <sys/stat.h>
#include <math.h>
#include <time.h>
#include "pad.h"
#include "fileops.h"
#include "textview.h"
#include <signal.h>
#include <pthread.h>
#include "bootlock.h"
#include "shortcuts.h"
#include "ziputil.h"
#include "anim.h"
#include <sys/wait.h>

#define W 640   /* la scena e' disegnata su un riquadro 4:3 di 640x480... */
#define H 480
static int cv_w = W, cv_h = H, cv_ox = 0, cv_oy = 0;   /* ...messo al centro di una tela che ha la FORMA dello schermo vero (letta dal sistema, vedi canvas_setup) */
static int BH = H;   /* altezza del riquadro in uso: H, o tutta la tela quando la lista si allunga */
static SDL_Rect cv_box = {0, 0, W, H}, cv_box_c = {0, 0, W, H}, cv_box_t = {0, 0, W, H};   /* centrato 4:3 / alto quanto la tela (lista) */
#define ZU(n) ((int)((n) * 0.625f + 0.5f))   /* la tela di ZyperOS e' 1024x768: 640x480 = 0,625 px per unita' */
#define RGB(r, g, b) ((SDL_Color){(r), (g), (b), 255})
#define ZHEX(v) RGB((v) >> 16, ((v) >> 8) & 255, (v) & 255)
static int zrows = 6;   /* 6 righe sul 4:3; di piu' se lo schermo e' piu' alto (vedi canvas_setup) */
#define ZROWS zrows
#define ZROW_H ZU(72)
#define VERSION_DEFAULT "1.0.0"

static SDL_Renderer *ren;
static TTF_Font *zf_title, *zf_head, *zf_row, *zf_meta, *zf_small, *zf_tiny;   /* title 38, label 34, menu 31, meta 23, support 18, chrome 15 */
static SDL_Color Z_BG, Z_PANEL, Z_TEXT, Z_SUB, Z_SOFT, Z_LINE, Z_BADGE, Z_PILL, Z_PILLT, Z_OK, Z_WARN, Z_TRACK, Z_INK;
static SDL_Color accent = {190, 242, 60, 255};   /* lime, come ZyperOS su un'unita' nuova; il sistema lo da' in R36S_ACCENT */
static int z_dark = 0, square = 0, tone = 0;
static SDL_Surface *shot_surf = NULL;
static int trash_auto = 1;   /* pulizia automatica dopo 30 giorni (ha effetto solo col cestino acceso) */
static char appdir[PATH_MAX] = ".", version[32] = VERSION_DEFAULT;

/* ---------- lingua ---------- */
enum { S_ROOT, S_K_OPEN, S_K_BACK, S_K_ACTIONS, S_K_SELECT, S_K_SETTINGS, S_K_CLEAR, S_K_CANCEL, S_K_CLOSE, S_K_CHANGE, S_K_TYPE, S_K_ERASE,
       S_K_SHIFT, S_K_SPACE, S_K_OK, S_K_EXIT,
       S_M_TITLE, S_M_COPY, S_M_CUT, S_M_PASTE, S_M_DELETE, S_M_NEWDIR, S_M_RENAME, S_M_SELALL, S_M_SELNONE,
       S_SETTINGS, S_THEME, S_T_AUTO, S_T_LIGHT, S_T_DARK, S_T_CARTONE, S_LANG, S_L_AUTO, S_HIDDEN, S_H_SHOW, S_H_HIDE,
       S_SELECTED, S_TO_COPY, S_TO_MOVE, S_READONLY, S_EMPTY, S_FOLDER, S_LINK, S_SPECIAL, S_ITEM1, S_ITEMS, S_FREE,
       S_Q_DELETE, S_Q_DELETE_DIR, S_Q_UNDONE, S_Q_REPLACE, S_Q_REPLACE_1, S_REPLACE,
       S_COPYING, S_MOVING, S_DELETING, S_OF, S_N_COPIED, S_N_MOVED, S_N_DELETED, S_N_DELETED_FREE, S_N_READY, S_N_MKDIR, S_N_RENAMED, S_N_ALREADY,
       S_E_TITLE, S_E_ROOT, S_E_CARD, S_E_SYSTEM, S_E_USER, S_E_INSIDE, S_E_TYPE, S_E_SPACE, S_E_NAME, S_E_EXISTS, S_E_CANCEL, S_E_SPECIAL, S_E_DEEP,
       S_E_NOTHING, S_E_NOPASTE, S_E_ONE, S_E_RO_HERE, S_E_FAILED, S_E_OPEN, S_E_ERR_NOENT, S_E_ERR_PERM, S_E_ERR_RO, S_E_ERR_IO,
       S_T_NEWDIR, S_T_RENAME,
       S_ROOT_TITLE, S_VOL_SD1, S_VOL_SD2, S_VOL_BOOT, S_VOL_SYS, S_K_HOLD, S_HINT_HOLD, S_M_VIEW, S_K_PAGE, S_V_LINE, S_V_TRUNC, S_V_BINARY, S_V_CANT,
       S_E_BOOT, S_E_FILE, S_BAND, S_HINT_UNLOCK, S_K_UNLOCK, S_Q_UNLOCK_T, S_Q_UNLOCK, S_E_LOCKED, S_E_BOOTRULE, S_E_BACKUP, S_N_RELOCKED, S_IND, S_Q_BACKUP, S_E_UNLOCK_FAIL, S_I_BAD, S_I_BIG, S_K_IMGNAV,
       S_TRASH, S_M_RESTORE, S_M_PURGE, S_M_EMPTY, S_Q_PURGE_T, S_Q_PURGE, S_Q_EMPTY_T, S_Q_EMPTY, S_Q_RECOVER, S_N_TRASHED, S_N_TRASHED_GONE, S_N_RESTORED, S_N_RESTORED1, S_N_EMPTIED,
       S_M_ZIP, S_M_UNZIP, S_ZIPPING, S_UNZIPPING, S_N_ZIPPED, S_N_UNZIPPED, S_N_UNZIPPED_L, S_E_ZIPFAIL, S_E_ZIPUNSAFE, S_E_ZIPBIG, S_E_NOZIP, S_E_NOTZIP, S_SHORTCUTS, S_M_PIN, S_M_UNPIN, S_N_PINNED, S_N_UNPINNED, S_E_NOPIN, S_E_PINFULL, S_E_GONE, S_MISSING, S_M_EJECT, S_N_EJECTED, S_E_EJECT, S_ABOUT, S_ABOUT_VER, S_ABOUT_D1, S_ABOUT_BY, S_SET_TRASH, S_N_TRASH_OFF, S_SET_AUTO, S_OFF_PLAIN, S_ON, S_OFF, S_E_TRASH, S_E_TRASHFAIL, S_E_NOORIG, S_RESTORING, S_FROM, S_COUNT };
static const char *STR[S_COUNT][2] = {
    [S_ROOT] = {"SD Card", "Scheda SD"}, [S_K_OPEN] = {"Open", "Apri"}, [S_K_BACK] = {"Back", "Indietro"}, [S_K_ACTIONS] = {"Actions", "Azioni"},
    [S_K_SELECT] = {"Select", "Seleziona"}, [S_K_SETTINGS] = {"Settings", "Impostazioni"}, [S_K_CLEAR] = {"Clear", "Deseleziona"},
    [S_K_CANCEL] = {"Cancel", "Annulla"}, [S_K_CLOSE] = {"Close", "Chiudi"}, [S_K_CHANGE] = {"Change", "Cambia"}, [S_K_TYPE] = {"Type", "Scrivi"},
    [S_K_ERASE] = {"Erase", "Cancella"}, [S_K_SHIFT] = {"Shift", "Maiusc"}, [S_K_SPACE] = {"Space", "Spazio"}, [S_K_OK] = {"OK", "OK"}, [S_K_EXIT] = {"Exit", "Esci"},
    [S_M_TITLE] = {"Actions", "Azioni"}, [S_M_COPY] = {"Copy", "Copia"}, [S_M_CUT] = {"Cut", "Taglia"}, [S_M_PASTE] = {"Paste", "Incolla"},
    [S_M_DELETE] = {"Delete", "Elimina"}, [S_M_NEWDIR] = {"New Folder", "Nuova cartella"}, [S_M_RENAME] = {"Rename", "Rinomina"},
    [S_M_SELALL] = {"Select All", "Seleziona tutto"}, [S_M_SELNONE] = {"Clear Selection", "Deseleziona tutto"},
    [S_SETTINGS] = {"Settings", "Impostazioni"}, [S_THEME] = {"Theme", "Tema"}, [S_T_AUTO] = {"Auto", "Automatico"}, [S_T_LIGHT] = {"Light", "Chiaro"},
    [S_T_DARK] = {"Dark", "Scuro"}, [S_T_CARTONE] = {"Cartone", "Cartone"}, [S_LANG] = {"Language", "Lingua"}, [S_L_AUTO] = {"Auto", "Automatica"},
    [S_HIDDEN] = {"Hidden Files", "File nascosti"}, [S_H_SHOW] = {"Show", "Mostra"}, [S_H_HIDE] = {"Hide", "Nascondi"},
    [S_SELECTED] = {"%d selected", "%d selezionati"}, [S_TO_COPY] = {"%d to copy", "%d da copiare"}, [S_TO_MOVE] = {"%d to move", "%d da spostare"},
    [S_READONLY] = {"Read only", "Sola lettura"}, [S_EMPTY] = {"This folder is empty", "Questa cartella è vuota"}, [S_FOLDER] = {"Folder", "Cartella"},
    [S_LINK] = {"Link", "Collegamento"}, [S_SPECIAL] = {"Special", "Speciale"}, [S_ITEM1] = {"1 item", "1 elemento"}, [S_ITEMS] = {"%d items", "%d elementi"},
    [S_FREE] = {"%s free", "%s liberi"},
    [S_Q_DELETE] = {"Delete", "Elimina"}, [S_Q_DELETE_DIR] = {"%s and everything inside it.", "%s e tutto quello che contiene."},
    [S_Q_UNDONE] = {"This cannot be undone.", "Non si può annullare."},
    [S_Q_REPLACE] = {"%d items already exist here. Replace them? Folders are merged.", "%d elementi esistono già qui. Sostituirli? Le cartelle si fondono."},
    [S_Q_REPLACE_1] = {"%s already exists here. Replace it?", "%s esiste già qui. Sostituirlo?"}, [S_REPLACE] = {"Replace", "Sostituisci"},
    [S_COPYING] = {"Copying", "Copia in corso"}, [S_MOVING] = {"Moving", "Spostamento"}, [S_DELETING] = {"Deleting", "Eliminazione"}, [S_OF] = {"%d of %d", "%d di %d"},
    [S_N_COPIED] = {"Copied %d", "Copiati %d"}, [S_N_MOVED] = {"Moved %d", "Spostati %d"}, [S_N_DELETED] = {"Deleted %d", "Eliminati %d"},
    [S_N_DELETED_FREE] = {"Deleted. %s given back.", "Eliminato. %s liberati."}, [S_N_READY] = {"Ready to paste: %d", "Pronti da incollare: %d"},
    [S_N_MKDIR] = {"Folder created", "Cartella creata"}, [S_N_RENAMED] = {"Renamed", "Rinominato"}, [S_N_ALREADY] = {"Already in this folder.", "È già in questa cartella."},
    [S_E_TITLE] = {"Not Done", "Non eseguito"},
    [S_E_ROOT] = {"This place is protected: only the SD card can be changed. Nothing was touched.", "Questo posto è protetto: si può cambiare solo la scheda SD. Non è stato toccato niente."},
    [S_E_CARD] = {"The SD card folder itself is protected. Nothing was touched.", "La cartella principale della scheda SD è protetta. Non è stato toccato niente."},
    [S_E_SYSTEM] = {"ZyperOS is protected: you can look and copy from it, but not change it. Nothing was touched.", "ZyperOS è protetto: si può guardare e copiare, non cambiare. Non è stato toccato niente."},
    [S_E_USER] = {".userdata holds your settings and is protected: read only. Nothing was touched.", ".userdata contiene le tue impostazioni ed è protetta: sola lettura. Non è stato toccato niente."},
    [S_E_INSIDE] = {"A folder cannot be pasted inside itself.", "Una cartella non si può incollare dentro se stessa."},
    [S_E_TYPE] = {"A file and a folder have the same name there. Rename one first.", "Un file e una cartella hanno lo stesso nome. Rinomina prima uno dei due."},
    [S_E_SPACE] = {"Not enough space on the card: needs %s, %s free.", "Spazio insufficiente sulla scheda: servono %s, ne restano %s."},
    [S_E_NAME] = {"This name cannot be used. Avoid / \\ : * ? \" < > | and a dot or space at the end.", "Questo nome non si può usare. Evita / \\ : * ? \" < > | e un punto o uno spazio alla fine."},
    [S_E_EXISTS] = {"%s already exists.", "%s esiste già."}, [S_E_CANCEL] = {"Cancelled. What was already done stays.", "Annullato. Quello che era già stato fatto resta."},
    [S_E_SPECIAL] = {"%s is not a normal file and was not copied.", "%s non è un file normale e non è stato copiato."},
    [S_E_DEEP] = {"The folders are nested too deeply.", "Le cartelle sono annidate troppo in profondità."},
    [S_E_NOTHING] = {"Nothing to do: the items are already in this folder.", "Niente da fare: gli elementi sono già in questa cartella."},
    [S_E_NOPASTE] = {"Nothing to paste. Copy or cut something first.", "Niente da incollare. Prima copia o taglia qualcosa."},
    [S_E_ONE] = {"Select just one item to rename.", "Per rinominare scegli un solo elemento."},
    [S_E_RO_HERE] = {"This folder is read only.", "Questa cartella è in sola lettura."},
    [S_E_FAILED] = {"%s: %s.", "%s: %s."}, [S_E_OPEN] = {"Cannot open this folder", "Impossibile aprire questa cartella"},
    [S_E_ERR_NOENT] = {"not found", "non trovato"}, [S_E_ERR_PERM] = {"no permission", "permesso negato"},
    [S_E_ERR_RO] = {"the card is read only", "la scheda è in sola lettura"}, [S_E_ERR_IO] = {"read or write error", "errore di lettura o scrittura"},
    [S_T_NEWDIR] = {"New Folder", "Nuova cartella"}, [S_T_RENAME] = {"Rename", "Rinomina"},
    [S_ROOT_TITLE] = {"ZManager", "ZManager"}, [S_VOL_SD1] = {"SD Card 1", "Scheda SD 1"}, [S_VOL_SD2] = {"SD Card 2", "Scheda SD 2"},
    [S_VOL_BOOT] = {"Boot Partition", "Partizione di boot"}, [S_VOL_SYS] = {"System", "Sistema"},
    [S_K_HOLD] = {"Hold to exit", "Tieni premuto per uscire"}, [S_HINT_HOLD] = {"Hold B to exit", "Tieni premuto B per uscire"},
    [S_M_VIEW] = {"View", "Apri"}, [S_K_PAGE] = {"Page", "Pagina"}, [S_V_LINE] = {"Line %d · %d%%", "Riga %d · %d%%"},
    [S_V_TRUNC] = {"First 512 KB shown", "Mostrati i primi 512 KB"},
    [S_V_BINARY] = {"This is not a text file, so it cannot be opened here.", "Non è un file di testo: qui non si può aprire."},
    [S_V_CANT] = {"Cannot Open", "Impossibile aprire"},
    [S_E_BOOT] = {"The boot partition could not be opened read only", "Non riesco ad aprire la partizione di boot in sola lettura"},
    [S_E_FILE] = {"Select one file to view.", "Scegli un solo file da aprire."},
    [S_BAND] = {"BOOT WRITABLE %d:%02d", "BOOT SCRIVIBILE %d:%02d"},
    [S_HINT_UNLOCK] = {"Hold L2+R2+Y to unlock writing", "Tieni premuti L2+R2+Y per sbloccare la scrittura"}, [S_K_UNLOCK] = {"Unlock", "Sblocca"},
    [S_Q_UNLOCK_T] = {"Unlock Writing", "Sblocca la scrittura"},
    [S_Q_UNLOCK] = {"Writing here can stop the console from starting.", "Scrivere qui può impedire alla console di avviarsi."},
    [S_E_LOCKED] = {"The boot partition is locked. Hold L2+R2+Y to unlock writing.", "La partizione di boot è bloccata. Tieni premuti L2+R2+Y per sbloccare la scrittura."},
    [S_E_BOOTRULE] = {"In the boot partition you can only copy, paste, rename and delete one item at a time.", "Nella partizione di boot si può solo copiare, incollare, rinominare ed eliminare un elemento alla volta."},
    [S_E_BACKUP] = {"The original could not be saved to the SD card first, so nothing was changed.", "Non è stato possibile salvare prima l'originale sulla scheda SD, quindi non è stato cambiato niente."},
    [S_IND] = {"BOOT %d:%02d", "BOOT %d:%02d"},
    [S_N_RELOCKED] = {"Boot is read only again", "Il boot è di nuovo in sola lettura"},
    [S_Q_BACKUP] = {"A copy goes to the SD card first.", "Prima ne salvo una copia sulla SD."},
    [S_I_BAD] = {"This image could not be read.", "Non è stato possibile leggere questa immagine."},
    [S_TRASH] = {"Trash", "Cestino"}, [S_M_RESTORE] = {"Restore", "Ripristina"}, [S_M_PURGE] = {"Delete Forever", "Elimina per sempre"}, [S_M_EMPTY] = {"Empty Trash", "Svuota il cestino"},
    [S_Q_PURGE_T] = {"Delete Forever", "Elimina per sempre"}, [S_Q_PURGE] = {"%s will be deleted for good.", "%s sarà eliminato per sempre."},
    [S_Q_EMPTY_T] = {"Empty Trash", "Svuota il cestino"}, [S_Q_EMPTY] = {"Everything in the Trash will be deleted for good.", "Tutto quello che è nel cestino sarà eliminato per sempre."},
    [S_Q_RECOVER] = {"Recoverable from the Trash for 30 days.", "Recuperabile dal cestino per 30 giorni."},
    [S_N_TRASHED] = {"Moved to the Trash", "Spostato nel cestino"}, [S_N_TRASHED_GONE] = {"Deleted for good", "Eliminato per sempre"}, [S_N_RESTORED] = {"Restored %d", "Ripristinati %d"}, [S_N_RESTORED1] = {"Restored to %s", "Ripristinato in %s"},
    [S_N_EMPTIED] = {"The Trash is empty", "Il cestino è vuoto"}, [S_SET_TRASH] = {"Trash", "Cestino"}, [S_M_EJECT] = {"Eject", "Espelli"}, [S_N_EJECTED] = {"%s ejected. You can take it out now.", "%s espulsa. Ora puoi toglierla."},
    [S_E_EJECT] = {"Could not eject %s: something is still using it.", "Non si può espellere %s: qualcosa la sta ancora usando."},
    [S_ABOUT] = {"About", "Informazioni"}, [S_ABOUT_VER] = {"ZManager %s", "ZManager %s"},
    [S_ABOUT_D1] = {"A basic file manager for ZyperOS.", "File manager di base per ZyperOS."},
    [S_ABOUT_BY] = {"by JostenSyon", "di JostenSyon"},
    [S_N_TRASH_OFF] = {"The Trash is off. Turn it on in Settings (Start).", "Il cestino è spento. Accendilo in Impostazioni (Start)."}, [S_SET_AUTO] = {"Auto-empty after 30 days", "Pulizia dopo 30 giorni"}, [S_OFF_PLAIN] = {"Off", "Spenta"}, [S_ON] = {"On", "Attivo"}, [S_OFF] = {"Off", "Spento"},
    [S_M_ZIP] = {"Create ZIP Archive", "Crea archivio ZIP"}, [S_M_UNZIP] = {"Extract Here", "Estrai qui"}, [S_ZIPPING] = {"Compressing", "Compressione"}, [S_UNZIPPING] = {"Extracting", "Estrazione"},
    [S_N_ZIPPED] = {"Created %s", "Creato %s"}, [S_N_UNZIPPED] = {"Extracted to %s", "Estratto in %s"}, [S_N_UNZIPPED_L] = {"Extracted to %s. %d links were not created.", "Estratto in %s. %d collegamenti non sono stati creati."},
    [S_E_ZIPFAIL] = {"%s could not be processed (%s). Nothing was left behind.", "%s non si è potuto elaborare (%s). Non è rimasto niente a metà."},
    [S_E_ZIPUNSAFE] = {"This archive is not safe to extract: it has paths that would go outside its folder.", "Questo archivio non è sicuro da estrarre: ha percorsi che finirebbero fuori dalla sua cartella."},
    [S_E_ZIPBIG] = {"This archive has too many files to extract here.", "Questo archivio ha troppi file per estrarlo qui."},
    [S_E_NOZIP] = {"The zip helper is not available on this system.", "L'aiutante per gli zip non è disponibile su questo sistema."},
    [S_E_NOTZIP] = {"Choose a single .zip file first.", "Scegli prima un solo file .zip."},
    [S_SHORTCUTS] = {"Shortcuts", "Scorciatoie"}, [S_M_PIN] = {"Add to Home Screen", "Aggiungi alla Home"}, [S_M_UNPIN] = {"Remove from Home Screen", "Rimuovi dalla Home"},
    [S_N_PINNED] = {"Added to the home screen", "Aggiunta alla Home"}, [S_N_UNPINNED] = {"Removed from the home screen", "Rimossa dalla Home"},
    [S_E_NOPIN] = {"Only a folder inside SD Card 1 or 2 can be added.", "Si può aggiungere solo una cartella dentro la scheda SD 1 o 2."}, [S_E_PINFULL] = {"There are too many shortcuts.", "Ci sono troppe scorciatoie."},
    [S_E_GONE] = {"This folder no longer exists.", "Questa cartella non esiste più."}, [S_MISSING] = {"Missing", "Non trovata"},
    [S_E_TRASH] = {"The Trash cannot be changed from here.", "Il cestino non si modifica da qui."},
    [S_E_TRASHFAIL] = {"%s could not be moved to the Trash (%s). Nothing was deleted.", "%s non si è potuto spostare nel cestino (%s). Non è stato eliminato niente."},
    [S_E_NOORIG] = {"The original place of %s is unknown.", "Non si sa dov'era %s."}, [S_RESTORING] = {"Restoring", "Ripristino"}, [S_FROM] = {"from %s", "da %s"},
    [S_I_BIG] = {"This image is too large to open here.", "Questa immagine è troppo grande per aprirla qui."},
    [S_K_IMGNAV] = {"Previous/Next", "Precedente/Successiva"},
    [S_E_UNLOCK_FAIL] = {"Writing could not be unlocked. The boot partition stays read only.", "Non è stato possibile sbloccare la scrittura. Il boot resta in sola lettura."},
};
static int lang = 0, lang_cfg = 0;   /* lang_cfg: 0 automatica, 1 inglese, 2 italiano */
#define L(id) (STR[id][lang])

/* ---------- impostazioni ---------- */
static ShortList sc;   /* scorciatoie della prima schermata */
static int theme_mode = 0, show_hidden = 0, sys_dark = 0;   /* theme_mode: 0 auto, 1 chiaro, 2 scuro, 3 Cartone */
static char cfg_path[PATH_MAX];

static void load_cfg(void) {
    const char *e = getenv("FILES_CFG");
    snprintf(cfg_path, sizeof cfg_path, "%s", e && *e ? e : "");
    if (!cfg_path[0]) snprintf(cfg_path, sizeof cfg_path, "%s/files.cfg", appdir);
    FILE *f = fopen(cfg_path, "r");
    if (!f) return;
    char ln[PATH_MAX + 16];
    while (fgets(ln, sizeof ln, f)) {
        ln[strcspn(ln, "\r\n")] = 0;
        if (!strncmp(ln, "theme=", 6)) { int v = atoi(ln + 6); theme_mode = v >= 0 && v <= 3 ? v : 0; }
        else if (!strncmp(ln, "lang=", 5)) lang_cfg = !strcmp(ln + 5, "en") ? 1 : !strcmp(ln + 5, "it") ? 2 : 0;
        else if (!strncmp(ln, "hidden=", 7)) show_hidden = atoi(ln + 7) ? 1 : 0;
        else if (!strncmp(ln, "trash=", 6)) fo_trash_on = atoi(ln + 6) ? 1 : 0;
        else if (!strncmp(ln, "trashclean=", 11)) trash_auto = atoi(ln + 11) ? 1 : 0;
        else sc_parse(&sc, ln);
    }
    fclose(f);
}
static void save_cfg(void) {
    if (getenv("FILES_SHOT")) return;
    FILE *f = fopen(cfg_path, "w");
    if (!f) return;
    fprintf(f, "theme=%d\nlang=%s\nhidden=%d\ntrash=%d\ntrashclean=%d\n", theme_mode, lang_cfg == 1 ? "en" : lang_cfg == 2 ? "it" : "auto", show_hidden, fo_trash_on, trash_auto);
    sc_write(&sc, f);
    fclose(f);
}
static void set_lang(void) {
    const char *e = getenv("FILES_LANG");
    if (!e || !*e) e = getenv("R36S_LANG");
    int sys = e && !strncmp(e, "it", 2) ? 1 : 0;
    lang = lang_cfg == 1 ? 0 : lang_cfg == 2 ? 1 : sys;
}

/* ---------- colori ---------- */
static SDL_Color mixc(SDL_Color a, SDL_Color b, int pct) {   /* pct% di b su a */
    return RGB((a.r * (100 - pct) + b.r * pct) / 100, (a.g * (100 - pct) + b.g * pct) / 100, (a.b * (100 - pct) + b.b * pct) / 100);
}
static SDL_Color shiftc(SDL_Color c, const int d[3], float f) {
    int r = c.r + (int)(d[0] * f), g = c.g + (int)(d[1] * f), b = c.b + (int)(d[2] * f);
    return RGB(r < 0 ? 0 : r > 255 ? 255 : r, g < 0 ? 0 : g > 255 ? 255 : g, b < 0 ? 0 : b > 255 ? 255 : b);
}
static int eff_theme(void) {   /* 1 chiaro, 2 scuro, 3 Cartone */
    const char *e = getenv("FILES_THEME");
    int m = e && *e ? atoi(e) : theme_mode;
    if (m == 0) return sys_dark ? 2 : 1;   /* Auto segue il sistema: chiaro nativo o scuro nativo (il Cartone solo se scelto) */
    return m;
}
static void apply_theme(void) {
    static const unsigned GL[3] = {0xe6e4da, 0xe3e3e1, 0xdde2e7}, GD[3] = {0x111310, 0x0e1526, 0x1e2120};
    int t = eff_theme();
    z_dark = t == 2;
    if (z_dark) {   /* Salt & Pepper */
        SDL_Color g0 = ZHEX(GD[0]), g = ZHEX(GD[tone]); int d[3] = {g.r - g0.r, g.g - g0.g, g.b - g0.b};
        Z_BG = g; Z_PANEL = shiftc(ZHEX(0x1d201e), d, 0.7f); Z_SOFT = ZHEX(0xc3c3ba); Z_TEXT = ZHEX(0xe4e2d8); Z_SUB = ZHEX(0x969998);
        Z_LINE = shiftc(ZHEX(0x3a3e3c), d, 1); Z_BADGE = shiftc(ZHEX(0x303433), d, 1); Z_OK = ZHEX(0xbef23c); Z_WARN = ZHEX(0xe0705a);
        Z_TRACK = shiftc(ZHEX(0x3f4341), d, 1); Z_INK = accent;
    } else if (t == 3) {   /* Cartone: la tavolozza dello store (chiaro, sfondo crema, toni di cartone; la selezione e' un misto carta/accent) */
        SDL_Color card = RGB(252, 249, 242);
        Z_BG = RGB(238, 229, 211); Z_PANEL = card; Z_LINE = RGB(190, 152, 104);
        Z_TEXT = RGB(52, 40, 30); Z_SUB = RGB(126, 106, 84); Z_SOFT = mixc(Z_TEXT, Z_SUB, 25);
        Z_BADGE = mixc(RGB(206, 168, 116), card, 50); Z_TRACK = mixc(RGB(206, 168, 116), card, 30);
        Z_OK = RGB(52, 128, 62); Z_WARN = RGB(176, 70, 38); Z_INK = RGB(176, 104, 24);   /* verde e ocra come nello store; rosso di cartone per l'avviso */
    } else {   /* Beard: il chiaro nativo di sistema, col tono scelto nel sistema */
        int tn = tone;
        SDL_Color g0 = ZHEX(GL[0]), g = ZHEX(GL[tn]); int d[3] = {g.r - g0.r, g.g - g0.g, g.b - g0.b};
        Z_BG = g; Z_PANEL = shiftc(ZHEX(0xf5f4ee), d, 0.7f); Z_SOFT = ZHEX(0x3d403e); Z_TEXT = ZHEX(0x1a1c1a); Z_SUB = ZHEX(0x5a5d5a);
        Z_LINE = shiftc(ZHEX(0xc9c7bc), d, 1); Z_BADGE = shiftc(ZHEX(0xd9d7cc), d, 1); Z_OK = ZHEX(0x476b00); Z_WARN = ZHEX(0xb23f28);
        Z_TRACK = shiftc(ZHEX(0xcfcdc2), d, 1); Z_INK = mixc(accent, RGB(0, 0, 0), 45);
    }
    Z_PILL = t == 3 ? mixc(RGB(252, 249, 242), RGB(206, 168, 116), 58) : accent;   /* Cartone: la selezione e' color cartone (mai l'accent) */
    if (t == 3) { Z_PILLT = Z_TEXT; return; }
    Z_PILLT = (accent.r * 299 + accent.g * 587 + accent.b * 114) / 1000 > 140 ? ZHEX(0x111310) : ZHEX(0xf5f4ee);
}

/* ---------- disegno di base ---------- */
static void set_color(SDL_Color c) { SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a); }
static void fill(int x, int y, int w, int h, SDL_Color c) { SDL_Rect r = {x, y, w, h}; SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE); set_color(c); SDL_RenderFillRect(ren, &r); }

#define TC_N 192
static struct TextCache { TTF_Font *f; SDL_Color c; char s[160]; SDL_Texture *t; int w, h; } tcache[TC_N];
static int tc_next = 0;
static int text_w(TTF_Font *f, const char *s) {
    for (int i = 0; i < TC_N; i++) if (tcache[i].t && tcache[i].f == f && !strcmp(tcache[i].s, s)) return tcache[i].w;
    int w = 0, h = 0;
    TTF_SizeUTF8(f, s, &w, &h);
    return w;
}
static int draw_text(TTF_Font *f, const char *s, int x, int y, SDL_Color c) {
    if (!s || !*s) return 0;
    struct TextCache *e = NULL;
    size_t len = strlen(s);
    if (len < sizeof tcache[0].s)
        for (int i = 0; i < TC_N; i++) {
            struct TextCache *k = &tcache[i];
            if (k->t && k->f == f && k->c.r == c.r && k->c.g == c.g && k->c.b == c.b && !strcmp(k->s, s)) { e = k; break; }
        }
    if (!e) {
        SDL_Surface *sf = TTF_RenderUTF8_Blended(f, s, c);
        if (!sf) return 0;
        SDL_Texture *t = SDL_CreateTextureFromSurface(ren, sf);
        int w = sf->w, h = sf->h;
        SDL_FreeSurface(sf);
        if (!t) return 0;
        if (len >= sizeof tcache[0].s) { SDL_Rect d = {x, y, w, h}; SDL_RenderCopy(ren, t, NULL, &d); SDL_DestroyTexture(t); return w; }
        e = &tcache[tc_next];
        tc_next = (tc_next + 1) % TC_N;
        if (e->t) SDL_DestroyTexture(e->t);
        e->f = f; e->c = c; e->t = t; e->w = w; e->h = h;
        snprintf(e->s, sizeof e->s, "%s", s);
    }
    SDL_Rect d = {x, y, e->w, e->h};
    SDL_RenderCopy(ren, e->t, NULL, &d);
    return e->w;
}
/* testo con il CENTRO verticale in cy; anchor: 0 sinistra, 1 centro, 2 destra */
static int ztext(TTF_Font *f, const char *s, int x, int cy, SDL_Color c, int anchor) {
    if (!s || !*s) return 0;
    int w = text_w(f, s);
    draw_text(f, s, anchor == 1 ? x - w / 2 : anchor == 2 ? x - w : x, cy - TTF_FontHeight(f) / 2, c);
    return w;
}
static void fit(TTF_Font *f, char *s, int maxw) {   /* accorcia da destra con "..." (senza spezzare un carattere UTF-8) */
    if (text_w(f, s) <= maxw) return;
    size_t n = strlen(s);
    while (n > 1) {
        n--;
        while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
        char tmp[700];
        snprintf(tmp, sizeof tmp, "%.*s...", (int)n, s);
        if (text_w(f, tmp) <= maxw) { strcpy(s, tmp); return; }
    }
}
static void fit_left(TTF_Font *f, char *s, int maxw) {   /* accorcia da sinistra: "...Roms/Ports" */
    if (text_w(f, s) <= maxw) return;
    size_t n = strlen(s);
    char tmp[700];
    for (size_t i = 1; i < n; i++) {
        if (((unsigned char)s[i] & 0xC0) == 0x80) continue;
        snprintf(tmp, sizeof tmp, "...%s", s + i);
        if (text_w(f, tmp) <= maxw) { strcpy(s, tmp); return; }
    }
}
static int zwrap(TTF_Font *f, const char *src, int x, int y, int maxw, int maxl, int lh, SDL_Color c, int center) {   /* testo a capo; ritorna le righe */
    char buf[900], line[900] = "", word[260];
    snprintf(buf, sizeof buf, "%s", src);
    for (char *q = buf; *q; q++) if (*q == '\n' || *q == '\r') *q = ' ';
    int lines = 0;
    const char *p = buf;
    while (*p && lines < maxl) {
        int n = 0;
        while (*p == ' ') p++;
        while (*p && *p != ' ' && n < (int)sizeof word - 1) word[n++] = *p++;
        word[n] = 0;
        if (!n) break;
        char trial[1200];
        snprintf(trial, sizeof trial, "%s%s%s", line, *line ? " " : "", word);
        if (text_w(f, trial) > maxw && *line) {
            if (lines == maxl - 1) {
                char rest[1200];
                snprintf(rest, sizeof rest, "%s %s", line, p - n);
                fit(f, rest, maxw);
                ztext(f, rest, x, y + lines * lh + lh / 2, c, center ? 1 : 0);
                return maxl;
            }
            ztext(f, line, x, y + lines * lh + lh / 2, c, center ? 1 : 0);
            lines++;
            snprintf(line, sizeof line, "%s", word);
        } else snprintf(line, sizeof line, "%s", trial);
    }
    if (*line && lines < maxl) {
        char l2[900];
        snprintf(l2, sizeof l2, "%s", line);
        if (*p) { size_t l = strlen(l2); if (l > 3) strcpy(l2 + l - 3, "..."); }
        fit(f, l2, maxw);
        ztext(f, l2, x, y + lines * lh + lh / 2, c, center ? 1 : 0);
        lines++;
    }
    return lines;
}

/* rettangolo arrotondato con bordi morbidi, tenuto in una texture */
typedef struct { int w, h, rad, a; SDL_Color c; SDL_Texture *t; } ZRect;
static ZRect zrc[200];
static int nzrc = 0;
static void zrr(int x, int y, int w, int h, int rad, SDL_Color c, int a) {
    if (w < 1 || h < 1) return;
    if (square) rad = 0;
    if (rad > w / 2) rad = w / 2;
    if (rad > h / 2) rad = h / 2;
    if (rad <= 0) {
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, a);
        SDL_Rect r = {x, y, w, h};
        SDL_RenderFillRect(ren, &r);
        return;
    }
    SDL_Texture *t = NULL;
    for (int i = 0; i < nzrc && !t; i++)
        if (zrc[i].w == w && zrc[i].h == h && zrc[i].rad == rad && zrc[i].a == a && zrc[i].c.r == c.r && zrc[i].c.g == c.g && zrc[i].c.b == c.b) t = zrc[i].t;
    if (!t) {
        SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        if (!su) return;
        Uint32 *px = su->pixels;
        for (int yy = 0; yy < h; yy++)
            for (int xx = 0; xx < w; xx++) {
                float cx = xx < rad ? rad - xx - 0.5f : xx >= w - rad ? xx - (w - rad) + 0.5f : 0;
                float cy = yy < rad ? rad - yy - 0.5f : yy >= h - rad ? yy - (h - rad) + 0.5f : 0;
                float cov = (cx > 0 && cy > 0) ? rad - sqrtf(cx * cx + cy * cy) + 0.5f : 1;
                cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
                px[yy * (su->pitch / 4) + xx] = ((Uint32)(a * cov) << 24) | (c.r << 16) | (c.g << 8) | c.b;
            }
        t = SDL_CreateTextureFromSurface(ren, su);
        SDL_FreeSurface(su);
        if (!t) return;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        if (nzrc == (int)(sizeof zrc / sizeof *zrc)) { for (int i = 0; i < nzrc; i++) SDL_DestroyTexture(zrc[i].t); nzrc = 0; }
        zrc[nzrc++] = (ZRect){w, h, rad, a, c, t};
    }
    SDL_Rect d = {x, y, w, h};
    SDL_RenderCopy(ren, t, NULL, &d);
}

/* legenda dei tasti: cerchietto con la lettera (pillola per Start), poi l'azione; il gruppo e' centrato */
static int leg_danger = 0, pop_danger = 0;   /* colore di pericolo nativo (warning) per legenda e titolo delle finestre */
static SDL_Color on_warn(void);
static void zlegend(int cy, const char *const *key, const char *const *lab, int n) {
    int total = 0;
    for (int i = 0; i < n; i++) total += (strlen(key[i]) > 1 ? (text_w(zf_tiny, key[i]) + 14 > 44 ? text_w(zf_tiny, key[i]) + 14 : 44) : 20) + 8 + text_w(zf_tiny, lab[i]) + (i < n - 1 ? 18 : 0);
    int x = W / 2 - total / 2;
    for (int i = 0; i < n; i++) {
        int kw = strlen(key[i]) > 1 ? (text_w(zf_tiny, key[i]) + 14 > 44 ? text_w(zf_tiny, key[i]) + 14 : 44) : 20;   /* glifo 32 u = 20 px; parola chrome 15 px text-soft */
        zrr(x, cy - 10, kw, 20, 10, leg_danger ? mixc(Z_BADGE, Z_WARN, 40) : Z_BADGE, 255);
        ztext(zf_tiny, key[i], x + kw / 2, cy, leg_danger ? Z_WARN : Z_SUB, 1);
        int w = ztext(zf_tiny, lab[i], x + kw + 8, cy, Z_SOFT, 0);
        x += kw + 8 + w + 18;
    }
}

static int zp_x, zp_w, zp_pad, zp_y0, zp_rule, zp_cy;
/* cornice di una pagina: 6 righe da 72 unita' come la Toolbox */
static void zpanel(const char *title, const char *right) {
    int pad = ZU(56), pw = ZU(976), px = (W - pw) / 2, py = ZU(96), rad = ZU(28), fr = ZU(3);
    int head_h = 34 + pad, co = head_h + pad / 2;
    int ph = co + ZROWS * ZROW_H + pad / 2;
    set_color(Z_BG);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_RenderClear(ren);
    for (int k = 3; k >= 1; k--) zrr(px - k, py + 2 + k, pw + 2 * k, ph, rad + k, RGB(0, 0, 0), z_dark ? 20 : 7);
    zrr(px, py, pw, ph, rad, Z_LINE, 255);
    zrr(px + fr, py + fr, pw - 2 * fr, ph - 2 * fr, rad - fr, Z_PANEL, 255);
    int tw = right && *right ? text_w(zf_small, right) + 16 : 0;
    char t[300];
    snprintf(t, sizeof t, "%s", title);
    fit(zf_head, t, pw - 2 * pad - 2 * (tw > 110 ? tw : 110));
    int ty = py + (head_h - pad / 2) / 2 + 4;
    ztext(zf_head, t, px + pw / 2, ty, Z_SOFT, 1);
    if (right) ztext(zf_small, right, px + pw - pad, ty, Z_SUB, 2);
    fill(px + pad, py + head_h, pw - 2 * pad, 2, Z_LINE);
    zp_rule = py + co + ZROWS * ZROW_H;
    zp_x = px; zp_w = pw; zp_pad = pad; zp_y0 = py + co;
    zp_cy = BH - 30;   /* centro della legenda: 720 u = 450 px su 480, sotto il pannello */
}

/* sfondo scurito + riquadro (menu, domande, messaggi) */
static void zy_popup(const char *title, int w, int h, int y) {
    int x = (W - w) / 2, rad = ZU(28), fr = ZU(3);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, z_dark ? 120 : 71);
    SDL_RenderSetViewport(ren, NULL);   /* lo scurimento copre tutta la tela, non solo il riquadro */
    SDL_Rect all = {0, 0, cv_w, cv_h};
    SDL_RenderFillRect(ren, &all);
    SDL_RenderSetViewport(ren, &cv_box);
    for (int k = 3; k >= 1; k--) zrr(x - k, y + 2 + k, w + 2 * k, h, rad + k, RGB(0, 0, 0), z_dark ? 30 : 12);
    zrr(x, y, w, h, rad, Z_LINE, 255);
    zrr(x + fr, y + fr, w - 2 * fr, h - 2 * fr, rad - fr, Z_PANEL, 255);
    if (title) {
        char t[96];
        snprintf(t, sizeof t, "%s", title);
        fit(zf_head, t, w - 80);
        ztext(zf_head, t, W / 2, y + 40, pop_danger ? Z_WARN : Z_SOFT, 1);
        fill(x + 36, y + 66, w - 72, 2, Z_LINE);
    }
}

/* ---------- elenco ---------- */
typedef struct { char name[256]; int type; long long size; time_t mtime; int prot; int vol; } Ent;   /* type: 0 cartella, 1 file, 2 link, 3 speciale, 4 volume (radice virtuale), 6 voce "Cestino" della radice, 7 intestazione "Scorciatoie", 8 scorciatoia (vol = indice) */
static Ent *ents = NULL;
static unsigned char *marks = NULL;
static int nent = 0, cap_ent = 0, sel = 0, top = 0, nmarks = 0, cwd_ro = 0;
static char cwd[PATH_MAX];
static char (*clip)[PATH_MAX] = NULL;
static int nclip = 0, clip_cut = 0;
/* cestino: cwd == TRASH_CWD e' la pagina del cestino (elenco virtuale di tutte le schede); ogni Ent ha in "vol" l'indice in tr_items */
#define TRASH_CWD "@trash"
static fo_trash_item *tr_items = NULL;
static int ntr = 0;
static int in_trash(void) { return !strcmp(cwd, TRASH_CWD); }
/* archivio aperto come cartella di sola lettura: cwd == ZIP_CWD; zip_file e' l'archivio, zip_pre la cartella interna ("" o "a/b/") */
#define ZIP_CWD "@zip"
static char zip_file[PATH_MAX], zip_pre[PATH_MAX];
static ZipEnt *zents = NULL;
static int nzents = 0;
static int in_zip(void) { return !strcmp(cwd, ZIP_CWD); }


/* ---------- radice virtuale: SD 1, SD 2, partizione di boot, sistema ---------- */
typedef struct { int kind; char path[PATH_MAX]; char dev[64]; int ours; } Vol;   /* kind: 0 SD 1, 1 SD 2, 2 boot, 3 sistema */
static Vol vols[6];
static int nvols = 0, cur_vol = -1;
#define BOOT_MP "/tmp/files-boot"

/* /proc/mounts: cerca per punto di montaggio (by_mp=1) o per dispositivo; riempie l'altro e le opzioni */
static int mount_find(const char *key, int by_mp, char *other, size_t on, char *opts, size_t pn) {
    FILE *f = fopen("/proc/mounts", "r");
    if (!f) return 0;
    char ln[1024];
    int found = 0;
    while (!found && fgets(ln, sizeof ln, f)) {
        char dev[300], mp[300], fs[60], op[300];
        if (sscanf(ln, "%299s %299s %59s %299s", dev, mp, fs, op) != 4) continue;
        if (strcmp(by_mp ? mp : dev, key)) continue;
        if (other) snprintf(other, on, "%s", by_mp ? dev : mp);
        if (opts) snprintf(opts, pn, "%s", op);
        found = 1;
    }
    fclose(f);
    return found;
}
static int run_argv(char *const argv[]) {   /* niente shell: solo questo comando con questi argomenti */
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        int nul = open("/dev/null", O_RDWR);
        if (nul >= 0) { dup2(nul, 1); dup2(nul, 2); }
        execvp(argv[0], argv);
        _exit(127);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 0 : -1;
}
/* la partizione di boot di ZyperOS: sullo stesso disco di SD 1, una partizione FAT (si riconosce dal settore di avvio, non dal numero);
 * se ce ne sono piu' di una vale quella con etichetta R36SBOOT. Si legge solo l'inizio del dispositivo. */
static int find_boot_dev(char *dev, size_t n) {
    char d1[300];
    if (!mount_find(fo_roots[0], 1, d1, sizeof d1, NULL, 0)) return 0;
    const char *nm = strrchr(d1, '/');
    nm = nm ? nm + 1 : d1;
    char disk[64];
    snprintf(disk, sizeof disk, "%s", nm);
    size_t l = strlen(disk);
    while (l && disk[l - 1] >= '0' && disk[l - 1] <= '9') disk[--l] = 0;
    if (l > 1 && disk[l - 1] == 'p' && (!strncmp(disk, "mmcblk", 6) || !strncmp(disk, "nvme", 4))) disk[--l] = 0;
    FILE *f = fopen("/proc/partitions", "r");
    if (!f) return 0;
    char ln[200], best[64] = "", first[64] = "";
    while (fgets(ln, sizeof ln, f)) {
        int ma, mi; long long bl; char name[64];
        if (sscanf(ln, "%d %d %lld %63s", &ma, &mi, &bl, name) != 4) continue;
        if (strncmp(name, disk, l) || !strcmp(name, disk) || !strcmp(name, nm)) continue;
        char dp[100]; unsigned char b[512];
        snprintf(dp, sizeof dp, "/dev/%s", name);
        int fd = open(dp, O_RDONLY);
        if (fd < 0) continue;
        ssize_t r = read(fd, b, sizeof b);
        close(fd);
        if (r != 512 || b[510] != 0x55 || b[511] != 0xAA) continue;
        int fat32 = !memcmp(b + 0x52, "FAT32", 5), fat16 = !memcmp(b + 0x36, "FAT", 3);
        if (!fat32 && !fat16) continue;
        if (!first[0]) snprintf(first, sizeof first, "%s", name);
        if (!memcmp(b + (fat32 ? 0x47 : 0x2B), "R36SBOOT", 8) && !best[0]) snprintf(best, sizeof best, "%s", name);
    }
    fclose(f);
    const char *pick = best[0] ? best : first;
    if (!pick[0]) return 0;
    snprintf(dev, n, "/dev/%s", pick);
    return 1;
}
static int in_boot(void);
static void scan_volumes(void) {
    nvols = 0;
    for (int i = 0; i < fo_nroots && nvols < 4; i++) { Vol *v = &vols[nvols++]; memset(v, 0, sizeof *v); v->kind = i ? 1 : 0; snprintf(v->path, sizeof v->path, "%s", fo_roots[i]); }
    const char *fb = fo_test_env(getenv("FILES_TEST"), getenv("FILES_BOOT"));
    if (fb && *fb) { Vol *v = &vols[nvols++]; memset(v, 0, sizeof *v); v->kind = 2; snprintf(v->path, sizeof v->path, "%s", fb); }
    else if (!fo_test_env(getenv("FILES_TEST"), getenv("FILES_ROOT"))) {
        char dev[64], mp[300];
        if (find_boot_dev(dev, sizeof dev)) {
            Vol *v = &vols[nvols++];
            memset(v, 0, sizeof *v);
            v->kind = 2; snprintf(v->dev, sizeof v->dev, "%s", dev);
            if (mount_find(dev, 0, mp, sizeof mp, NULL, 0)) { snprintf(v->path, sizeof v->path, "%s", mp); v->ours = !strcmp(mp, BOOT_MP); }
            else snprintf(v->path, sizeof v->path, "%s", BOOT_MP);
        }
    }
    if (!fo_test_env(getenv("FILES_TEST"), getenv("FILES_ROOT"))) { Vol *v = &vols[nvols++]; memset(v, 0, sizeof *v); v->kind = 3; snprintf(v->path, sizeof v->path, "/"); }
}
/* monta la partizione di boot SOLO in sola lettura; se non risulta "ro" in /proc/mounts la smonta subito */
static int boot_open(Vol *v) {
    if (!v->dev[0]) return 0;   /* gia' montata da altri o prova: si guarda e basta */
    char mp[300];
    if (mount_find(v->dev, 0, mp, sizeof mp, NULL, 0)) return 0;
    mkdir(BOOT_MP, 0700);
    char *const a[] = {"mount", "-t", "vfat", "-o", "ro,nosuid,nodev,noexec,noatime", v->dev, BOOT_MP, NULL};
    if (run_argv(a) != 0) return -1;
    v->ours = 1;
    char ops[300] = "";
    int ro = mount_find(BOOT_MP, 1, NULL, 0, ops, sizeof ops) && (!strcmp(ops, "ro") || !strncmp(ops, "ro,", 3));
    if (!ro) { char *const u[] = {"umount", BOOT_MP, NULL}; run_argv(u); v->ours = 0; return -1; }   /* mai in scrittura */
    return 0;
}
static void boot_close(void) {
    for (int i = 0; i < nvols; i++)
        if (vols[i].kind == 2 && vols[i].ours) { char *const u[] = {"umount", BOOT_MP, NULL}; run_argv(u); vols[i].ours = 0; }
}
static const char *vol_label(int vi) { int k = vols[vi].kind; return L(k == 0 ? S_VOL_SD1 : k == 1 ? S_VOL_SD2 : k == 2 ? S_VOL_BOOT : S_VOL_SYS); }
static BootLock bl;
static int boot_remount(void *ud, int rw) {   /* rimonta la partizione di boot: ro e' lo stato normale; con dev vuoto (prove) non monta niente */
    (void)ud;
    int bi = -1;
    for (int i = 0; i < nvols; i++) if (vols[i].kind == 2) bi = i;
    if (bi < 0 || !vols[bi].dev[0]) return 0;
    if (!rw) sync();
    char *const a[] = {"mount", "-o", rw ? "remount,rw" : "remount,ro", vols[bi].path, NULL};
    return run_argv(a);
}
static int in_boot(void) { return cur_vol >= 0 && vols[cur_vol].kind == 2; }
static int load_vroot(void) {
    nent = 0; nmarks = 0;
    if (nvols + 2 + sc.n > cap_ent) { cap_ent = nvols + sc.n + 10; ents = realloc(ents, (size_t)cap_ent * sizeof *ents); marks = realloc(marks, (size_t)cap_ent); }
    for (int i = 0; i < nvols; i++) {
        Ent *n = &ents[nent++];
        memset(n, 0, sizeof *n);
        snprintf(n->name, sizeof n->name, "@vol%d", i);
        n->type = 4; n->vol = i; n->prot = vols[i].kind >= 2;
        struct statvfs sv;
        n->size = vols[i].kind < 2 && statvfs(vols[i].path, &sv) == 0 ? (long long)sv.f_bavail * (long long)sv.f_frsize : -1;
    }
    {   /* intestazione del gruppo (il cursore la salta) */
        Ent *n = &ents[nent++];
        memset(n, 0, sizeof *n);
        snprintf(n->name, sizeof n->name, "@hdr");
        n->type = 7;
    }
    {   /* il cestino: sempre in cima alle scorciatoie, non si toglie */
        fo_trash_item *v; int cnt = fo_trash_list(&v); free(v);
        Ent *n = &ents[nent++];
        memset(n, 0, sizeof *n);
        snprintf(n->name, sizeof n->name, "%s", TRASH_CWD);
        n->type = 6; n->size = cnt;
    }
    for (int i = 0; i < sc.n; i++) {   /* scorciatoie dell'utente; se la cartella e' sparita la voce c'e' ma spenta */
        Ent *n = &ents[nent++];
        memset(n, 0, sizeof *n);
        snprintf(n->name, sizeof n->name, "%s", fo_base(sc.path[i]));
        n->type = 8; n->vol = i; n->size = sc_isdir(sc.path[i]) ? 0 : -2;
    }
    memset(marks, 0, (size_t)cap_ent);
    cwd_ro = 1;
    return 0;
}
static int ent_cmp_zip(const void *a, const void *b) {
    const Ent *x = a, *y = b;
    if ((x->type != 0) != (y->type != 0)) return x->type == 0 ? -1 : 1;
    return strcasecmp(x->name, y->name);
}
static int load_zipdir(void) {   /* le voci dell'archivio nella cartella interna zip_pre */
    nent = 0; nmarks = 0;
    if (nzents + 1 > cap_ent) { cap_ent = nzents + 16; ents = realloc(ents, (size_t)cap_ent * sizeof *ents); marks = realloc(marks, (size_t)cap_ent); }
    size_t pl = strlen(zip_pre);
    for (int i = 0; i < nzents; i++) {
        const char *nm = zents[i].name;
        if (strncmp(nm, zip_pre, pl)) continue;
        char rest[1100]; snprintf(rest, sizeof rest, "%s", nm + pl);
        size_t rl = strlen(rest);
        while (rl && rest[rl - 1] == '/') rest[--rl] = 0;
        if (!rl) continue;
        char *sl = strchr(rest, '/');
        int implied = sl != NULL;
        if (sl) *sl = 0;
        int isdir = implied || zents[i].isdir;
        int dup = 0;
        for (int k = 0; k < nent; k++) if (!strcmp(ents[k].name, rest)) { dup = 1; if (isdir) { ents[k].type = 0; if (implied) ents[k].mtime = 0; } break; }
        if (dup) continue;
        if (nent >= cap_ent) break;
        Ent *n = &ents[nent++];
        memset(n, 0, sizeof *n);
        snprintf(n->name, sizeof n->name, "%s", rest);
        n->type = isdir ? 0 : zents[i].islink ? 2 : 1;
        n->size = isdir ? 0 : zents[i].size; n->mtime = implied ? 0 : zents[i].mtime; n->vol = i;
    }
    if (nent > 1) qsort(ents, (size_t)nent, sizeof *ents, ent_cmp_zip);
    memset(marks, 0, (size_t)cap_ent);
    cwd_ro = 1;
    return 0;
}
static int load_trash(void) {
    free(tr_items); tr_items = NULL;
    ntr = fo_trash_list(&tr_items);
    nent = 0; nmarks = 0;
    if (ntr + 1 > cap_ent) { cap_ent = ntr + 16; ents = realloc(ents, (size_t)cap_ent * sizeof *ents); marks = realloc(marks, (size_t)cap_ent); }
    for (int i = 0; i < ntr; i++) {
        Ent *n = &ents[nent++];
        memset(n, 0, sizeof *n);
        snprintf(n->name, sizeof n->name, "%s", tr_items[i].name);
        n->type = tr_items[i].is_dir ? 0 : 1; n->size = tr_items[i].size; n->mtime = tr_items[i].when; n->vol = i;
    }
    memset(marks, 0, (size_t)cap_ent);
    cwd_ro = 1;
    return 0;
}

static int junk_name(const char *n) {
    static const char *J[] = {".DS_Store", ".Spotlight-V100", ".fseventsd", ".Trashes", ".TemporaryItems", "__MACOSX", "System Volume Information", "$RECYCLE.BIN", NULL};
    if (!strncmp(n, "._", 2)) return 1;
    for (int i = 0; J[i]; i++) if (!strcmp(n, J[i])) return 1;
    return 0;
}
static int ent_cmp(const void *a, const void *b) {
    const Ent *x = a, *y = b;
    int dx = x->type == 0, dy = y->type == 0;
    if (dx != dy) return dy - dx;   /* le cartelle prima */
    int c = strcasecmp(x->name, y->name);
    return c ? c : strcmp(x->name, y->name);
}
static int anim_moving = 0, glide_ms = AN_QUICK_MS, list_gen = 0, seen_gen = -1;   /* animazione delle liste (anim.h) */
static int load_dir(const char *path) {
    list_gen++;   /* un'altra cartella: la placca e lo scorrimento si piazzano subito, senza effetto */
    if (!path[0]) return load_vroot();
    if (!strcmp(path, TRASH_CWD)) return load_trash();
    if (!strcmp(path, ZIP_CWD)) return load_zipdir();
    DIR *d = opendir(path);
    if (!d) return -1;
    nent = 0; nmarks = 0;
    char canon[PATH_MAX];
    int have_canon = fo_canon(path, canon) == 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || junk_name(e->d_name)) continue;
        if (!show_hidden && e->d_name[0] == '.') continue;
        if (nent == cap_ent) {
            cap_ent = cap_ent ? cap_ent * 2 : 256;
            ents = realloc(ents, (size_t)cap_ent * sizeof *ents);
            marks = realloc(marks, (size_t)cap_ent);
            if (!ents || !marks) { closedir(d); nent = 0; return -1; }
        }
        Ent *n = &ents[nent];
        memset(n, 0, sizeof *n);
        snprintf(n->name, sizeof n->name, "%s", e->d_name);
        char full[PATH_MAX];
        struct stat st;
        snprintf(full, sizeof full, "%s/%s", path, e->d_name);
        if (lstat(full, &st) == 0) {
            n->type = S_ISDIR(st.st_mode) ? 0 : S_ISREG(st.st_mode) ? 1 : S_ISLNK(st.st_mode) ? 2 : 3;
            n->size = st.st_size; n->mtime = st.st_mtime;
        } else n->type = 3;
        if (have_canon) {
            char c2[PATH_MAX];
            snprintf(c2, sizeof c2, "%s%s%s", canon, !strcmp(canon, "/") ? "" : "/", e->d_name);
            n->prot = fo_protect(c2) != 0;
        }
        nent++;
    }
    closedir(d);
    qsort(ents, (size_t)nent, sizeof *ents, ent_cmp);
    memset(marks, 0, (size_t)(cap_ent ? cap_ent : 1));
    cwd_ro = fo_readonly_dir(path);
    if (cwd_ro) for (int i = 0; i < nent; i++) ents[i].prot = 0;   /* il lucchetto serve solo dentro un'area scrivibile */
    return 0;
}
static void clampview(void) {
    if (sel < 0) sel = 0;
    if (sel > nent - 1) sel = nent - 1;
    if (sel < 0) sel = 0;
    if (sel < top) top = sel;
    if (sel >= top + ZROWS) top = sel - ZROWS + 1;
    if (top > nent - ZROWS) top = nent - ZROWS;
    if (top < 0) top = 0;
}
static void focus_name(const char *name) {
    for (int i = 0; i < nent; i++) if (!strcmp(ents[i].name, name)) { sel = i; break; }
    top = sel - ZROWS / 2;
    clampview();
}
static void join(char *out, const char *dir, const char *name) { snprintf(out, PATH_MAX, "%s%s%s", dir, !strcmp(dir, "/") ? "" : "/", name); }

/* ---------- testi di misura e di data ---------- */
static void fmt_size(long long b, char *o, size_t n) {
    if (b < 1024) snprintf(o, n, "%lld B", b);
    else if (b < 1024 * 1024) snprintf(o, n, "%.1f KB", b / 1024.0);
    else if (b < 1024LL * 1024 * 1024) snprintf(o, n, "%.1f MB", b / 1048576.0);
    else snprintf(o, n, "%.2f GB", b / 1073741824.0);
}
static void fmt_date(time_t t, char *o, size_t n) {
    static const char *M[2][12] = {{"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
                                   {"gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic"}};
    struct tm tm, now;
    time_t tn = time(NULL);
    localtime_r(&t, &tm); localtime_r(&tn, &now);
    if (tm.tm_year == now.tm_year) snprintf(o, n, "%d %s", tm.tm_mday, M[lang][tm.tm_mon]);
    else snprintf(o, n, "%d %s %02d", tm.tm_mday, M[lang][tm.tm_mon], tm.tm_year % 100);
}

/* ---------- stato dell'interfaccia ---------- */
enum { MD_LIST, MD_MENU, MD_CONFIRM, MD_KBD, MD_SETTINGS, MD_VIEW, MD_IMG, MD_ABOUT };
enum { AC_DELETE, AC_REPLACE, AC_UNLOCK, AC_PURGE, AC_EMPTY };
static int mode = MD_LIST, running = 1;
static Uint32 focus_since = 0;   /* per il testo che scorre sulla riga scelta */
static int last_sel = -1;

/* menu azioni */
enum { I_VIEW, I_COPY, I_CUT, I_PASTE, I_DELETE, I_NEWDIR, I_RENAME, I_SELALL, I_RESTORE, I_PURGE, I_EMPTY, I_PIN, I_ZIP, I_UNZIP, I_EJECT, I_N };
static int menu_ids[I_N], menu_n = 0, menu_sel = 0, menu_top = 0;
#define MENU_VIS 8   /* righe che si vedono insieme: con piu' voci il menu scorre */

/* domanda a due risposte */
static char cf_title[64], cf_text[400], cf_word[40];
static int cf_action = 0, cf_sel = 0, cf_lose = 1, cf_danger = 0;   /* cf_danger: nel boot, tutto in rosso */

/* messaggio (errore o avviso) */
static int msg_on = 0, msg_warn = 0;
static char msg_title[64], msg_text[700];
static Uint32 msg_until = 0;

/* tastiera */
static char kb_buf[300];
static int kb_r = 0, kb_c = 0, kb_layer = 0, kb_rename = 0;
static char kb_target[PATH_MAX];
static const char *KB[3][4] = {
    {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._&"},
    {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._&"},
    {"àèéìòùçñäö", "ÀÈÉÌÒÙÇÑÄÖ", "()[]+',!@#", "$%=~^;-_.&"},
};
static int utf8_cells(const char *s, int i, char out[8]) {   /* la i-esima lettera UTF-8 della riga di tasti */
    const char *p = s;
    for (int k = 0; k < i && *p; k++) { p++; while (((unsigned char)*p & 0xC0) == 0x80) p++; }
    const char *q = p;
    if (*q) { q++; while (((unsigned char)*q & 0xC0) == 0x80) q++; }
    int n = (int)(q - p);
    if (n > 7) n = 7;
    memcpy(out, p, (size_t)n); out[n] = 0;
    return n;
}

/* impostazioni */
static int st_sel = 0;

static void errno_text(int e, char *o, size_t n);
static void draw_view(void);
static void draw_img(void);
static void open_img(int idx);
static void open_view(int idx);
static void notice(const char *title, const char *text, int warn) {
    snprintf(msg_title, sizeof msg_title, "%s", title);
    snprintf(msg_text, sizeof msg_text, "%s", text ? text : "");
    msg_on = 1; msg_warn = warn;
    msg_until = warn ? 0 : SDL_GetTicks() + 1800;   /* gli avvisi si chiudono da soli (1,5 s circa); gli errori restano finche' non premi */
}

/* ---------- disegno delle pagine ---------- */
static void draw_check(int cx, int cy, SDL_Color c) {
    set_color(c);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    for (int d = 0; d < 2; d++) {
        SDL_RenderDrawLine(ren, cx - 4, cy + d, cx - 1, cy + 3 + d);
        SDL_RenderDrawLine(ren, cx - 1, cy + 3 + d, cx + 5, cy - 3 + d);
    }
}
static void draw_folder(int x, int cy, SDL_Color c) {   /* cartella 20x15: linguetta + corpo */
    zrr(x, cy - 7, 9, 5, 2, c, 255);
    zrr(x, cy - 4, 20, 12, 3, c, 255);
}
static void draw_file(int x, int cy, SDL_Color c, SDL_Color bg) {   /* foglio 14x18 con angolo piegato */
    zrr(x + 3, cy - 8, 14, 17, 2, c, 255);
    zrr(x + 5, cy - 6, 10, 13, 1, bg, 255);
    fill(x + 7, cy - 2, 6, 1, c); fill(x + 7, cy + 1, 6, 1, c); fill(x + 7, cy + 4, 4, 1, c);
}
static void draw_drive(int x, int cy, SDL_Color c) {   /* disco: corpo con la lucina */
    zrr(x, cy - 6, 20, 13, 3, c, 255);
    zrr(x + 13, cy + 1, 4, 3, 1, Z_PANEL, 255);
}
static void draw_trashcan(int x, int cy, SDL_Color c) {   /* cestino 16x18: coperchio con la maniglia e il corpo che si restringe */
    fill(x + 5, cy - 9, 6, 2, c); fill(x + 1, cy - 7, 14, 2, c);
    for (int i = 0; i < 10; i++) fill(x + 2 + i / 5, cy - 4 + i, 12 - 2 * (i / 5), 1, c);
}
static void draw_lock(int x, int cy, SDL_Color c) {
    zrr(x, cy - 1, 10, 8, 2, c, 255);
    zrr(x + 2, cy - 6, 6, 8, 3, c, 255);
    zrr(x + 4, cy - 4, 2, 5, 1, Z_PANEL, 255);
}

static void ent_value(const Ent *e, char *o, size_t n) {
    char d[24], s[24];
    if (e->type == 8) {   /* la scheda in cui sta, oppure "Non trovata" */
        if (e->size == -2) { snprintf(o, n, "%s", L(S_MISSING)); return; }
        o[0] = 0;
        for (int i = 0; i < nvols; i++) if (vols[i].kind < 2 && fo_under(sc.path[e->vol], vols[i].path)) snprintf(o, n, "%s", vol_label(i));
        return;
    }
    if (e->type == 6) { if (!fo_trash_on) { snprintf(o, n, "%s", L(S_OFF)); return; } if (e->size == 1) snprintf(o, n, "%s", L(S_ITEM1)); else if (e->size > 1) snprintf(o, n, L(S_ITEMS), (int)e->size); else snprintf(o, n, "%s", L(S_EMPTY)); return; }
    if (e->type == 4) { if (e->size >= 0) { fmt_size(e->size, s, sizeof s); snprintf(o, n, L(S_FREE), s); } else snprintf(o, n, "%s", L(S_READONLY)); return; }
    fmt_date(e->mtime, d, sizeof d);
    if (e->type == 1) { fmt_size(e->size, s, sizeof s); snprintf(o, n, "%s · %s", s, d); }
    else if (e->type == 0) snprintf(o, n, "%s", e->mtime > 0 ? d : "");
    else snprintf(o, n, "%s · %s", e->type == 2 ? L(S_LINK) : L(S_SPECIAL), d);
}

static Glide g_sel, g_top, g_view;   /* placca di selezione, scorrimento della lista, scorrimento del lettore (in pixel) */
static SDL_Rect list_clip;
static void draw_row(int y, int idx, int foc) {
    Ent *e = &ents[idx];
    char nm0[256];
    snprintf(nm0, sizeof nm0, "%s", e->type == 4 ? vol_label(e->vol) : e->type == 6 ? L(S_TRASH) : e->name);
    int cy = y + ZROW_H / 2;
    if (e->type == 7) { ztext(zf_meta, L(S_SHORTCUTS), zp_x + zp_pad, cy + 8, Z_SUB, 0); return; }   /* intestazione: solo il nome del gruppo */
    int gone = e->type == 8 && e->size == -2;
    SDL_Color tc = foc ? Z_PILLT : gone ? Z_LINE : Z_SOFT, vc = foc ? mixc(Z_PILL, Z_PILLT, 72) : Z_SUB;
    int x = zp_x + zp_pad, right = zp_x + zp_w - zp_pad;
    if (nmarks > 0) {   /* con una selezione, ogni riga ha il suo cerchio: vuoto = bordo, scelto = pieno con la spunta */
        int on = marks[idx];
        SDL_Color ring = foc ? Z_PILLT : Z_LINE;
        if (on) { zrr(x, cy - 9, 18, 18, 9, foc ? Z_PILLT : Z_PILL, 255); draw_check(x + 9, cy, foc ? Z_PILL : Z_PILLT); }
        else { zrr(x, cy - 9, 18, 18, 9, ring, 255); zrr(x + 2, cy - 7, 14, 14, 7, foc ? Z_PILL : Z_PANEL, 255); }
        x += 26;
    }
    if (e->type == 6) draw_trashcan(x + 2, cy, foc ? Z_PILLT : Z_INK);
    else if (e->type == 4) draw_drive(x, cy, foc ? Z_PILLT : Z_INK);
    else if (e->type == 0 || e->type == 8) draw_folder(x, cy, foc ? Z_PILLT : gone ? Z_LINE : Z_INK);
    else draw_file(x, cy, foc ? Z_PILLT : Z_SUB, foc ? Z_PILL : Z_PANEL);
    x += 30;
    char val[80];
    ent_value(e, val, sizeof val);
    int vw = text_w(zf_meta, val);
    ztext(zf_meta, val, right, cy, vc, 2);
    int lock = e->prot ? 16 : 0;
    int room = right - vw - 14 - x - lock;
    int nw = text_w(zf_row, nm0);
    if (nw <= room) ztext(zf_row, nm0, x, cy, tc, 0);
    else if (!foc) { char nm[300]; snprintf(nm, sizeof nm, "%s", nm0); fit(zf_row, nm, room); ztext(zf_row, nm, x, cy, tc, 0); }
    else {   /* la riga scelta fa scorrere il nome: ferma 0,8 s, scorre, ferma in fondo, riparte */
        Uint32 t = SDL_GetTicks() - focus_since;
        int over = nw - room, off = 0;
        if (t > 800) { int moved = (int)((t - 800) / 25); off = moved > over + 40 ? 0 : moved > over ? over : moved; if (moved > over + 40) focus_since = SDL_GetTicks(); }
        SDL_Rect clip = {x, y, room, ZROW_H};
        SDL_RenderSetClipRect(ren, &clip);
        ztext(zf_row, nm0, x - off, cy, tc, 0);
        SDL_RenderSetClipRect(ren, &list_clip);
    }
    if (e->prot) draw_lock(x + (nw <= room ? nw : room) + 6, cy, foc ? vc : Z_SUB);
}

static void zarrow(int cy, int up) {
    set_color(Z_SUB);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    for (int i = 0; i < 5; i++) { int w = (up ? i : 4 - i) * 2 + 1; SDL_Rect r = {W / 2 - w / 2, cy - 2 + i, w, 1}; SDL_RenderFillRect(ren, &r); }
}

static void top_strip(void) {   /* percorso a sinistra, stato a destra (sopra il pannello) */
    char right[160] = "", t[120];
    if (nmarks) snprintf(right, sizeof right, L(S_SELECTED), nmarks);
    else if (nclip) snprintf(right, sizeof right, clip_cut ? L(S_TO_MOVE) : L(S_TO_COPY), nclip);
    if (cwd_ro && cwd[0] && !in_trash() && !in_zip()) { size_t l = strlen(right); snprintf(right + l, sizeof right - l, "%s%s", l ? " · " : "", L(S_READONLY)); }
    int rw = *right ? text_w(zf_small, right) + 16 + (in_boot() ? 18 : 0) : 0;
    char path[PATH_MAX + 8];
    snprintf(path, sizeof path, "%s", cwd);
    if (in_zip()) snprintf(path, sizeof path, "%s%s%s", fo_base(zip_file), zip_pre[0] ? "/" : "", zip_pre);   /* nello zip: "nome.zip/cartella/interna/" */
    if (in_trash()) {   /* nel cestino, in alto si legge da dove viene l'elemento sotto il cursore */
        path[0] = 0;
        if (nent && ents[sel].vol < ntr && tr_items[ents[sel].vol].orig[0]) {
            char od[PATH_MAX], fr[PATH_MAX + 16];
            snprintf(od, sizeof od, "%s", tr_items[ents[sel].vol].orig);
            char *sl = strrchr(od, '/'); if (sl && sl != od) *sl = 0;
            snprintf(fr, sizeof fr, L(S_FROM), od); snprintf(path, sizeof path, "%s", fr);
        }
    }
    int indw = 0;
    if (bl.rw && !in_boot()) {   /* sbloccato ma fuori dal boot: piccolo indicatore rosso col tempo che resta, a destra del percorso */
        int left = bl_seconds_left(&bl, SDL_GetTicks());
        char it[40];
        snprintf(it, sizeof it, L(S_IND), left / 60, left % 60);
        indw = text_w(zf_tiny, it) + 16;
        zrr(W - 30 - indw, 24, indw, 20, 10, Z_WARN, 255);
        ztext(zf_tiny, it, W - 30 - indw / 2, 34, on_warn(), 1);
        indw += 10;
    }
    fit_left(zf_small, path, W - 2 * 30 - rw - indw);
    (void)t;
    if (in_boot() && bl.rw) {   /* banda rossa finche' il boot e' scrivibile, col tempo che resta */
        int left = bl_seconds_left(&bl, SDL_GetTicks());
        char bt[80];
        snprintf(bt, sizeof bt, L(S_BAND), left / 60, left % 60);
        zrr(15, 10, 610, 36, ZU(14), Z_WARN, 255);
        ztext(zf_meta, bt, W / 2, 28, on_warn(), 1);
        return;
    }
    if (cwd[0]) ztext(zf_small, path, 30, 34, Z_SUB, 0);
    if (*right) ztext(zf_small, right, W - 30 - indw, 34, nmarks ? Z_INK : Z_SUB, 2);
    if (in_boot() && !bl.rw && *right) draw_lock(W - 30 - indw - text_w(zf_small, right) - 18, 34, Z_SUB);   /* lucchetto grigio: sola lettura */
}

static const char *folder_title(char *buf, size_t n) {
    if (!cwd[0]) return L(S_ROOT_TITLE);
    if (in_trash()) return L(S_TRASH);
    if (in_zip()) { snprintf(buf, n, "%s", fo_base(zip_file)); return buf; }
    if (cur_vol >= 0 && !strcmp(cwd, vols[cur_vol].path)) return vol_label(cur_vol);
    const char *b = fo_base(cwd);
    snprintf(buf, n, "%s", *b ? b : "/");
    return buf;
}

static Uint32 b_since = 0, hint_until = 0, combo_t0 = 0, hint_unlock_until = 0;
static int h_l2 = 0, h_r2 = 0, h_y = 0, combo_done = 0;   /* L2+R2+Y tenuti premuti per sbloccare la scrittura sul boot */
static SDL_Color on_warn(void) { return (Z_WARN.r * 299 + Z_WARN.g * 587 + Z_WARN.b * 114) / 1000 > 140 ? ZHEX(0x111310) : ZHEX(0xf5f4ee); }
static void draw_lock(int x, int cy, SDL_Color c);
/* B alla radice: da quando e' premuto; suggerimento "tieni premuto" fino a hint_until */
static void draw_list(int legend) {
    char tb[300], cnt[32] = "";
    clampview();
    if (nent && cwd[0]) snprintf(cnt, sizeof cnt, "%d / %d", sel + 1, nent);
    zpanel(folder_title(tb, sizeof tb), cnt);
    top_strip();
    if (!nent) ztext(zf_row, L(S_EMPTY), W / 2, zp_y0 + 3 * ZROW_H, Z_SUB, 1);
    {   /* la placca scivola alla nuova riga e le righe scorrono (120 ms, curva out); si ridisegna solo finche' si muove */
        unsigned tn = SDL_GetTicks();
        if (seen_gen != list_gen) { seen_gen = list_gen; gl_snap(&g_sel, (float)sel * ZROW_H); gl_snap(&g_top, (float)top * ZROW_H); }
        int big = (   /* salti grandi: niente effetto */ top * ZROW_H - g_top.to > ZROWS * ZROW_H) || (g_top.to - top * ZROW_H > ZROWS * ZROW_H) || (sel * ZROW_H - g_sel.to > ZROWS * ZROW_H) || (g_sel.to - sel * ZROW_H > ZROWS * ZROW_H);
        int dur = big ? 0 : glide_ms;
        float vt = gl_to(&g_top, (float)top * ZROW_H, tn, dur), vs = gl_to(&g_sel, (float)sel * ZROW_H, tn, dur);
        if (gl_active(&g_top) || gl_active(&g_sel)) anim_moving = 1;
        list_clip = (SDL_Rect){zp_x, zp_y0, zp_w, ZROWS * ZROW_H};
        SDL_RenderSetClipRect(ren, &list_clip);
        int first = (int)(vt / ZROW_H), shift = (int)(vt + 0.5f);
        if (nent) zrr(zp_x + zp_pad / 2, zp_y0 + (int)(vs + 0.5f) - shift, zp_w - zp_pad, ZROW_H, ZU(14), Z_PILL, 255);
        int near = (int)(vs / ZROW_H + 0.5f);   /* la riga col colore "scelta" e' quella piu' vicina alla placca */
        for (int i = first; i < nent && i <= first + ZROWS; i++) draw_row(zp_y0 + i * ZROW_H - shift, i, i == near);
        SDL_RenderSetClipRect(ren, NULL);
    }
    if (nent > ZROWS) {   /* barra di scorrimento sottile sul bordo destro del pannello, e il triangolino "c'e' altro" */
        int bx = zp_x + zp_w - ZU(14) - 4, by = zp_y0, bh = ZROWS * ZROW_H;
        zrr(bx, by, 4, bh, 2, Z_LINE, 255);
        int th = bh * ZROWS / nent;
        if (th < 20) th = 20;
        int ty = by + (bh - th) * top / (nent - ZROWS);
        zrr(bx, ty, 4, th, 2, Z_SUB, 255);
        if (top > 0) zarrow(zp_y0 - 8, 1);
        if (top + ZROWS < nent) zarrow(zp_rule + 8, 0);
    }
    if (!legend) return;
    Uint32 now = SDL_GetTicks();
    if (!cwd[0]) {   /* radice: B va tenuto premuto; la barra compare dopo FILES_EXIT_BAR_MS e si riempie fino a FILES_EXIT_HOLD_MS */
        if (b_since && now - b_since >= FILES_EXIT_BAR_MS) {
            int pct = (int)(now - b_since - FILES_EXIT_BAR_MS) * 100 / (FILES_EXIT_HOLD_MS - FILES_EXIT_BAR_MS);
            if (pct > 100) pct = 100;
            zrr(W / 2 - 270, BH - 38, 540, 16, 8, Z_BADGE, 255);
            zrr(W / 2 - 270, BH - 38, 16 + (540 - 16) * pct / 100, 16, 8, Z_INK, 255);
        } else if (hint_until && now < hint_until) ztext(zf_meta, L(S_HINT_HOLD), W / 2, BH - 30, Z_SOFT, 1);
        else {
            if (nent && ents[sel].type == 4 && vols[ents[sel].vol].kind == 1) {   /* sulla SD 2: anche X Espelli */
                const char *k4[4] = {"A", "X", "B", "Start"}, *l4[4] = {L(S_K_OPEN), L(S_M_EJECT), L(S_K_HOLD), L(S_K_SETTINGS)};
                zlegend(zp_cy, k4, l4, 4);
            } else {
                const char *k[3] = {"A", "B", "Start"}, *l[3] = {L(S_K_OPEN), L(S_K_HOLD), L(S_K_SETTINGS)};
                zlegend(zp_cy, k, l, 3);
            }
        }
        return;
    }
    if (in_boot()) {
        if (bl.rw) {   /* scrivibile: legenda col colore di pericolo */
            const char *k[3] = {"A", "B", "X"}, *l[3] = {L(S_K_OPEN), L(S_K_BACK), L(S_K_ACTIONS)};
            leg_danger = 1; zlegend(zp_cy, k, l, 3); leg_danger = 0;
        } else if (combo_t0 && now - combo_t0 >= BL_BAR_AFTER_MS) {   /* barra di sblocco, in rosso */
            int pct = (int)(now - combo_t0 - BL_BAR_AFTER_MS) * 100 / (BL_HOLD_MS - BL_BAR_AFTER_MS);
            if (pct > 100) pct = 100;
            zrr(W / 2 - 270, BH - 38, 540, 16, 8, Z_BADGE, 255);
            zrr(W / 2 - 270, BH - 38, 16 + (540 - 16) * pct / 100, 16, 8, Z_WARN, 255);
        } else if (hint_unlock_until && now < hint_unlock_until) ztext(zf_meta, L(S_HINT_UNLOCK), W / 2, BH - 30, Z_WARN, 1);
        else {
            const char *k[4] = {"A", "B", "X", "L2+R2+Y"}, *l[4] = {L(S_K_OPEN), L(S_K_BACK), L(S_K_ACTIONS), L(S_K_UNLOCK)};
            zlegend(zp_cy, k, l, 4);
        }
        return;
    }
    if (in_zip()) {
        const char *kz[4] = {"A", "B", "X", "Start"}, *lz[4] = {L(S_K_OPEN), L(S_K_BACK), L(S_K_ACTIONS), L(S_K_SETTINGS)};
        zlegend(zp_cy, kz, lz, 4);
        return;
    }
    if (in_trash()) {   /* nel cestino A e X aprono le stesse Azioni: una voce sola */
        const char *k4[4] = {"A", "B", "Y", "Start"}, *l4[4] = {L(S_K_ACTIONS), nmarks ? L(S_K_CLEAR) : L(S_K_BACK), L(S_K_SELECT), L(S_K_SETTINGS)};
        zlegend(zp_cy, k4, l4, 4);
        return;
    }
    const char *k[5] = {"A", "B", "X", "Y", "Start"};
    const char *l[5] = {in_trash() ? L(S_K_ACTIONS) : L(S_K_OPEN), nmarks ? L(S_K_CLEAR) : L(S_K_BACK), L(S_K_ACTIONS), L(S_K_SELECT), L(S_K_SETTINGS)};
    zlegend(zp_cy, k, l, 5);
}

static int popup_row(int x, int y, int w, int foc, const char *label, const char *val, int enabled) {
    int h = 38;
    if (foc) zrr(x, y, w, h, ZU(14), Z_PILL, 255);
    SDL_Color tc = foc ? Z_PILLT : enabled ? Z_SOFT : Z_LINE;
    if (!enabled && !foc) tc = mixc(Z_SUB, Z_PANEL, 45);
    if (!enabled && foc) tc = mixc(Z_PILLT, Z_PILL, 45);
    ztext(zf_row, label, x + 18, y + h / 2, tc, 0);
    if (val && *val) ztext(zf_meta, val, x + w - 18, y + h / 2, foc ? mixc(Z_PILL, Z_PILLT, 72) : Z_SUB, 2);
    return h;
}

static int single_target(void) {   /* l'unico elemento scelto (o quello sotto il cursore), altrimenti -1 */
    if (!nent) return -1;
    if (!nmarks) return sel;
    if (nmarks != 1) return -1;
    for (int i = 0; i < nent; i++) if (marks[i]) return i;
    return -1;
}
static int target_count(void) { return nmarks ? nmarks : nent ? 1 : 0; }

/* "Aggiungi / Rimuovi dalla schermata iniziale": nella prima schermata agisce sulla scorciatoia sotto il cursore, altrimenti sulla cartella in cui sei */
/* la cartella che "Aggiungi alla schermata iniziale" fissa: quella sotto il cursore (o l'unica scelta); se non c'e', la cartella in cui si e' */
static void pin_target(char *out) {
    int i = single_target();
    if (cwd[0] && !in_trash() && !in_zip() && i >= 0 && ents[i].type == 0) join(out, cwd, ents[i].name);
    else snprintf(out, PATH_MAX, "%s", cwd);
}
static int pin_index(void) {
    if (!cwd[0]) return nent && ents[sel].type == 8 ? ents[sel].vol : -1;
    char t[PATH_MAX], c[PATH_MAX];
    pin_target(t);
    return fo_canon(t, c) == 0 ? sc_find(&sc, c) : -1;
}
static int menu_enabled(int id);
static void build_menu(void) {
    menu_n = 0;
    int ids[8] = {I_VIEW, I_COPY, I_CUT, I_PASTE, I_DELETE, I_NEWDIR, I_RENAME, I_SELALL};
    int tids[4] = {I_RESTORE, I_PURGE, I_EMPTY, I_SELALL};
    if (in_zip()) { menu_ids[menu_n++] = I_UNZIP; return; }
    if (!cwd[0]) {   /* prima schermata: "Espelli" sulla SD 2, "Rimuovi" sulle scorciatoie */
        menu_ids[menu_n++] = nent && ents[sel].type == 4 ? I_EJECT : I_PIN;
        return;
    }
    if (in_trash()) { for (int i = 0; i < 4; i++) menu_ids[menu_n++] = tids[i]; return; }
    for (int i = 0; i < 8; i++) {
        menu_ids[menu_n++] = ids[i];
        if (ids[i] == I_DELETE) { menu_ids[menu_n++] = I_ZIP; if (menu_enabled(I_UNZIP)) menu_ids[menu_n++] = I_UNZIP; }   /* gli zip stanno subito dopo Elimina, non in fondo */
    }
    menu_ids[menu_n++] = I_PIN;
}
static int menu_enabled(int id) {
    int t = target_count();
    if (id == I_RESTORE || id == I_PURGE) return t > 0;
    if (id == I_EMPTY) return ntr > 0;
    if (id == I_UNZIP) { if (in_zip()) return 1; int i = single_target(); return i >= 0 && t == 1 && ents[i].type == 1 && zp_is_zip_name(ents[i].name) && !cwd_ro && !in_boot(); }
    if (id == I_ZIP) return t > 0 && !cwd_ro && !in_boot() && !in_trash() && !in_zip();
    if (id == I_EJECT) return 1;
    if (id == I_PIN) return pin_index() >= 0 || (cwd[0] && !in_trash() && !in_zip() && ({ char pt[PATH_MAX]; pin_target(pt); sc_ok_target(pt); }));
    if (in_boot()) {   /* nel boot: solo Copia, Incolla/Sostituisci, Rinomina ed Elimina di un elemento, e solo se sbloccato */
        if (id == I_CUT || id == I_NEWDIR || id == I_SELALL) return 0;
        if (id == I_DELETE || id == I_RENAME) return bl.rw && t == 1;
        if (id == I_PASTE) return bl.rw && nclip > 0;
    }
    switch (id) {
    case I_VIEW: { int i = single_target(); return i >= 0 && ents[i].type == 1; }
    case I_COPY: return t > 0;
    case I_CUT: case I_DELETE: return t > 0 && !cwd_ro;
    case I_PASTE: return nclip > 0 && !cwd_ro;
    case I_NEWDIR: return !cwd_ro;
    case I_RENAME: return t == 1 && !cwd_ro;
    case I_SELALL: return nent > 0;
    }
    return 1;
}
static const char *menu_label(int id) {
    return id == I_VIEW ? L(S_M_VIEW) : id == I_COPY ? L(S_M_COPY) : id == I_CUT ? L(S_M_CUT) : id == I_PASTE ? L(S_M_PASTE) : id == I_DELETE ? L(S_M_DELETE) :
                          id == I_NEWDIR ? L(S_M_NEWDIR) : id == I_RENAME ? L(S_M_RENAME) : id == I_RESTORE ? L(S_M_RESTORE) : id == I_PURGE ? L(S_M_PURGE) : id == I_EMPTY ? L(S_M_EMPTY) : id == I_PIN ? (pin_index() >= 0 ? L(S_M_UNPIN) : L(S_M_PIN)) : id == I_EJECT ? L(S_M_EJECT) : id == I_ZIP ? L(S_M_ZIP) : id == I_UNZIP ? L(S_M_UNZIP) :
                          nmarks ? L(S_M_SELNONE) : L(S_M_SELALL);
}
static void draw_menu(void) {
    int w = 380, rows = menu_n;
    for (int i = 0; i < menu_n; i++) { int lw = text_w(zf_row, menu_label(menu_ids[i])) + 22 * 2 + 18 * 2 + 30; if (lw > w) w = lw; }   /* le voci lunghe allargano la finestra */
    if (w > 600) w = 600;
    int vis = rows < MENU_VIS ? rows : MENU_VIS;
    if (menu_sel < menu_top) menu_top = menu_sel;
    if (menu_sel >= menu_top + vis) menu_top = menu_sel - vis + 1;
    if (menu_top < 0 || menu_top > rows - vis) menu_top = menu_top < 0 ? 0 : rows - vis;
    int h = 84 + vis * 38 + 22, x = (W - w) / 2, y = (BH - h) / 2;
    zy_popup(L(S_M_TITLE), w, h, y);
    if (menu_top > 0) zarrow(y + 72, 1);
    if (menu_top + vis < rows) zarrow(y + h - 14, 0);
    for (int i = menu_top; i < menu_top + vis; i++) {
        int id = menu_ids[i];
        const char *lab = menu_label(id);
        char v[24] = "";
        if (id == I_PASTE && nclip) snprintf(v, sizeof v, "%d", nclip);
        if ((id == I_COPY || id == I_CUT || id == I_DELETE || id == I_RESTORE || id == I_PURGE || id == I_ZIP) && nmarks) snprintf(v, sizeof v, "%d", nmarks);
        popup_row(x + 22, y + 80 + (i - menu_top) * 38, w - 44, i == menu_sel, lab, v, menu_enabled(id));
    }
    const char *k[2] = {"A", "B"}, *l[2] = {L(S_K_OK), L(S_K_BACK)};
    zlegend(zp_cy, k, l, 2);
}

static void draw_confirm(void) {
    int h = cf_danger || strlen(cf_text) > 56 ? 262 : 220, y = (BH - h) / 2, x = (W - 480) / 2 + 26, bw = (480 - 52 - 14) / 2, bh = 42, by = y + h - bh - 26;
    pop_danger = cf_danger;
    zy_popup(cf_title, 480, h, y);
    pop_danger = 0;
    zwrap(zf_meta, cf_text, W / 2, y + 78, 410, 4, 28, Z_SUB, 1);
    const char *w[2] = {L(S_K_CANCEL), cf_word};
    for (int i = 0; i < 2; i++) {
        int bx = x + i * (bw + 14), foc = cf_sel == i;
        int dng = cf_danger && i == 1;   /* il pulsante che conferma, nel boot, e' rosso */
        zrr(bx, by, bw, bh, ZU(28), dng && foc ? Z_WARN : foc ? Z_PILL : Z_BADGE, 255);
        SDL_Color tc = dng && foc ? on_warn() : foc ? Z_PILLT : (i == 1 && cf_lose) ? Z_WARN : Z_SOFT;
        int tw = text_w(zf_meta, w[i]), gx = bx + (bw - tw - (i == 0 ? 28 : 0)) / 2;
        if (i == 0) { zrr(gx, by + bh / 2 - 10, 20, 20, 10, foc ? mixc(Z_PILL, Z_PILLT, 25) : Z_PANEL, 255); ztext(zf_tiny, "B", gx + 10, by + bh / 2, foc ? Z_PILLT : Z_SUB, 1); gx += 28; }
        ztext(zf_meta, w[i], gx, by + bh / 2, tc, 0);
    }
}

static void draw_msg(void) {
    int lines_h = 24;
    int h = msg_warn ? 190 : 120, y = (BH - h) / 2;
    zy_popup(NULL, 480, h, y);
    char mt[200]; snprintf(mt, sizeof mt, "%s", msg_title); fit(zf_head, mt, 440);   /* un titolo lungo non esce dal riquadro */
    ztext(zf_head, mt, W / 2, y + 40, msg_warn ? Z_WARN : Z_TEXT, 1);
    zwrap(zf_meta, msg_text, W / 2, y + 66, 420, msg_warn ? 4 : 2, lines_h, Z_SUB, 1);
    if (msg_warn) { const char *k[1] = {"B"}, *l[1] = {L(S_K_CLOSE)}; zlegend(zp_cy, k, l, 1); }
}

/* tastiera */
static void draw_kbd(void) {
    set_color(Z_BG);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_RenderClear(ren);
    ztext(zf_head, kb_rename ? L(S_T_RENAME) : L(S_T_NEWDIR), W / 2, ZU(66), Z_SOFT, 1);
    zrr(40, 66, 560, 44, ZU(14), Z_LINE, 255);
    zrr(42, 68, 556, 40, ZU(14) - 1, Z_PANEL, 255);
    char shown[300];
    snprintf(shown, sizeof shown, "%s", kb_buf);
    fit_left(zf_row, shown, 520);
    int tw = ztext(zf_row, shown, 58, 88, Z_TEXT, 0);
    fill(58 + tw + 2, 76, 2, 24, Z_INK);
    int cw = 54, ch = 50, gap = 5, x0 = (W - (10 * cw + 9 * gap)) / 2, y0 = 124;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 10; c++) {
            char cell[8];
            utf8_cells(KB[kb_layer][r], c, cell);
            int foc = kb_r == r && kb_c == c, x = x0 + c * (cw + gap), y = y0 + r * (ch + gap);
            zrr(x, y, cw, ch, ZU(14), foc ? Z_PILL : Z_PANEL, 255);
            ztext(zf_row, cell, x + cw / 2, y + ch / 2, foc ? Z_PILLT : Z_SOFT, 1);
        }
    const char *bl[4] = {L(S_K_SHIFT), L(S_K_SPACE), L(S_K_CANCEL), L(S_K_OK)};
    int bw = (10 * cw + 9 * gap - 3 * 8) / 4, by = y0 + 4 * (ch + gap) + 8;
    for (int c = 0; c < 4; c++) {
        int foc = kb_r == 4 && kb_c == c, x = x0 + c * (bw + 8);
        zrr(x, by, bw, ch, ZU(14), foc ? Z_PILL : c == 3 ? Z_BADGE : Z_PANEL, 255);
        ztext(zf_meta, bl[c], x + bw / 2, by + ch / 2, foc ? Z_PILLT : Z_SOFT, 1);
    }
    const char *k[5] = {"A", "B", "X", "Y", "Start"};
    const char *l[5] = {L(S_K_TYPE), L(S_K_ERASE), L(S_K_SHIFT), L(S_K_SPACE), L(S_K_OK)};
    zlegend(450, k, l, 5);
}

static const char *theme_label(int m) { return m == 0 ? L(S_T_AUTO) : m == 1 ? L(S_T_LIGHT) : m == 2 ? L(S_T_DARK) : L(S_T_CARTONE); }
static void zrow(int slot, int foc, const char *lab, const char *val) {
    int y = zp_y0 + slot * ZROW_H, cy = y + ZROW_H / 2;
    if (foc) zrr(zp_x + zp_pad / 2, y, zp_w - zp_pad, ZROW_H, ZU(14), Z_PILL, 255);
    ztext(zf_row, lab, zp_x + zp_pad, cy, foc ? Z_PILLT : Z_SOFT, 0);
    if (val) ztext(zf_row, val, zp_x + zp_w - zp_pad, cy, foc ? mixc(Z_PILL, Z_PILLT, 72) : Z_SUB, 2);
}
/* Informazioni: stessa impostazione per ogni app (icona, nome e versione, descrizione, autore e licenza, nota) */
static SDL_Texture *about_icon = NULL;
static void draw_about(void) {   /* stessa finestra delle altre schermate (zpanel); contenuti come nell'About del Toolbox */
    char v[80], p[PATH_MAX + 16];
    zpanel(L(S_ABOUT), "");
    if (!about_icon) {
        snprintf(p, sizeof p, "%s/icon.png", appdir);
        SDL_Surface *su = IMG_Load(p);
        if (su) { about_icon = SDL_CreateTextureFromSurface(ren, su); SDL_FreeSurface(su); if (about_icon) SDL_SetTextureBlendMode(about_icon, SDL_BLENDMODE_BLEND); }
    }
    int cx = W / 2, y0 = zp_y0 + 2;
    if (about_icon) { SDL_Rect r = {cx - 40, y0, 80, 80}; SDL_RenderCopy(ren, about_icon, NULL, &r); }
    snprintf(v, sizeof v, L(S_ABOUT_VER), version);
    ztext(zf_meta, v, cx, y0 + 106, Z_TEXT, 1);
    ztext(zf_small, L(S_ABOUT_D1), cx, y0 + 138, Z_SUB, 1);
    ztext(zf_meta, L(S_ABOUT_BY), cx, y0 + 180, Z_TEXT, 1);
    ztext(zf_tiny, "github.com/JostenSyon", cx, y0 + 206, Z_SUB, 1);
    const char *k[1] = {"B"}, *l[1] = {L(S_K_BACK)};
    zlegend(zp_cy, k, l, 1);
}
static void draw_settings(void) {
    char v[40];
    snprintf(v, sizeof v, "ZManager %s", version);
    zpanel(L(S_SETTINGS), v);
    zrow(0, st_sel == 0, L(S_THEME), theme_label(theme_mode));
    zrow(1, st_sel == 1, L(S_LANG), lang_cfg == 0 ? L(S_L_AUTO) : lang_cfg == 1 ? "English" : "Italiano");
    zrow(2, st_sel == 2, L(S_HIDDEN), show_hidden ? L(S_H_SHOW) : L(S_H_HIDE));
    zrow(3, st_sel == 3, L(S_SET_TRASH), fo_trash_on ? L(S_ON) : L(S_OFF));
    zrow(4, st_sel == 4, L(S_SET_AUTO), trash_auto ? L(S_ON) : L(S_OFF_PLAIN));
    zrow(5, st_sel == 5, L(S_ABOUT), "");
    const char *k[2] = {"A", "B"}, *l[2] = {L(S_K_CHANGE), L(S_K_BACK)};
    zlegend(zp_cy, k, l, 2);
}

static void draw_screen(void) {
    anim_moving = 0;
    int tall = (mode == MD_LIST || mode == MD_MENU || mode == MD_CONFIRM) && cv_h > H;   /* la lista usa tutta l'altezza: piu' righe */
    cv_box = tall ? cv_box_t : cv_box_c; BH = cv_box.h;
    zrows = 6 + (BH - H) / ZROW_H;
    SDL_RenderSetViewport(ren, &cv_box);
    if (mode == MD_VIEW) draw_view();
    else if (mode == MD_IMG) draw_img();
    else if (mode == MD_KBD) draw_kbd();
    else if (mode == MD_SETTINGS) draw_settings();
    else if (mode == MD_ABOUT) draw_about();
    else {
        draw_list(mode == MD_LIST && !msg_on);
        if (mode == MD_MENU) draw_menu();
        else if (mode == MD_CONFIRM) draw_confirm();
    }
    if (msg_on) draw_msg();
}


/* ---------- visualizzatore di testo ---------- */
static char *vtxt = NULL;
static size_t vlen = 0, vnext = 0, *vstart = NULL, *vend = NULL;
static int vnl = 0, vcap = 0, vdone = 0, vtop = 0, vtrunc = 0;
static char vname[256];
#define V_X 45
#define V_W 530
#define V_LH 22
#define V_PY 46
#define V_PH 388
#define V_TY (V_PY + 62)
#define V_LINES ((V_PH - 62 - 12) / V_LH)

static void view_close(void) {
    free(vtxt); free(vstart); free(vend);
    vtxt = NULL; vstart = vend = NULL; vlen = vnext = 0; vnl = vcap = vdone = vtop = 0;
}
/* la riga a video che comincia a p: dove finisce il testo (*end) e dove comincia la prossima (*next); a capo a parola, senza perdere i rientri */
static void vwrap(size_t p, size_t *end, size_t *next) {
    size_t e = p;
    while (e < vlen && vtxt[e] != '\n') e++;
    size_t seg = e - p, nl = e < vlen ? e + 1 : vlen;
    if (!seg) { *end = p; *next = nl; return; }
    size_t win = seg > 256 ? 256 : seg;
    while (win < seg && ((unsigned char)vtxt[p + win] & 0xC0) == 0x80) win--;
    char buf[300];
    memcpy(buf, vtxt + p, win); buf[win] = 0;
    if (win == seg && text_w(zf_small, buf) <= V_W) { *end = e; *next = nl; return; }
    size_t lastsp = 0;
    for (size_t i = 1; i < win; i++) {
        if (buf[i] != ' ') continue;
        char c = buf[i]; buf[i] = 0;
        int w = text_w(zf_small, buf);
        buf[i] = c;
        if (w > V_W) break;
        lastsp = i;
    }
    if (lastsp) {
        size_t en = lastsp, nx = p + lastsp;
        while (en > 0 && buf[en - 1] == ' ') en--;
        while (nx < vlen && vtxt[nx] == ' ') nx++;
        *end = p + en; *next = nx;
        return;
    }
    size_t fit = 0;   /* nessuno spazio che ci sta: si spezza dove finisce lo spazio */
    for (size_t i = 1; i <= win; i++) {
        if (i < win && ((unsigned char)buf[i] & 0xC0) == 0x80) continue;
        char c = buf[i]; buf[i] = 0;
        int w = text_w(zf_small, buf);
        buf[i] = c;
        if (w > V_W) break;
        fit = i;
    }
    if (!fit) { fit = 1; while (fit < win && ((unsigned char)buf[fit] & 0xC0) == 0x80) fit++; }
    *end = p + fit; *next = p + fit;
}
static void vensure(int n) {   /* calcola le righe a video fino alla n-esima (si fa solo quello che serve: il file puo' essere lungo) */
    while (vnl <= n && !vdone) {
        size_t st = vnl ? vnext : 0, en, nx;
        if (st >= vlen) { vdone = 1; break; }
        if (vnl == vcap) {
            vcap = vcap ? vcap * 2 : 512;
            vstart = realloc(vstart, (size_t)vcap * sizeof *vstart);
            vend = realloc(vend, (size_t)vcap * sizeof *vend);
            if (!vstart || !vend) { vdone = 1; break; }
        }
        vwrap(st, &en, &nx);
        vstart[vnl] = st; vend[vnl] = en; vnext = nx; vnl++;
        if (nx >= vlen) vdone = 1;
    }
}
static int is_img_name(const char *n) {
    const char *dot = strrchr(n, '.');
    if (!dot || dot == n) return 0;
    return !strcasecmp(dot, ".png") || !strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg") || !strcasecmp(dot, ".bmp") || !strcasecmp(dot, ".gif");
}
static void open_view(int idx) {
    if (is_img_name(ents[idx].name)) { open_img(idx); return; }
    char path[PATH_MAX];
    join(path, cwd, ents[idx].name);
    char *b; size_t l; int tr;
    int rc = tv_load(path, &b, &l, &tr);
    if (rc == -2) { notice(L(S_V_CANT), L(S_V_BINARY), 1); return; }
    if (rc != 0) { char r[120]; errno_text(errno, r, sizeof r); char t[300]; snprintf(t, sizeof t, L(S_E_FAILED), ents[idx].name, r); notice(L(S_V_CANT), t, 1); return; }
    view_close();
    vtxt = b; vlen = l; vtrunc = tr;
    snprintf(vname, sizeof vname, "%s", ents[idx].name);
    vensure(V_LINES * 2);
    gl_snap(&g_view, 0);
    mode = MD_VIEW;
}
static int view_pct(void) {
    if (!vlen) return 100;
    int last = vtop + V_LINES - 1;
    if (last >= vnl - 1 && vdone) return 100;
    if (last >= vnl) last = vnl - 1;
    if (last < 0) return 100;
    int p = (int)((double)vend[last] * 100.0 / (double)vlen);
    return p > 100 ? 100 : p;
}
static void view_scroll(int d) {   /* d righe (negativo = su); si ferma quando l'ultima riga e' in fondo */
    if (d < 0) { vtop += d; if (vtop < 0) vtop = 0; return; }
    vensure(vtop + d + V_LINES);
    int maxtop = vnl - V_LINES;
    if (maxtop < 0) maxtop = 0;
    vtop += d;
    if (vtop > maxtop) vtop = maxtop;
}
static void draw_view(void) {
    int px = 15, pw = 610, rad = ZU(28), fr = ZU(3);
    set_color(Z_BG);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_RenderClear(ren);
    for (int k = 3; k >= 1; k--) zrr(px - k, V_PY + 2 + k, pw + 2 * k, V_PH, rad + k, RGB(0, 0, 0), z_dark ? 20 : 7);
    zrr(px, V_PY, pw, V_PH, rad, Z_LINE, 255);
    zrr(px + fr, V_PY + fr, pw - 2 * fr, V_PH - 2 * fr, rad - fr, Z_PANEL, 255);
    char t[300];
    snprintf(t, sizeof t, "%s", vname);
    fit(zf_head, t, pw - 80);
    ztext(zf_head, t, px + pw / 2, V_PY + 30, Z_SOFT, 1);
    fill(px + 30, V_PY + 52, pw - 60, 2, Z_LINE);
    vensure(vtop + V_LINES + 1);
    float vv = gl_to(&g_view, (float)vtop * V_LH, SDL_GetTicks(), glide_ms);   /* scorrimento di riga fluido, come le liste */
    if (gl_active(&g_view)) anim_moving = 1;
    int vfirst = (int)(vv / V_LH), vshift = (int)(vv + 0.5f);
    SDL_Rect vclip = {px + fr, V_TY, pw - 2 * fr - 30, V_LINES * V_LH};
    SDL_RenderSetClipRect(ren, &vclip);
    for (int r = 0; vfirst + r < vnl && r <= V_LINES; r++) {
        int i = vfirst + r;
        char ln[400];
        size_t n = vend[i] - vstart[i];
        if (n > sizeof ln - 1) n = sizeof ln - 1;
        memcpy(ln, vtxt + vstart[i], n); ln[n] = 0;
        ztext(zf_small, ln, V_X, V_TY + i * V_LH - vshift + V_LH / 2, Z_TEXT, 0);
    }
    SDL_RenderSetClipRect(ren, NULL);
    if (vnl > V_LINES || !vdone) {   /* barra di scorrimento sul bordo destro, in proporzione ai byte */
        int bx = px + pw - 22, by = V_TY, bh = V_LINES * V_LH;
        zrr(bx, by, 4, bh, 2, Z_LINE, 255);
        int last = vtop + V_LINES - 1; if (last >= vnl) last = vnl - 1;
        double a = vnl ? (double)vstart[vtop] / (double)vlen : 0, b2 = vnl ? (double)vend[last] / (double)vlen : 1;
        int ty = by + (int)(a * bh), th = (int)((b2 - a) * bh);
        if (th < 16) th = 16;
        if (ty + th > by + bh) ty = by + bh - th;
        zrr(bx, ty, 4, th, 2, Z_SUB, 255);
    }
    char st[80];
    snprintf(st, sizeof st, L(S_V_LINE), vtop + 1, view_pct());
    ztext(zf_small, st, W - 30, 24, Z_SUB, 2);
    if (vtrunc) ztext(zf_small, L(S_V_TRUNC), 30, 24, Z_SUB, 0);
    const char *k[2] = {"B", "L1/R1"}, *l[2] = {L(S_K_CLOSE), L(S_K_PAGE)};
    zlegend(452, k, l, 2);
}

/* ---------- immagini ---------- */
#define IMG_MAX_BYTES (24L * 1024 * 1024)   /* oltre, non si apre: la console ha poca memoria */
#define IMG_MAX_SIDE 2048                   /* le immagini piu' grandi si riducono prima di mandarle alla GPU */
static SDL_Texture *itex = NULL;
static int iw = 0, ih = 0, iidx = -1;
static void img_close(void) { if (itex) { SDL_DestroyTexture(itex); itex = NULL; } iw = ih = 0; }
static int img_load(int idx) {   /* 0 ok; altrimenti mostra l'avviso e lascia lo stato com'era */
    char path[PATH_MAX];
    join(path, cwd, ents[idx].name);
    struct stat sb;
    if (stat(path, &sb) != 0 || !S_ISREG(sb.st_mode)) { notice(L(S_V_CANT), L(S_I_BAD), 1); return -1; }
    if (sb.st_size > IMG_MAX_BYTES) { notice(L(S_V_CANT), L(S_I_BIG), 1); return -1; }
    SDL_Surface *su = IMG_Load(path);
    if (!su) { notice(L(S_V_CANT), L(S_I_BAD), 1); return -1; }
    int w = su->w, h = su->h;
    if (w > IMG_MAX_SIDE || h > IMG_MAX_SIDE) {
        int m = w > h ? w : h;
        int nw = (int)((long long)w * IMG_MAX_SIDE / m), nh = (int)((long long)h * IMG_MAX_SIDE / m);
        if (nw < 1) nw = 1;
        if (nh < 1) nh = 1;
        SDL_Surface *sm = SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, SDL_PIXELFORMAT_ARGB8888);
        if (sm) { SDL_SetSurfaceBlendMode(su, SDL_BLENDMODE_NONE); SDL_BlitScaled(su, NULL, sm, NULL); SDL_FreeSurface(su); su = sm; }
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_Texture *t = SDL_CreateTextureFromSurface(ren, su);
    SDL_FreeSurface(su);
    if (!t) { notice(L(S_V_CANT), L(S_I_BAD), 1); return -1; }
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    img_close();
    itex = t; iw = w; ih = h; iidx = idx;
    snprintf(vname, sizeof vname, "%s", ents[idx].name);
    return 0;
}
static void open_img(int idx) { if (img_load(idx) == 0) mode = MD_IMG; }
static void img_step(int dir) {   /* immagine precedente/successiva della cartella, in giro */
    for (int n = 1; n < nent; n++) {
        int i = ((iidx + dir * n) % nent + nent) % nent;
        if (ents[i].type == 1 && is_img_name(ents[i].name)) { if (img_load(i) == 0) sel = i; return; }
    }
}
static void draw_img(void) {
    int px = 15, pw = 610, rad = ZU(28), fr = ZU(3);
    set_color(Z_BG);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_RenderClear(ren);
    for (int k = 3; k >= 1; k--) zrr(px - k, V_PY + 2 + k, pw + 2 * k, V_PH, rad + k, RGB(0, 0, 0), z_dark ? 20 : 7);
    zrr(px, V_PY, pw, V_PH, rad, Z_LINE, 255);
    zrr(px + fr, V_PY + fr, pw - 2 * fr, V_PH - 2 * fr, rad - fr, Z_PANEL, 255);
    char t[300];
    snprintf(t, sizeof t, "%s", vname);
    fit(zf_head, t, pw - 80);
    ztext(zf_head, t, px + pw / 2, V_PY + 30, Z_SOFT, 1);
    fill(px + 30, V_PY + 52, pw - 60, 2, Z_LINE);
    int ax = px + 30, ay = V_TY + 2, aw = pw - 60, ah = V_PH - 62 - 14;   /* area dell'immagine */
    if (itex && iw > 0 && ih > 0) {
        double sc = (double)aw / iw, sc2 = (double)ah / ih;
        if (sc2 < sc) sc = sc2;
        if (sc > 1.0) sc = 1.0;   /* le piccole restano piccole, niente sfocatura */
        int dw = (int)(iw * sc + 0.5), dh = (int)(ih * sc + 0.5);
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        SDL_Rect d = {ax + (aw - dw) / 2, ay + (ah - dh) / 2, dw, dh};
        SDL_RenderCopy(ren, itex, NULL, &d);
    }
    int ni = 0, pos = 0;
    for (int i = 0; i < nent; i++) if (ents[i].type == 1 && is_img_name(ents[i].name)) { ni++; if (i == iidx) pos = ni; }
    char st[80];
    snprintf(st, sizeof st, "%d × %d · %d/%d", iw, ih, pos, ni);
    ztext(zf_small, st, W - 30, 24, Z_SUB, 2);
    const char *k[2] = {"B", "L1/R1"}, *l[2] = {L(S_K_CLOSE), L(S_K_IMGNAV)};
    zlegend(452, k, l, 2);
}

/* ---------- avanzamento ---------- */
static const char *prog_title = "";
static int prog_kind = 0;   /* 0 copia, 1 sposta, 2 elimina */
static int shot_pct = -1;
static void save_shot(void);

static void draw_progress(fo_ctx *c, int pct) {
    set_color(Z_BG);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_RenderClear(ren);
    ztext(zf_head, prog_title, W / 2, ZU(66), Z_SOFT, 1);
    char nm[300];
    snprintf(nm, sizeof nm, "%s", c->cur);
    fit(zf_title, nm, W - 120);
    ztext(zf_title, nm, W / 2, 222, Z_TEXT, 1);
    int bx = ZU(90), bw = ZU(934) - bx, by = ZU(572), bh = ZU(18);
    if (prog_kind == 3) {   /* zip: una barra per il file in corso (sopra) e una per il lavoro intero (sotto) */
        int fy = ZU(470), fp = c->ftotal > 0 ? (int)(c->fdone * 100 / c->ftotal) : 100;
        if (fp < 0) fp = 0; if (fp > 100) fp = 100;
        int fh = bh * 2 / 3;   /* piu' sottile: e' la barra del singolo file */
        zrr(bx, fy + (bh - fh) / 2, bw, fh, fh / 2, Z_TRACK, 255);
        if (fp > 0) zrr(bx, fy + (bh - fh) / 2, bw * fp / 100 < fh ? fh : bw * fp / 100, fh, fh / 2, Z_INK, 255);
        char fl[60], fs[24], ft[24], fpc[8]; fmt_size(c->fdone > 0 ? c->fdone : 0, fs, sizeof fs); fmt_size(c->ftotal, ft, sizeof ft);
        if (c->ftotal > 0) snprintf(fl, sizeof fl, "%s / %s", fs, ft); else fl[0] = 0;
        snprintf(fpc, sizeof fpc, "%d%%", fp);
        ztext(zf_meta, fl, bx, ZU(520), Z_SUB, 0);
        ztext(zf_meta, fpc, bx + bw, ZU(520), Z_SUB, 2);
    }
    zrr(bx, by, bw, bh, bh / 2, Z_TRACK, 255);
    if (pct > 0) zrr(bx, by, bw * pct / 100 < bh ? bh : bw * pct / 100, bh, bh / 2, Z_INK, 255);
    char b[200], a[60], pc[8];
    snprintf(a, sizeof a, L(S_OF), c->items_done < c->items_total ? c->items_done + 1 : c->items_total, c->items_total);
    if (prog_kind != 2 && prog_kind != 3 && c->total > 0) { char s1[24], s2[24]; fmt_size(c->done, s1, sizeof s1); fmt_size(c->total, s2, sizeof s2); snprintf(b, sizeof b, "%s · %s / %s", a, s1, s2); }
    else snprintf(b, sizeof b, "%s", a);
    snprintf(pc, sizeof pc, "%d%%", pct);
    fit(zf_meta, b, bw - 90);
    ztext(zf_meta, b, bx, ZU(626), Z_SUB, 0);
    ztext(zf_meta, pc, bx + bw, ZU(626), Z_SUB, 2);
    const char *k[1] = {"B"}, *l[1] = {L(S_K_CANCEL)};
    if (pct < 100) zlegend(450, k, l, 1);
}
static int prog_pct(fo_ctx *c) {
    long long p = c->total > 0 ? c->done * 100 / c->total : 0;
    return p < 0 ? 0 : p > 100 ? 100 : (int)p;
}
static Uint32 prog_last = 0;
static int ui_progress(fo_ctx *c) {   /* chiamata dopo ogni pezzo: ridisegna al massimo 12 volte al secondo e guarda se premi B */
    Uint32 now = SDL_GetTicks();
    int pct = prog_pct(c);
    if (shot_pct >= 0 && pct >= shot_pct) { draw_progress(c, pct); save_shot(); exit(0); }
    if (now - prog_last < 80) return 0;
    prog_last = now;
    draw_progress(c, pct);
    SDL_RenderPresent(ren);
    SDL_Event ev;
    int cancel = 0;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) cancel = 1;
        else if (ev.type == SDL_KEYDOWN && !ev.key.repeat && ev.key.keysym.sym == SDLK_ESCAPE) cancel = 1;
    }
    return cancel;
}
/* Le operazioni lunghe girano in un thread: la grafica continua a ridisegnarsi (un file grosso da eliminare o il sync finale non la bloccano).
 * Il thread non tocca SDL: aggiorna solo il contesto, qui si legge e si disegna. B annulla. Con FILES_SHOT (prove) si resta sul percorso senza thread. */
typedef struct { int (*fn)(void *); void *arg; volatile int rc, done; } BgJob;
static volatile int bg_cancel = 0;
static int bg_cb(fo_ctx *c) { (void)c; return bg_cancel; }
static void *bg_main(void *p) { BgJob *j = p; j->rc = j->fn(j->arg); j->done = 1; return NULL; }
static int bg_run(fo_ctx *c, int (*fn)(void *), void *arg) {
    if (getenv("FILES_SHOT")) return fn(arg);
    BgJob j = {fn, arg, 0, 0};
    c->cb = bg_cb; bg_cancel = 0;
    pthread_t th;
    if (pthread_create(&th, NULL, bg_main, &j) != 0) { c->cb = NULL; return fn(arg); }   /* senza thread: si lavora e basta */
    while (!j.done) {
        draw_progress(c, prog_pct(c));
        SDL_RenderPresent(ren);
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) bg_cancel = 1;
            else if (ev.type == SDL_KEYDOWN && !ev.key.repeat && ev.key.keysym.sym == SDLK_ESCAPE) bg_cancel = 1;
        }
        SDL_Delay(30);
    }
    pthread_join(th, NULL);
    return j.rc;
}
typedef struct { fo_ctx *c; fo_item *items; int n; const char *dir; int cut; } PasteJob;
static int job_paste(void *a) { PasteJob *j = a; return fo_run_paste(j->c, j->items, j->n, j->dir, j->cut); }
typedef struct { fo_ctx *c; const char *const *ps; int n; } DelJob;
static int job_delete(void *a) { DelJob *j = a; return fo_delete(j->c, j->ps, j->n); }
typedef struct { fo_ctx *c; fo_trash_item *v; int n; } PurgeJob;
static int job_purge(void *a) { PurgeJob *j = a; return fo_trash_purge(j->c, j->v, j->n); }
typedef struct { fo_ctx *c; const char *dir; const char *const *names; int n; char *fin; size_t fn; } ZipJob;
static int job_zip(void *a) { ZipJob *j = a; return zp_compress(j->c, j->dir, j->names, j->n, j->fin, j->fn); }
typedef struct { fo_ctx *c; const char *zip; char *fin; size_t fn; int *skipped; } UnzipJob;
static int job_unzip(void *a) { UnzipJob *j = a; return zp_extract(j->c, j->zip, j->fin, j->fn, j->skipped); }

static void finish_progress(fo_ctx *c) {   /* a fine operazione la barra arriva al 100% e ci resta un attimo */
    c->done = c->total;
    if (!c->total) c->total = 1, c->done = 1;
    if (getenv("FILES_SHOT")) return;
    Uint32 t0 = SDL_GetTicks();
    while (SDL_GetTicks() - t0 < 450) { SDL_PumpEvents(); draw_progress(c, 100); SDL_RenderPresent(ren); SDL_Delay(50); }
}

/* ---------- messaggi d'errore ---------- */
static void errno_text(int e, char *o, size_t n) {
    snprintf(o, n, "%s", e == ENOENT ? L(S_E_ERR_NOENT) : (e == EACCES || e == EPERM) ? L(S_E_ERR_PERM) : e == EROFS ? L(S_E_ERR_RO) : e == EIO ? L(S_E_ERR_IO) : strerror(e));
}
static void show_error(fo_ctx *c) {
    char t[700] = "", nm[300], s1[24], s2[24];
    snprintf(nm, sizeof nm, "%s", fo_base(c->errpath));
    char cpe[PATH_MAX];
    int inb = c->errpath[0] && fo_canon(c->errpath, cpe) == 0 && fo_in_boot(cpe);
    switch (c->code) {
    case FO_P_ROOT: case FO_P_OUTSIDE: snprintf(t, sizeof t, "%s", inb ? L(S_E_LOCKED) : L(S_E_ROOT)); break;
    case FO_BOOT_RULE: snprintf(t, sizeof t, "%s", L(S_E_BOOTRULE)); break;
    case FO_BACKUP: snprintf(t, sizeof t, "%s", L(S_E_BACKUP)); break;
    case FO_ZIP_FAIL: { char r[300]; snprintf(r, sizeof r, "%s", c->errpath[0] ? c->errpath : "?"); snprintf(t, sizeof t, L(S_E_ZIPFAIL), "zip", r); break; }
    case FO_ZIP_UNSAFE: snprintf(t, sizeof t, "%s", L(S_E_ZIPUNSAFE)); break;
    case FO_ZIP_BIG: snprintf(t, sizeof t, "%s", L(S_E_ZIPBIG)); break;
    case FO_NOZIP: snprintf(t, sizeof t, "%s", L(S_E_NOZIP)); break;
    case FO_P_TRASH: snprintf(t, sizeof t, "%s", L(S_E_TRASH)); break;
    case FO_NOORIG: snprintf(t, sizeof t, L(S_E_NOORIG), nm); break;
    case FO_TRASHFAIL: { char r[120]; errno_text(c->err, r, sizeof r); snprintf(t, sizeof t, L(S_E_TRASHFAIL), nm, r); break; }
    case FO_P_CARD: snprintf(t, sizeof t, "%s", L(S_E_CARD)); break;
    case FO_P_SYSTEM: snprintf(t, sizeof t, "%s", L(S_E_SYSTEM)); break;
    case FO_P_USER: snprintf(t, sizeof t, "%s", L(S_E_USER)); break;
    case FO_INSIDE: snprintf(t, sizeof t, "%s", L(S_E_INSIDE)); break;
    case FO_TYPE: snprintf(t, sizeof t, "%s", L(S_E_TYPE)); break;
    case FO_SPACE: fmt_size(c->need, s1, sizeof s1); fmt_size(c->have, s2, sizeof s2); snprintf(t, sizeof t, L(S_E_SPACE), s1, s2); break;
    case FO_NAME: snprintf(t, sizeof t, "%s", L(S_E_NAME)); break;
    case FO_EXISTS: snprintf(t, sizeof t, L(S_E_EXISTS), nm); break;
    case FO_CANCEL: snprintf(t, sizeof t, "%s", L(S_E_CANCEL)); break;
    case FO_SPECIAL: snprintf(t, sizeof t, L(S_E_SPECIAL), nm); break;
    case FO_TOODEEP: snprintf(t, sizeof t, "%s", L(S_E_DEEP)); break;
    case FO_NOTHING: case FO_SAME: snprintf(t, sizeof t, "%s", L(S_E_NOTHING)); break;
    default: { char r[120]; errno_text(c->err, r, sizeof r); snprintf(t, sizeof t, L(S_E_FAILED), nm, r); }
    }
    notice(L(S_E_TITLE), t, 1);
}

/* ---------- operazioni ---------- */
static int collect(char (**paths)[PATH_MAX], int *n, char *first) {   /* percorsi degli elementi scelti (o di quello sotto il cursore) */
    int cnt = target_count();
    *paths = malloc((size_t)(cnt ? cnt : 1) * PATH_MAX);
    if (!*paths) return -1;
    int k = 0;
    for (int i = 0; i < nent; i++)
        if ((nmarks && marks[i]) || (!nmarks && i == sel)) { join((*paths)[k++], cwd, ents[i].name); if (k == 1 && first) snprintf(first, 256, "%s", ents[i].name); }
    *n = k;
    return 0;
}
static void reload(const char *focus) {
    int os = sel, ot = top;
    if (load_dir(cwd) != 0) { cwd[0] = 0; cur_vol = -1; load_dir(cwd); }
    sel = os; top = ot;
    if (focus && *focus) focus_name(focus); else clampview();
}
static void do_copy_cut(int cut) {
    char (*p)[PATH_MAX]; int n;
    if (collect(&p, &n, NULL) || !n) { free(p); return; }
    free(clip); clip = p; nclip = n; clip_cut = cut;
    for (int i = 0; i < nent; i++) marks[i] = 0;
    nmarks = 0;
    char t[80]; snprintf(t, sizeof t, L(S_N_READY), n);
    notice(cut ? L(S_M_CUT) : L(S_M_COPY), t, 0);
}

static int run_paste(int overwrite) {   /* ritorna 1 se e' finita bene */
    fo_ctx c;
    memset(&c, 0, sizeof c);
    fo_item *items = malloc((size_t)nclip * sizeof *items);
    const char **src = malloc((size_t)nclip * sizeof *src);
    if (!items || !src) { free(items); free(src); return 0; }
    for (int i = 0; i < nclip; i++) src[i] = clip[i];
    int conf = 0;
    c.overwrite = overwrite; c.do_sync = !getenv("FILES_SHOT"); c.cb = ui_progress;
    int rc = fo_prepare(&c, src, nclip, cwd, clip_cut, items, &conf);
    if (!rc && conf > 0 && !overwrite) {   /* serve la conferma prima di sostituire */
        snprintf(cf_title, sizeof cf_title, "%s", L(S_REPLACE));
        if (conf == 1) { const char *nm = NULL; for (int i = 0; i < nclip; i++) if (items[i].src[0] && items[i].exists) nm = fo_base(items[i].dst); snprintf(cf_text, sizeof cf_text, L(S_Q_REPLACE_1), nm ? nm : ""); }
        else snprintf(cf_text, sizeof cf_text, L(S_Q_REPLACE), conf);
        snprintf(cf_word, sizeof cf_word, "%s", L(S_REPLACE));
        cf_action = AC_REPLACE; cf_sel = 0; cf_lose = 1; cf_danger = in_boot(); mode = MD_CONFIRM;
        if (cf_danger) { size_t l = strlen(cf_text); snprintf(cf_text + l, sizeof cf_text - l, " %s", L(S_Q_BACKUP)); }
        free(items); free(src);
        return 0;
    }
    int ok = 0;
    if (rc) show_error(&c);
    else {
        prog_kind = clip_cut ? 1 : 0;
        prog_title = clip_cut ? L(S_MOVING) : L(S_COPYING);
        prog_last = 0;
        PasteJob pj = {&c, items, nclip, cwd, clip_cut};
        rc = bg_run(&c, job_paste, &pj);
        if (rc == FO_OK) {
            finish_progress(&c);
            char t[80];
            snprintf(t, sizeof t, clip_cut ? L(S_N_MOVED) : L(S_N_COPIED), c.items_done);
            notice(L(clip_cut ? S_M_CUT : S_M_PASTE), t, 0);
            ok = 1;
        } else show_error(&c);
        char first[256] = "";
        for (int i = 0; i < nclip; i++) if (items[i].src[0]) { snprintf(first, sizeof first, "%s", fo_base(items[i].dst)); break; }
        reload(first);
        if (ok && clip_cut) { free(clip); clip = NULL; nclip = 0; }
    }
    free(items); free(src);
    return ok;
}

static void do_paste(void) {
    if (!nclip) { notice(L(S_M_PASTE), L(S_E_NOPASTE), 1); return; }
    if (cwd_ro) { fo_ctx c; memset(&c, 0, sizeof c); c.code = fo_dir_writable(cwd); snprintf(c.errpath, sizeof c.errpath, "%s", cwd); show_error(&c); return; }
    run_paste(0);
}

static void ask_delete(void) {
    char (*p)[PATH_MAX]; int n; char first[256] = "";
    if (collect(&p, &n, first) || !n) { free(p); return; }
    int dir = 0;
    for (int i = 0; i < nent; i++) if (((nmarks && marks[i]) || (!nmarks && i == sel)) && ents[i].type == 0) dir = 1;
    char name[300], what[400];
    if (n == 1) snprintf(name, sizeof name, "%s", first); else snprintf(name, sizeof name, L(S_ITEMS), n);
    fit(zf_meta, name, 300);
    if (dir) snprintf(what, sizeof what, L(S_Q_DELETE_DIR), name); else snprintf(what, sizeof what, "%s.", name);
    snprintf(cf_title, sizeof cf_title, "%s", L(S_Q_DELETE));
    snprintf(cf_text, sizeof cf_text, "%s %s", what, fo_trash_on && !in_boot() ? L(S_Q_RECOVER) : L(S_Q_UNDONE));   /* con il cestino: si recupera */
    snprintf(cf_word, sizeof cf_word, "%s", L(S_M_DELETE));
    cf_action = AC_DELETE; cf_sel = 0; cf_lose = 1; cf_danger = in_boot(); mode = MD_CONFIRM;
    if (cf_danger) { size_t l = strlen(cf_text); snprintf(cf_text + l, sizeof cf_text - l, " %s", L(S_Q_BACKUP)); }
    free(p);
}
static void run_delete(void) {
    char (*p)[PATH_MAX]; int n;
    if (collect(&p, &n, NULL) || !n) { free(p); return; }
    const char **ps = malloc((size_t)n * sizeof *ps);
    if (!ps) { free(p); return; }
    for (int i = 0; i < n; i++) ps[i] = p[i];
    fo_ctx c;
    memset(&c, 0, sizeof c);
    c.do_sync = !getenv("FILES_SHOT"); c.cb = ui_progress;
    prog_kind = 2; prog_title = L(S_DELETING); prog_last = 0;
    DelJob dj = {&c, ps, n};
    int rc = bg_run(&c, job_delete, &dj);
    if (rc == FO_OK) {
        finish_progress(&c);
        char fr[24], t[100];
        fmt_size(c.need, fr, sizeof fr);
        if (fo_trash_on && !in_boot()) snprintf(t, sizeof t, "%s", L(S_N_TRASHED)); else snprintf(t, sizeof t, L(S_N_DELETED_FREE), fr);
        notice(L(S_Q_DELETE), t, 0);
    } else show_error(&c);
    free(ps); free(p);
    int os = sel;
    reload(NULL);
    sel = os; clampview();
}

/* ---------- cestino: ripristina, elimina per sempre, svuota ---------- */
static int trash_targets(fo_trash_item **out) {   /* copia degli elementi scelti (o di quello sotto il cursore) */
    int cnt = target_count(), n = 0;
    fo_trash_item *v = malloc((size_t)(cnt ? cnt : 1) * sizeof *v);
    *out = v;
    if (!v) return 0;
    for (int i = 0; i < nent; i++) if ((nmarks && marks[i]) || (!nmarks && i == sel)) if (ents[i].vol < ntr) v[n++] = tr_items[ents[i].vol];
    return n;
}
static void after_trash_op(void) { int os = sel; nmarks = 0; load_dir(TRASH_CWD); sel = os; clampview(); }
static void do_restore(void) {
    fo_trash_item *v; int n = trash_targets(&v), ok = 0;
    fo_ctx c; memset(&c, 0, sizeof c);
    char dst[PATH_MAX] = "";
    for (int i = 0; i < n; i++) {
        memset(&c, 0, sizeof c);
        if (fo_trash_restore(&c, &v[i], dst, sizeof dst) != FO_OK) { show_error(&c); break; }
        ok++;
    }
    if (ok && ok == n) {
        char t[PATH_MAX + 40];
        if (n == 1) { char d2[PATH_MAX]; snprintf(d2, sizeof d2, "%s", dst); char *sl = strrchr(d2, '/'); if (sl && sl != d2) *sl = 0; fit_left(zf_meta, d2, 340); snprintf(t, sizeof t, L(S_N_RESTORED1), d2); }   /* il percorso lungo si accorcia da sinistra */
        else snprintf(t, sizeof t, L(S_N_RESTORED), ok);
        notice(L(S_M_RESTORE), t, 0);
    }
    free(v);
    after_trash_op();
}
static void run_purge(int all) {
    fo_trash_item *v; int n;
    if (all) { n = ntr; v = malloc((size_t)(n ? n : 1) * sizeof *v); if (!v) return; if (n) memcpy(v, tr_items, (size_t)n * sizeof *v); }
    else n = trash_targets(&v);
    fo_ctx c; memset(&c, 0, sizeof c);
    c.do_sync = !getenv("FILES_SHOT"); c.cb = ui_progress;
    prog_kind = 2; prog_title = L(S_DELETING); prog_last = 0;
    PurgeJob pj = {&c, v, n};
    if (bg_run(&c, job_purge, &pj) == FO_OK) { finish_progress(&c); notice(L(S_TRASH), all ? L(S_N_EMPTIED) : L(S_N_TRASHED_GONE), 0); }
    else show_error(&c);
    free(v);
    after_trash_op();
}
static void ask_purge(int all) {
    char name[300];
    int n = all ? ntr : target_count();
    if (all) snprintf(cf_text, sizeof cf_text, "%s %s", L(S_Q_EMPTY), L(S_Q_UNDONE));
    else {
        if (n == 1) { snprintf(name, sizeof name, "%s", ents[single_target() >= 0 ? single_target() : sel].name); } else snprintf(name, sizeof name, L(S_ITEMS), n);
        fit(zf_meta, name, 300);
        char what[400]; snprintf(what, sizeof what, L(S_Q_PURGE), name);
        snprintf(cf_text, sizeof cf_text, "%s %s", what, L(S_Q_UNDONE));
    }
    snprintf(cf_title, sizeof cf_title, "%s", all ? L(S_Q_EMPTY_T) : L(S_Q_PURGE_T));
    snprintf(cf_word, sizeof cf_word, "%s", all ? L(S_M_EMPTY) : L(S_Q_DELETE));
    cf_action = all ? AC_EMPTY : AC_PURGE; cf_sel = 0; cf_lose = 1; cf_danger = 0; mode = MD_CONFIRM;   /* il cursore parte su Annulla */
}

static void open_kbd(int rename_it) {
    kb_rename = rename_it;
    kb_buf[0] = 0; kb_r = 1; kb_c = 0; kb_target[0] = 0;
    if (rename_it) { snprintf(kb_buf, sizeof kb_buf, "%s", ents[sel].name); join(kb_target, cwd, ents[sel].name); kb_layer = 0; }
    else kb_layer = 1;   /* nome nuovo: parte con la maiuscola */
    mode = MD_KBD;
}
static void kb_type(const char *s) {
    if (strlen(kb_buf) + strlen(s) >= 255) return;
    strcat(kb_buf, s);
    if (kb_layer == 1 && kb_buf[0] && !kb_rename) kb_layer = 0;   /* dopo la prima lettera tornano le minuscole */
}
static void kb_erase(void) {
    size_t n = strlen(kb_buf);
    if (!n) return;
    n--;
    while (n > 0 && ((unsigned char)kb_buf[n] & 0xC0) == 0x80) n--;
    kb_buf[n] = 0;
    if (!kb_buf[0] && !kb_rename) kb_layer = 1;
}
static void kb_accept(void) {
    fo_ctx c;
    memset(&c, 0, sizeof c);
    char name[300];
    snprintf(name, sizeof name, "%s", kb_buf);
    size_t n = strlen(name);
    while (n && name[n - 1] == ' ') name[--n] = 0;   /* niente spazi in fondo */
    int rc = kb_rename ? fo_rename(&c, kb_target, name) : fo_mkdir(&c, cwd, name);
    if (rc != FO_OK) { show_error(&c); return; }   /* si resta nella tastiera con il testo */
    mode = MD_LIST;
    if (kb_rename) { for (int i = 0; i < nent; i++) marks[i] = 0; nmarks = 0; }
    reload(name);
    notice(kb_rename ? L(S_T_RENAME) : L(S_T_NEWDIR), kb_rename ? L(S_N_RENAMED) : L(S_N_MKDIR), 0);
}

static void deny_menu(int id) {
    fo_ctx c;
    memset(&c, 0, sizeof c);
    if (id == I_VIEW) { notice(L(S_M_VIEW), L(S_E_FILE), 1); return; }
    if (id == I_PIN) { notice(L(S_M_PIN), L(S_E_NOPIN), 1); return; }
    if (in_boot() && bl.rw && (id == I_CUT || id == I_NEWDIR || id == I_SELALL || id == I_DELETE || id == I_RENAME)) { notice(L(S_E_TITLE), L(S_E_BOOTRULE), 1); return; }
    if (id == I_PASTE && !nclip) { notice(L(S_M_PASTE), L(S_E_NOPASTE), 1); return; }
    if (id == I_RENAME && target_count() != 1) { notice(L(S_M_RENAME), L(S_E_ONE), 1); return; }
    if (cwd_ro && id != I_COPY && id != I_SELALL && id != I_VIEW) { c.code = fo_dir_writable(cwd); snprintf(c.errpath, sizeof c.errpath, "%s", cwd); if (c.code == FO_OK) c.code = FO_P_ROOT; show_error(&c); return; }
    notice(L(S_M_TITLE), L(S_EMPTY), 1);
}
static void select_all(void) {
    if (nmarks) { for (int i = 0; i < nent; i++) marks[i] = 0; nmarks = 0; }
    else { for (int i = 0; i < nent; i++) marks[i] = 1; nmarks = nent; }
}
static void save_cfg(void);
static void toggle_pin(void) {
    int i = pin_index();
    if (i >= 0) {
        sc_remove(&sc, i); save_cfg();
        if (!cwd[0]) { char keep[256] = ""; (void)keep; load_dir(cwd); if (sel >= nent) sel = nent - 1; clampview(); }
        notice(L(S_M_UNPIN), L(S_N_UNPINNED), 0);
        return;
    }
    char pt[PATH_MAX]; pin_target(pt);
    int rc = sc_add(&sc, pt);
    if (rc == SC_OK) { save_cfg(); notice(L(S_M_PIN), L(S_N_PINNED), 0); }
    else notice(L(S_M_PIN), rc == SC_FULL ? L(S_E_PINFULL) : L(S_E_NOPIN), 1);
}
static void free_zip(void) { zp_free(zents, nzents); zents = NULL; nzents = 0; zip_file[0] = zip_pre[0] = 0; }
static void open_zip(int i) {   /* A su un .zip: il contenuto come cartella di sola lettura */
    char p[PATH_MAX]; join(p, cwd, ents[i].name);
    fo_ctx c; memset(&c, 0, sizeof c);
    ZipEnt *v; int n;
    if (zp_list(&c, p, &v, &n) != FO_OK) { show_error(&c); return; }
    free_zip();
    zents = v; nzents = n;
    snprintf(zip_file, sizeof zip_file, "%s", p); zip_pre[0] = 0;
    snprintf(cwd, sizeof cwd, "%s", ZIP_CWD);
    load_dir(cwd);
    sel = 0; top = 0;
}
static void zip_enter(const char *name) { size_t l = strlen(zip_pre); if (l + strlen(name) + 2 >= sizeof zip_pre) return; snprintf(zip_pre + l, sizeof zip_pre - l, "%s/", name); load_dir(cwd); sel = 0; top = 0; }
static void zip_up(void) {   /* una cartella su dentro lo zip; dalla radice dello zip si torna alla cartella che lo contiene */
    if (zip_pre[0]) {
        char name[256]; size_t l = strlen(zip_pre); zip_pre[--l] = 0;
        char *sl = strrchr(zip_pre, '/'); snprintf(name, sizeof name, "%s", sl ? sl + 1 : zip_pre);
        if (sl) sl[1] = 0; else zip_pre[0] = 0;
        load_dir(cwd); sel = 0; top = 0; focus_name(name);
        return;
    }
    char zf[PATH_MAX], name[256], dir[PATH_MAX];
    snprintf(zf, sizeof zf, "%s", zip_file); snprintf(name, sizeof name, "%s", fo_base(zf));
    snprintf(dir, sizeof dir, "%s", zf); char *sl = strrchr(dir, '/'); if (sl == dir) dir[1] = 0; else if (sl) *sl = 0;
    free_zip();
    snprintf(cwd, sizeof cwd, "%s", dir);
    if (load_dir(cwd) != 0) { cwd[0] = 0; cur_vol = -1; load_dir(cwd); sel = 0; top = 0; return; }
    sel = 0; top = 0; focus_name(name);
}
static void run_zip(void) {   /* X > Comprimi: le cose scelte diventano un .zip nella stessa cartella */
    char (*paths)[PATH_MAX] = NULL; int n = 0; char first[256];
    (void)paths; (void)first;
    const char **names = malloc((size_t)(nent ? nent : 1) * sizeof *names);
    if (!names) return;
    if (nmarks) { for (int i = 0; i < nent; i++) if (marks[i]) names[n++] = ents[i].name; }
    else if (nent) names[n++] = ents[sel].name;
    fo_ctx c; memset(&c, 0, sizeof c);
    c.do_sync = !getenv("FILES_SHOT"); c.cb = ui_progress;
    prog_kind = 3; prog_title = L(S_ZIPPING); prog_last = 0;
    char fin[PATH_MAX] = "";
    ZipJob zj = {&c, cwd, (const char *const *)names, n, fin, sizeof fin};
    int rc = bg_run(&c, job_zip, &zj);
    free(names);
    if (rc == FO_OK) {
        finish_progress(&c);
        char t[400]; snprintf(t, sizeof t, L(S_N_ZIPPED), fo_base(fin)); fit(zf_meta, t, 440);
        nmarks = 0; reload(fo_base(fin));
        notice(L(S_M_ZIP), t, 0);
    } else { if (rc != FO_CANCEL) show_error(&c); nmarks = 0; reload(NULL); }
}
static void run_unzip(void) {   /* X > Estrai qui: in una cartella accanto allo zip, col suo nome */
    char zf[PATH_MAX];
    int inside = in_zip();
    if (inside) snprintf(zf, sizeof zf, "%s", zip_file);
    else { int i = single_target(); if (i < 0) return; join(zf, cwd, ents[i].name); }
    fo_ctx c; memset(&c, 0, sizeof c);
    c.do_sync = !getenv("FILES_SHOT"); c.cb = ui_progress;
    prog_kind = 3; prog_title = L(S_UNZIPPING); prog_last = 0;
    char fin[PATH_MAX] = ""; int skipped = 0;
    UnzipJob uj = {&c, zf, fin, sizeof fin, &skipped};
    int rc = bg_run(&c, job_unzip, &uj);
    if (rc == FO_OK) {
        finish_progress(&c);
        char t[400]; char nm[200]; snprintf(nm, sizeof nm, "%s", fo_base(fin)); fit(zf_meta, nm, 300);
        if (skipped) snprintf(t, sizeof t, L(S_N_UNZIPPED_L), nm, skipped); else snprintf(t, sizeof t, L(S_N_UNZIPPED), nm);
        if (inside) zip_up();
        nmarks = 0; reload(fo_base(fin));
        notice(L(S_M_UNZIP), t, 0);
    } else if (rc != FO_CANCEL) show_error(&c);
}
/* X > Espelli sulla SD 2 (mai la SD di sistema): sync e umount senza shell; se e' in uso lo dice e non fa niente */
static int run_umount(const char *mp) {
    const char *tp = fo_test_env(getenv("FILES_TEST"), getenv("FILES_UMOUNT"));   /* prove: un programma finto al posto di umount */
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); if (dn > 2) close(dn); }
        execlp(tp ? tp : "umount", tp ? tp : "umount", mp, (char *)NULL);
        _exit(127);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 0 : -1;
}
static void do_eject(void) {
    if (cwd[0] || !nent || ents[sel].type != 4) return;
    int v = ents[sel].vol;
    if (v < 0 || v >= nvols || vols[v].kind != 1) return;   /* solo la SD 2 */
    char mp[PATH_MAX], label[80]; snprintf(mp, sizeof mp, "%s", vols[v].path); snprintf(label, sizeof label, "%s", vol_label(v));
    sync();
    if (run_umount(mp) != 0) { char t[300]; snprintf(t, sizeof t, L(S_E_EJECT), label); notice(L(S_M_EJECT), t, 1); return; }
    for (int i = 0; i < nclip; i++) if (fo_under(clip[i], mp)) { free(clip); clip = NULL; nclip = 0; break; }   /* niente da incollare da una scheda che non c'e' piu' */
    for (int i = v; i < nvols - 1; i++) vols[i] = vols[i + 1];
    nvols--;
    if (fo_nroots > 1 && !strcmp(fo_roots[1], mp)) fo_nroots = 1;
    cwd[0] = 0; cur_vol = -1;
    load_dir(cwd);
    if (sel >= nent) sel = nent ? nent - 1 : 0;
    clampview();
    char t[300]; snprintf(t, sizeof t, L(S_N_EJECTED), label);
    notice(L(S_M_EJECT), t, 0);
}
static void menu_run(int id) {
    mode = MD_LIST;
    switch (id) {
    case I_VIEW: { int i = single_target(); if (i >= 0) open_view(i); break; }
    case I_COPY: do_copy_cut(0); break;
    case I_CUT: do_copy_cut(1); break;
    case I_PASTE: do_paste(); break;
    case I_DELETE: ask_delete(); break;
    case I_NEWDIR: open_kbd(0); break;
    case I_RENAME: open_kbd(1); break;
    case I_SELALL: select_all(); break;
    case I_RESTORE: do_restore(); break;
    case I_PURGE: ask_purge(0); break;
    case I_EMPTY: ask_purge(1); break;
    case I_PIN: toggle_pin(); break;
    case I_ZIP: run_zip(); break;
    case I_EJECT: do_eject(); break;
    case I_UNZIP: run_unzip(); break;
    }
}

static void refresh_ro(void) { char keep[256] = ""; if (nent) snprintf(keep, sizeof keep, "%s", ents[sel].name); reload(keep); }
static void ask_unlock(void) {
    snprintf(cf_title, sizeof cf_title, "%s", L(S_Q_UNLOCK_T));
    snprintf(cf_text, sizeof cf_text, "%s", L(S_Q_UNLOCK));
    snprintf(cf_word, sizeof cf_word, "%s", L(S_K_UNLOCK));
    cf_action = AC_UNLOCK; cf_sel = 0; cf_lose = 1; cf_danger = 1; mode = MD_CONFIRM;   /* parte su Annulla */
}
static void do_unlock(void) {
    if (bl_unlock(&bl, SDL_GetTicks()) != 0) { notice(L(S_E_TITLE), L(S_E_UNLOCK_FAIL), 1); return; }
    refresh_ro();
}
static void boot_expiry(void) {   /* scaduto il tempo fissato dallo sblocco: rimonta ro (anche se si e' fuori dal boot), smonta se non ci si e' dentro, avvisa */
    if (!bl_tick(&bl, SDL_GetTicks())) return;
    if (in_boot()) refresh_ro(); else { fo_set_boot(""); boot_close(); }
    notice(L(S_VOL_BOOT), L(S_N_RELOCKED), 0);
}
static char sc_entry[PATH_MAX], sc_entry_last[PATH_MAX];   /* la cartella da cui si e' entrati con una scorciatoia: B da li' torna alla prima schermata */
static void leave_volume(int v) {
    sc_entry[0] = 0;
    if (v >= 0 && vols[v].kind == 2 && !bl.rw) { fo_set_boot(""); boot_close(); }   /* sola lettura: si smonta appena si esce. Sbloccata resta montata e il tempo continua a scendere */
    cwd[0] = 0; cur_vol = -1;
    load_dir(cwd);
    sel = v >= 0 ? v : 0; top = 0;
    clampview();
}
static void leave_trash(void) {
    cwd[0] = 0; cur_vol = -1;
    load_dir(cwd);
    sel = 0; top = 0;
    for (int i = 0; i < nent; i++) if (ents[i].type == 6) sel = i;
    clampview();
}
static void enter_shortcut(int idx) {
    if (idx < 0 || idx >= sc.n || !sc_isdir(sc.path[idx])) { notice(L(S_E_OPEN), L(S_E_GONE), 1); return; }
    snprintf(cwd, sizeof cwd, "%s", sc.path[idx]);
    snprintf(sc_entry, sizeof sc_entry, "%s", cwd); snprintf(sc_entry_last, sizeof sc_entry_last, "%s", sc.path[idx]);
    cur_vol = -1;
    for (int i = 0; i < nvols; i++) if (vols[i].kind < 2 && fo_under(cwd, vols[i].path)) cur_vol = i;
    if (load_dir(cwd) != 0) {
        int e = errno; char r[120]; errno_text(e, r, sizeof r);
        char t[300]; snprintf(t, sizeof t, L(S_E_FAILED), fo_base(sc.path[idx]), r);
        cwd[0] = 0; cur_vol = -1; load_dir(cwd);
        notice(L(S_E_OPEN), t, 1);
        return;
    }
    sel = 0; top = 0;
}
static void enter_trash(void) {
    snprintf(cwd, sizeof cwd, "%s", TRASH_CWD); cur_vol = -1;
    load_dir(cwd);
    sel = 0; top = 0;
}
static void go_up(void) {
    if (!cwd[0]) return;
    if (sc_entry[0] && !strcmp(cwd, sc_entry)) {
        sc_entry[0] = 0;
        cwd[0] = 0; cur_vol = -1; load_dir(cwd); sel = 0; top = 0;
        for (int i = 0; i < nent; i++) if (ents[i].type == 8 && ents[i].vol >= 0 && ents[i].vol < sc.n && !strcmp(sc.path[ents[i].vol], sc_entry_last)) { sel = i; break; }
        clampview(); return;
    }
    if (in_zip()) { zip_up(); return; }
    if (in_trash()) { leave_trash(); return; }   /* alla radice si esce solo tenendo premuto B */
    if (cur_vol >= 0 && !strcmp(cwd, vols[cur_vol].path)) { leave_volume(cur_vol); return; }
    if (!strcmp(cwd, "/")) { leave_volume(-1); return; }
    char name[256];
    snprintf(name, sizeof name, "%s", fo_base(cwd));
    char *sl = strrchr(cwd, '/');
    if (sl == cwd) cwd[1] = 0; else if (sl) *sl = 0;
    if (load_dir(cwd) != 0) { leave_volume(cur_vol); return; }
    sel = 0; top = 0;
    focus_name(name);
}
static void enter_volume(int v) {
    sc_entry[0] = 0;
    if (vols[v].kind == 2) {
        if (boot_open(&vols[v]) != 0) { notice(L(S_E_OPEN), L(S_E_BOOT), 1); return; }
        fo_set_boot(vols[v].path);
    }
    snprintf(cwd, sizeof cwd, "%s", vols[v].path);
    if (load_dir(cwd) != 0) {
        int e = errno;
        char r[120]; errno_text(e, r, sizeof r);
        char t[300]; snprintf(t, sizeof t, L(S_E_FAILED), vol_label(v), r);
        if (vols[v].kind == 2) { fo_set_boot(""); boot_close(); }
        cwd[0] = 0; load_dir(cwd);
        notice(L(S_E_OPEN), t, 1);
        return;
    }
    cur_vol = v; sel = 0; top = 0;
}
static void enter_dir(const char *name) {
    char np[PATH_MAX], old[PATH_MAX];
    snprintf(old, sizeof old, "%s", cwd);
    join(np, cwd, name);
    snprintf(cwd, sizeof cwd, "%s", np);
    if (load_dir(cwd) != 0) {
        int e = errno;
        snprintf(cwd, sizeof cwd, "%s", old);
        char r[120]; errno_text(e, r, sizeof r);
        char t[300]; snprintf(t, sizeof t, L(S_E_FAILED), name, r);
        notice(L(S_E_OPEN), t, 1);
        return;
    }
    sel = 0; top = 0;
}

/* ---------- tasti ---------- */
enum { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_X, K_Y, K_START, K_PGUP, K_PGDN, K_L2, K_R2 };
static int key_of(SDL_Keycode k) {
    switch (k) {
    case SDLK_UP: return K_UP; case SDLK_DOWN: return K_DOWN; case SDLK_LEFT: return K_LEFT; case SDLK_RIGHT: return K_RIGHT;
    case SDLK_RETURN: case SDLK_KP_ENTER: return K_A; case SDLK_ESCAPE: return K_B; case SDLK_x: return K_X; case SDLK_y: return K_Y;
    case SDLK_F1: return K_START; case SDLK_PAGEUP: return K_PGUP; case SDLK_PAGEDOWN: return K_PGDN;
    case SDLK_F2: return K_L2; case SDLK_F3: return K_R2;
    }
    return K_NONE;
}
static int sniff_ent(int i) { char p[PATH_MAX]; join(p, cwd, ents[i].name); return tv_sniff(p); }
static void toggle_mark(int i) { if (i < 0 || i >= nent) return; marks[i] ^= 1; nmarks += marks[i] ? 1 : -1; }

static void handle(int k, int repeat) {
    Uint32 now = SDL_GetTicks();
    if (msg_on) {   /* un messaggio si chiude con A o B (gli avvisi anche da soli) */
        if (!repeat && (k == K_A || k == K_B)) msg_on = 0;
        return;
    }
    int act = (k == K_A || k == K_B || k == K_X || k == K_Y || k == K_START) && !repeat;
    if (mode == MD_LIST) {
        if (k == K_UP) { sel = sel > 0 ? sel - 1 : (repeat ? sel : nent - 1); }
        else if (k == K_DOWN) { sel = sel < nent - 1 ? sel + 1 : (repeat ? sel : 0); }
        else if (k == K_PGUP || k == K_LEFT) sel -= ZROWS;
        else if (k == K_PGDN || k == K_RIGHT) sel += ZROWS;
        else if (act && k == K_A && nent) {
            if (in_zip()) { if (ents[sel].type == 0) zip_enter(ents[sel].name); }   /* dentro lo zip si entra solo nelle cartelle: e' sola lettura */
            else if (ents[sel].type == 6) { if (fo_trash_on) enter_trash(); else notice(L(S_TRASH), L(S_N_TRASH_OFF), 1); }
            else if (ents[sel].type == 8) enter_shortcut(ents[sel].vol);
            else if (in_trash()) { build_menu(); menu_sel = 0; mode = MD_MENU; }
            else if (ents[sel].type == 4) enter_volume(ents[sel].vol);
            else if (ents[sel].type == 0) enter_dir(ents[sel].name);
            else if (ents[sel].type == 1 && zp_is_zip_name(ents[sel].name)) open_zip(sel);
            else if (ents[sel].type == 1 && (is_img_name(ents[sel].name) || tv_text_ext(ents[sel].name) || (!tv_has_ext(ents[sel].name) && sniff_ent(sel)))) open_view(sel);   /* file di testo: si legge subito */
            else { build_menu(); menu_sel = 0; mode = MD_MENU; }
        } else if (act && k == K_B) {
            if (nmarks) { for (int i = 0; i < nent; i++) marks[i] = 0; nmarks = 0; }
            else if (!cwd[0]) b_since = now;   /* radice: B tenuto premuto 2 s per uscire */
            else go_up();
        } else if (act && k == K_X && (cwd[0] || (nent && (ents[sel].type == 8 || (ents[sel].type == 4 && vols[ents[sel].vol].kind == 1))))) { build_menu(); menu_sel = 0; mode = MD_MENU; }
        else if (act && k == K_Y && cwd[0] && !in_boot()) { toggle_mark(sel); if (sel < nent - 1) sel++; }
        else if (act && k == K_START) { st_sel = 0; mode = MD_SETTINGS; }
        if (!cwd[0] && nent > 1) {   /* l'intestazione "Scorciatoie" non si sceglie: il cursore la salta */
            int dir = (k == K_UP || k == K_PGUP || k == K_LEFT) ? -1 : 1;
            if (sel < 0) sel = 0;
            if (sel > nent - 1) sel = nent - 1;
            if (ents[sel].type == 7) { sel += dir; if (sel < 0) sel = nent - 1; if (sel > nent - 1) sel = 0; }
        }
        clampview();
        if (sel != last_sel) { last_sel = sel; focus_since = now; }
    } else if (mode == MD_VIEW) {
        if (k == K_UP) view_scroll(-1);
        else if (k == K_DOWN) view_scroll(1);
        else if (k == K_PGUP || k == K_LEFT) view_scroll(-V_LINES);
        else if (k == K_PGDN || k == K_RIGHT) view_scroll(V_LINES);
        else if (act && k == K_B) { view_close(); mode = MD_LIST; }
    } else if (mode == MD_IMG) {
        if (k == K_PGUP || k == K_LEFT) img_step(-1);
        else if (k == K_PGDN || k == K_RIGHT) img_step(1);
        else if (act && k == K_B) { img_close(); mode = MD_LIST; }
    } else if (mode == MD_MENU) {
        if (k == K_UP) menu_sel = menu_sel > 0 ? menu_sel - 1 : menu_n - 1;
        else if (k == K_DOWN) menu_sel = menu_sel < menu_n - 1 ? menu_sel + 1 : 0;
        else if (act && k == K_B) mode = MD_LIST;
        else if (act && k == K_X) mode = MD_LIST;
        else if (act && k == K_A) { int id = menu_ids[menu_sel]; if (menu_enabled(id)) menu_run(id); else { mode = MD_LIST; deny_menu(id); } }
    } else if (mode == MD_CONFIRM) {
        if (k == K_LEFT) cf_sel = 0; else if (k == K_RIGHT) cf_sel = 1;
        else if (act && k == K_B) { mode = MD_LIST; cf_danger = 0; }   /* B non prende mai la risposta che fa perdere qualcosa */
        else if (act && k == K_A) {
            mode = MD_LIST;
            if (cf_sel == 1) { if (cf_action == AC_DELETE) run_delete(); else if (cf_action == AC_UNLOCK) do_unlock(); else if (cf_action == AC_PURGE) run_purge(0); else if (cf_action == AC_EMPTY) run_purge(1); else run_paste(1); }
            cf_danger = 0;
        }
    } else if (mode == MD_KBD) {
        int rows = 5;
        if (k == K_UP) { kb_r = (kb_r + rows - 1) % rows; if (kb_r == 4 && kb_c > 3) kb_c = 3; }
        else if (k == K_DOWN) { kb_r = (kb_r + 1) % rows; if (kb_r == 4 && kb_c > 3) kb_c = 3; }
        else if (k == K_LEFT) { int m = kb_r == 4 ? 4 : 10; kb_c = (kb_c + m - 1) % m; }
        else if (k == K_RIGHT) { int m = kb_r == 4 ? 4 : 10; kb_c = (kb_c + 1) % m; }
        else if (k == K_B) kb_erase();   /* B cancella, anche tenuto premuto */
        else if (act && k == K_X) kb_layer = (kb_layer + 1) % 3;
        else if (act && k == K_Y) kb_type(" ");
        else if (act && k == K_START) kb_accept();
        else if (act && k == K_A) {
            if (kb_r < 4) { char cell[8]; utf8_cells(KB[kb_layer][kb_r], kb_c, cell); kb_type(cell); }
            else if (kb_c == 0) kb_layer = (kb_layer + 1) % 3;
            else if (kb_c == 1) kb_type(" ");
            else if (kb_c == 2) mode = MD_LIST;
            else kb_accept();
        }
    } else if (mode == MD_ABOUT) {
        if (act && (k == K_B || k == K_A || k == K_START)) mode = MD_SETTINGS;
    } else if (mode == MD_SETTINGS) {
        if (k == K_UP) st_sel = st_sel > 0 ? st_sel - 1 : 5;
        else if (k == K_DOWN) st_sel = st_sel < 5 ? st_sel + 1 : 0;
        else if (st_sel == 5 && act && k == K_A) mode = MD_ABOUT;
        else if (st_sel != 5 && (k == K_LEFT || k == K_RIGHT || (act && k == K_A))) {
            int d = k == K_LEFT ? -1 : 1;
            if (st_sel == 0) { theme_mode = (theme_mode + 4 + d) % 4; apply_theme(); }
            else if (st_sel == 1) { lang_cfg = (lang_cfg + 3 + d) % 3; set_lang(); }
            else if (st_sel == 2) show_hidden = !show_hidden;
            else if (st_sel == 3) fo_trash_on = !fo_trash_on;
            else trash_auto = !trash_auto;
        } else if (act && (k == K_B || k == K_START)) {
            save_cfg(); mode = MD_LIST;
            char keep[256] = ""; if (nent) snprintf(keep, sizeof keep, "%s", ents[sel].name);
            nmarks = 0; reload(keep);
        }
    }
}

static void track_hold(int k, int down) {   /* L1, R1 e Y tenuti insieme: sblocco della scrittura sul boot */
    Uint32 now = SDL_GetTicks();
    if (k != K_L2 && k != K_R2 && k != K_Y) return;
    if (down) { if (k == K_L2) h_l2 = 1; else if (k == K_R2) h_r2 = 1; else h_y = 1; return; }
    if (in_boot() && !bl.rw && mode == MD_LIST && !combo_done && (combo_t0 ? now - combo_t0 < BL_BAR_AFTER_MS : k != K_Y)) hint_unlock_until = now + BL_HOLD_MS;   /* tocco breve: solo il suggerimento */
    if (k == K_L2) h_l2 = 0; else if (k == K_R2) h_r2 = 0; else h_y = 0;
    combo_t0 = 0; combo_done = 0;
}
static void combo_poll(Uint32 now) {
    if (!(in_boot() && !bl.rw && mode == MD_LIST && !msg_on)) { combo_t0 = 0; return; }
    if (h_l2 && h_r2 && h_y) {
        if (combo_done) return;
        if (!combo_t0) combo_t0 = now;
        if (now - combo_t0 >= BL_HOLD_MS) { combo_done = 1; combo_t0 = 0; ask_unlock(); }   /* barra piena: avviso a due pulsanti */
    } else combo_t0 = 0;
}
static void key_up(int k) {   /* B rilasciato alla radice: se era un tocco breve, solo il suggerimento */
    if (k != K_B || !b_since) return;
    Uint32 now = SDL_GetTicks();
    if (now - b_since < FILES_EXIT_BAR_MS) hint_until = now + 2000;
    b_since = 0;
}

/* ---------- avvio ---------- */
static TTF_Font *open_one(const char *p, int sz) { return TTF_OpenFont(p, sz); }
static int open_fonts(void) {
    char p[PATH_MAX + 32];
    const char *fe = getenv("FILES_FONTS");
    const char *dirs[] = {fe && *fe ? fe : NULL, appdir, "/mnt/SDCARD/ZyperOS", "/mnt/sdcard/ZyperOS", "/roms/ports/ZyperOS", "."};
    for (unsigned i = 0; i < sizeof dirs / sizeof *dirs; i++) {   /* title.ttf = Lexend SemiBold, menu.ttf = Lexend Regular, come ZyperOS */
        if (!dirs[i]) continue;
        snprintf(p, sizeof p, "%s/title.ttf", dirs[i]); zf_title = open_one(p, 38);
        snprintf(p, sizeof p, "%s/menu.ttf", dirs[i]);
        zf_head = open_one(p, 34); zf_row = open_one(p, 31); zf_meta = open_one(p, 23); zf_small = open_one(p, 18); zf_tiny = open_one(p, 15);
        if (zf_title && zf_head && zf_row && zf_meta && zf_small && zf_tiny) return 1;
    }
    const char *fb[] = {getenv("FILES_FONT"), "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf", "/Library/Fonts/Arial.ttf"};
    for (unsigned i = 0; i < sizeof fb / sizeof *fb; i++) {
        if (!fb[i] || !*fb[i]) continue;
        zf_title = open_one(fb[i], 36); zf_head = open_one(fb[i], 30); zf_row = open_one(fb[i], 26); zf_meta = open_one(fb[i], 20); zf_small = open_one(fb[i], 16); zf_tiny = open_one(fb[i], 13);
        if (zf_title && zf_head && zf_row && zf_meta && zf_small && zf_tiny) return 1;
    }
    return 0;
}
static void save_shot(void) {
    if (!shot_surf) return;
    SDL_RenderPresent(ren);
    SDL_SaveBMP(shot_surf, getenv("FILES_SHOT"));
}
static int key_by_name(const char *t) {
    static const struct { const char *n; int k; } M[] = {{"up", K_UP}, {"down", K_DOWN}, {"left", K_LEFT}, {"right", K_RIGHT}, {"a", K_A}, {"b", K_B}, {"x", K_X},
                                                         {"y", K_Y}, {"start", K_START}, {"pgup", K_PGUP}, {"pgdn", K_PGDN}};
    for (unsigned i = 0; i < sizeof M / sizeof *M; i++) if (!strcmp(t, M[i].n)) return M[i].k;
    return K_NONE;
}

static volatile sig_atomic_t got_sig = 0;
static void on_sig(int s) { (void)s; got_sig = 1; }
static void final_cleanup(void) { bl_lock(&bl); boot_close(); }   /* in ogni uscita il boot torna ro e si smonta (idempotente) */
int main(int argc, char **argv) {
    atexit(final_cleanup);
    { struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_handler = on_sig; sigaction(SIGTERM, &sa, NULL); sigaction(SIGINT, &sa, NULL); sigaction(SIGHUP, &sa, NULL); }
    if (argc > 1) snprintf(appdir, sizeof appdir, "%s", argv[1]);
    snprintf(zp_helper, sizeof zp_helper, "%s/zip_helper.py", appdir);
    {
        char vp[PATH_MAX + 16]; snprintf(vp, sizeof vp, "%s/version.txt", appdir);
        FILE *vf = fopen(vp, "r");
        if (vf) { if (fgets(version, sizeof version, vf)) version[strcspn(version, "\r\n")] = 0; fclose(vf); }
    }
    const char *a = getenv("R36S_ACCENT");
    if (a) { int r, g, b; if (sscanf(a, "%d,%d,%d", &r, &g, &b) == 3) accent = RGB(r & 255, g & 255, b & 255); }
    const char *t = getenv("R36S_THEME_DEFAULT"); sys_dark = t && atoi(t) == 1;
    const char *tn = getenv("R36S_TONE"); tone = tn ? atoi(tn) - 1 : 0; if (tone < 0 || tone > 2) tone = 0;
    const char *cr = getenv("R36S_CORNERS"); square = cr && !strcmp(cr, "square");
    const char *root = fo_test_env(getenv("FILES_TEST"), getenv("FILES_ROOT"));
    fo_init(root ? root : "/mnt/SDCARD");
    const char *r2 = fo_test_env(getenv("FILES_TEST"), getenv("FILES_ROOT2"));
    if (r2 && *r2) fo_add_root(r2);
    else if (!root && mount_find("/mnt/SDCARD2", 1, NULL, 0, NULL, 0)) fo_add_root("/mnt/SDCARD2");   /* SD 2 solo se e' montata */
    scan_volumes();
    bl.do_remount = boot_remount;
    { const char *bk = getenv("FILES_BACKUP"), *ud = getenv("USERDATA_PATH");
      if (bk && *bk) snprintf(fo_backup_base, sizeof fo_backup_base, "%s", bk);
      else if (ud && *ud) snprintf(fo_backup_base, sizeof fo_backup_base, "%s/files-boot-backup", ud); }   /* la cartella dati di questa console, la da' ZyperOS */
    const char *start = getenv("FILES_START");
    snprintf(cwd, sizeof cwd, "%s", start && *start ? start : "");   /* si parte dalla radice virtuale */
    for (int i = 0; i < nvols && cwd[0]; i++) if (vols[i].kind < 2 && fo_under(cwd, vols[i].path)) cur_vol = i;
    if (cwd[0] && cur_vol < 0) cwd[0] = 0;
    load_cfg();
    if (!sc.custom) sc_defaults(&sc, fo_roots[0]);   /* predefinite: Roms e Saves, se ci sono */
    if (!getenv("FILES_SHOT") && fo_trash_on && trash_auto) fo_trash_autoclean(time(NULL), FO_TRASH_DAYS);   /* all'avvio: via per sempre quello che e' nel cestino da piu' di 30 giorni */
    set_lang();

    const char *shot = getenv("FILES_SHOT");
    if (getenv("FILES_SHOT_PCT")) shot_pct = atoi(getenv("FILES_SHOT_PCT"));
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 3; }
    if (!shot && pad_init() < 0) { fprintf(stderr, "pad: nessun controller\n"); SDL_Quit(); return 4; }
    if (TTF_Init() != 0) return 3;
    IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG);
    SDL_Window *win = NULL;
    if (shot) {   /* prova senza schermo: renderer software su una superficie */
        int shw = W, shh = H; { const char *pn = getenv("FILES_PANEL"); if (pn) sscanf(pn, "%dx%d", &shw, &shh); }
        shot_surf = SDL_CreateRGBSurfaceWithFormat(0, shw, shh, 32, SDL_PIXELFORMAT_ARGB8888);
        ren = shot_surf ? SDL_CreateSoftwareRenderer(shot_surf) : NULL;
        if (!ren) return 3;
    } else {
        Uint32 wf = 0;
#ifndef __APPLE__
        wf = SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
        win = SDL_CreateWindow("ZManager", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, wf);
        if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 3; }
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
        if (!ren) return 3;
    }
    {   /* la risoluzione si legge dal sistema, mai presupposta: la tela segue la forma dello schermo (16:9 piu' larga, quadrato piu' alta), il riquadro 4:3 sta al centro */
        int sw = W, sh = H;
        const char *pn = getenv("FILES_PANEL");
        if (pn && sscanf(pn, "%dx%d", &sw, &sh) == 2 && sw > 0 && sh > 0) { /* prove: dimensione finta */ }
        else if (SDL_GetRendererOutputSize(ren, &sw, &sh) != 0 || sw < 1 || sh < 1) { sw = W; sh = H; }
        if ((long)sw * H >= (long)sh * W) { cv_h = H; cv_w = (int)((long)H * sw / sh); if (cv_w < W) cv_w = W; }
        else { cv_w = W; cv_h = (int)((long)W * sh / sw); if (cv_h < H) cv_h = H; }
        cv_ox = (cv_w - W) / 2; cv_oy = (cv_h - H) / 2; cv_box_c = (SDL_Rect){cv_ox, cv_oy, W, H}; cv_box_t = (SDL_Rect){cv_ox, 0, W, cv_h}; cv_box = cv_box_c;
        fprintf(stderr, "schermo %dx%d, tela %dx%d\n", sw, sh, cv_w, cv_h);
        SDL_RenderSetLogicalSize(ren, cv_w, cv_h);
    }
    SDL_ShowCursor(SDL_DISABLE);
    if (!open_fonts()) { fprintf(stderr, "font non trovato (FILES_FONTS o FILES_FONT)\n"); return 3; }
    apply_theme();
    if (load_dir(cwd) != 0) { cwd[0] = 0; cur_vol = -1; load_dir(cwd); }
    focus_since = SDL_GetTicks();

    const char *keys = getenv("FILES_KEYS");
    if (shot) { draw_screen(); SDL_RenderClear(ren); }   /* fotogramma di partenza: la scena prima dei tasti (serve a FILES_SHOT_ANIM_PCT) */
    if (shot) {   /* prove: i tasti si applicano uno dopo l'altro, poi si scatta. "type:testo" scrive nella tastiera, "pick:nome" mette il cursore su un nome */
        char buf[1024];
        snprintf(buf, sizeof buf, "%s", keys ? keys : "");
        for (char *tok = strtok(buf, ","); tok && running; tok = strtok(NULL, ",")) {
            if (!strncmp(tok, "type:", 5)) { for (const char *p = tok + 5; *p; p++) { char s[2] = {*p == '_' ? ' ' : *p, 0}; kb_type(s); } }
            else if (!strncmp(tok, "pick:", 5)) focus_name(tok + 5);
            else if (!strcmp(tok, "mark")) { draw_screen(); SDL_RenderClear(ren); }   /* fotogramma di partenza dell'animazione: i tasti dopo "mark" sono il movimento */
            else if (!strncmp(tok, "msgclose", 8)) msg_on = 0;
            else if (!strncmp(tok, "bhold:", 6)) b_since = SDL_GetTicks() - (Uint32)atoi(tok + 6);   /* prova: B premuto da n ms */
            else if (!strcmp(tok, "bhint")) hint_until = SDL_GetTicks() + 2000;
            else if (!strcmp(tok, "uhint")) hint_unlock_until = SDL_GetTicks() + 3500;   /* prove del boot: suggerimento di sblocco */
            else if (!strncmp(tok, "ubar:", 5)) combo_t0 = SDL_GetTicks() - (Uint32)atoi(tok + 5);   /* barra di sblocco a n ms */
            else if (!strcmp(tok, "unlock")) ask_unlock();
            else if (!strcmp(tok, "expire")) { bl.deadline = SDL_GetTicks() - 1; boot_expiry(); }   /* prova: il tempo e' scaduto */
            else if (!strncmp(tok, "rw:", 3)) { bl_unlock(&bl, SDL_GetTicks()); bl.deadline = SDL_GetTicks() + (unsigned long)atoi(tok + 3) * 1000; refresh_ro(); }   /* sbloccato, con n secondi rimasti */
            else if (key_by_name(tok)) { if (!msg_warn) msg_on = 0; handle(key_by_name(tok), 0); }   /* un avviso si chiude da solo, un errore vuole un tasto */
        }
        if (!getenv("FILES_KEEP_NOTICE") && msg_on && !msg_warn) msg_on = 0;
        an_force = 1.0f;   /* le prove mostrano lo stato finale (la placca gia' arrivata)... */
        if (getenv("FILES_SHOT_ANIM_PCT")) an_force = atoi(getenv("FILES_SHOT_ANIM_PCT")) / 100.0f;   /* ...tranne col fotogramma a meta' animazione */   /* a meta' scorsa */
        draw_screen();
        save_shot();
        return 0;
    }
    last_sel = sel;
    while (running) {
        if (got_sig) { running = 0; break; }
        if (msg_on && !msg_warn && msg_until && SDL_GetTicks() > msg_until) msg_on = 0;
        combo_poll(SDL_GetTicks());
        boot_expiry();
        if (b_since && SDL_GetTicks() - b_since >= FILES_EXIT_HOLD_MS && !cwd[0]) { draw_screen(); SDL_RenderPresent(ren); running = 0; break; }
        draw_screen();
        SDL_RenderPresent(ren);
        SDL_Event ev;
        if (!SDL_WaitEventTimeout(&ev, b_since || combo_t0 ? 40 : anim_moving ? 8 : 100)) continue;   /* si ridisegna anche senza tasti: la barra scorre, e con KMS un solo frame puo' non arrivare a video */
        do {
            if (ev.type == SDL_QUIT) running = 0;
            else if (ev.type == SDL_KEYDOWN) {
                int kk = key_of(ev.key.keysym.sym);
                if (kk == K_UP || kk == K_DOWN || kk == K_PGUP || kk == K_PGDN) { static Uint32 lastnav = 0; Uint32 nw = SDL_GetTicks(); glide_ms = an_glide_ms(nw - lastnav); lastnav = nw; }   /* tasto tenuto: scorsa piu' corta, nessun ritardo che si accumula */
                { if (!ev.key.repeat) track_hold(kk, 1); } handle(kk, ev.key.repeat); }
            else if (ev.type == SDL_KEYUP) { track_hold(key_of(ev.key.keysym.sym), 0); key_up(key_of(ev.key.keysym.sym)); }
        } while (running && SDL_PollEvent(&ev));
    }
    bl_lock(&bl);
    boot_close();
    SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    TTF_Quit();
    SDL_Quit();
    return 0;
}
