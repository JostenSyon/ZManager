/* Files: scorciatoie della prima schermata (cartelle fissate dall'utente). Nessuna SDL: solo elenco, regole e (de)serializzazione
 * delle righe del file di configurazione. Il Cestino non e' qui: e' sempre in cima al gruppo e non si toglie. */
#ifndef SHORTCUTS_H
#define SHORTCUTS_H
#include "fileops.h"

#define SC_MAX 16
typedef struct { char path[SC_MAX][PATH_MAX]; int n; int custom; } ShortList;   /* custom: l'elenco l'ha toccato l'utente (si salva) */
enum { SC_OK = 0, SC_DUP, SC_FULL, SC_BAD };

static int sc_isdir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
static int sc_find(const ShortList *l, const char *path) { for (int i = 0; i < l->n; i++) if (!strcmp(l->path[i], path)) return i; return -1; }

/* una cartella si puo' fissare se e' dentro SD 1 o SD 2 (non la scheda stessa), non e' il cestino, e c'e' */
static int sc_ok_target(const char *path) {
    char c[PATH_MAX];
    if (!path || !*path || fo_canon(path, c) != 0 || !sc_isdir(c)) return 0;
    int ri = fo_root_of(c);
    if (ri < 0 || !strcmp(c, fo_roots[ri]) || fo_in_boot(c)) return 0;
    return fo_protect(c) != FO_P_TRASH;
}
static int sc_add(ShortList *l, const char *path) {
    char c[PATH_MAX];
    if (!sc_ok_target(path) || fo_canon(path, c) != 0) return SC_BAD;
    if (sc_find(l, c) >= 0) return SC_DUP;
    if (l->n >= SC_MAX) return SC_FULL;
    snprintf(l->path[l->n++], PATH_MAX, "%s", c);
    l->custom = 1;
    return SC_OK;
}
static void sc_remove(ShortList *l, int i) {
    if (i < 0 || i >= l->n) return;
    for (int k = i; k < l->n - 1; k++) memcpy(l->path[k], l->path[k + 1], PATH_MAX);
    l->n--; l->custom = 1;
}
/* predefinite (finche' l'utente non cambia niente): Roms e Saves della SD 1, se ci sono */
static void sc_defaults(ShortList *l, const char *root) {
    static const char *D[] = {"Roms", "Saves"};
    l->n = 0; l->custom = 0;
    for (unsigned i = 0; i < sizeof D / sizeof *D; i++) {
        char p[PATH_MAX];
        snprintf(p, sizeof p, "%s/%s", root, D[i]);
        if (sc_isdir(p) && l->n < SC_MAX) snprintf(l->path[l->n++], PATH_MAX, "%s", p);
    }
}
/* una riga del file di configurazione ("shortcuts=1" e "shortcut=percorso"); 1 se l'ha capita */
static int sc_parse(ShortList *l, const char *line) {
    if (!strncmp(line, "shortcuts=", 10)) { if (atoi(line + 10)) { if (!l->custom) { l->n = 0; } l->custom = 1; } return 1; }
    if (!strncmp(line, "shortcut=", 9)) {
        const char *p = line + 9;
        if (*p != '/' || l->n >= SC_MAX || sc_find(l, p) >= 0) return 1;
        snprintf(l->path[l->n++], PATH_MAX, "%s", p);   /* anche se la cartella e' sparita: si mostra spenta */
        return 1;
    }
    return 0;
}
static void sc_write(const ShortList *l, FILE *f) {
    if (!l->custom) return;
    fprintf(f, "shortcuts=1\n");
    for (int i = 0; i < l->n; i++) fprintf(f, "shortcut=%s\n", l->path[i]);
}
#endif
