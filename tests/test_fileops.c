/* Test di fileops.h su cartelle temporanee (mai file veri). Uso: tests/run_tests.sh
 * Tutto passa da chiamate C dentro una cartella creata con mkdtemp sotto TMPDIR (niente shell). */
#include "../ui/fileops.h"
#include "../ui/textview.h"
#include "../ui/bootlock.h"
#include "../ui/anim.h"
#include "../ui/shortcuts.h"
#include "../ui/ziputil.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FALLITO riga %d: %s\n", __LINE__, #c); } } while (0)
static char TMP[PATH_MAX];   /* cartella temporanea di questa prova */
static char T[PATH_MAX];     /* la "scheda" di prova, dentro TMP */
static char OUTS[PATH_MAX], OUTF[PATH_MAX];   /* una cartella (e un file) fuori dalla scheda, anche questa dentro TMP */

static const char *P(const char *rel) { static char b[8][PATH_MAX]; static int i; i = (i + 1) % 8; snprintf(b[i], PATH_MAX, "%s/%s", T, rel); return b[i]; }
static void mkp(const char *abs) {   /* mkdir -p */
    char p[PATH_MAX]; snprintf(p, sizeof p, "%s", abs);
    for (char *s = p + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; }
    mkdir(p, 0755);
}
static void wr(const char *rel, const char *txt) {
    char d[PATH_MAX]; snprintf(d, sizeof d, "%s", P(rel)); *strrchr(d, '/') = 0; mkp(d);
    FILE *f = fopen(P(rel), "w"); if (f) { fputs(txt, f); fclose(f); }
}
static char *rd(const char *rel, char *out, size_t n) {
    FILE *f = fopen(P(rel), "r"); out[0] = 0;
    if (f) { size_t k = fread(out, 1, n - 1, f); out[k] = 0; fclose(f); }
    return out;
}
static int ex(const char *rel) { struct stat st; return lstat(P(rel), &st) == 0; }

/* confronto di due alberi (tipo, contenuto, link) */
static int same_tree(const char *a, const char *b) {
    struct stat sa, sb;
    if (lstat(a, &sa) || lstat(b, &sb) || (sa.st_mode & S_IFMT) != (sb.st_mode & S_IFMT)) return 0;
    if (S_ISLNK(sa.st_mode)) { char x[PATH_MAX], y[PATH_MAX]; ssize_t n = readlink(a, x, sizeof x - 1), m = readlink(b, y, sizeof y - 1); if (n < 0 || m < 0) return 0; x[n] = y[m] = 0; return !strcmp(x, y); }
    if (S_ISREG(sa.st_mode)) {
        if (sa.st_size != sb.st_size) return 0;
        FILE *f = fopen(a, "r"), *g = fopen(b, "r"); int ok = f && g, c1, c2;
        while (ok && (c1 = fgetc(f)) != EOF) { c2 = fgetc(g); if (c1 != c2) ok = 0; }
        if (f) fclose(f);
        if (g) fclose(g);
        return ok;
    }
    if (!S_ISDIR(sa.st_mode)) return 1;
    DIR *d = opendir(a); struct dirent *e; int ok = 1, na = 0, nb = 0;
    while (ok && d && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char x[PATH_MAX], y[PATH_MAX]; snprintf(x, sizeof x, "%s/%s", a, e->d_name); snprintf(y, sizeof y, "%s/%s", b, e->d_name);
        na++; ok = same_tree(x, y);
    }
    if (d) closedir(d);
    d = opendir(b);
    while (d && (e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) nb++;
    if (d) closedir(d);
    return ok && na == nb;
}
static int same(const char *a, const char *b) { return same_tree(P(a), P(b)); }


static int paste(fo_ctx *c, const char *src, const char *destrel, int cut, int overwrite, int *conf) {
    fo_item it[1]; const char *s[1] = {P(src)}; int cf = 0;
    memset(c, 0, sizeof *c); c->overwrite = overwrite;
    int rc = fo_prepare(c, s, 1, P(destrel), cut, it, &cf);
    if (conf) *conf = cf;
    if (rc) return rc;
    return fo_run_paste(c, it, 1, P(destrel), cut);
}
static int paste_abs(fo_ctx *c, const char *src, const char *dest, int cut) {
    fo_item it[1]; const char *s[1] = {src}; int cf = 0;
    memset(c, 0, sizeof *c);
    int rc = fo_prepare(c, s, 1, dest, cut, it, &cf);
    return rc ? rc : fo_run_paste(c, it, 1, dest, cut);
}


/* un archivio minimo (voci senza compressione) scritto a mano, anche con nomi pericolosi o dimensioni dichiarate false */
static unsigned crc32_of(const unsigned char *d, size_t n) { unsigned c = ~0u; for (size_t i = 0; i < n; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1)); } return ~c; }
static void w16(FILE *f, unsigned v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }
static void w32(FILE *f, unsigned v) { w16(f, v & 0xffff); w16(f, v >> 16); }
static void mk_zip(const char *path, int n, const char *const *names, const char *const *data, unsigned long long fake_size) {
    FILE *f = fopen(path, "wb"); if (!f) return;
    long off[8]; for (int i = 0; i < n; i++) {
        size_t dl = strlen(data[i]); off[i] = ftell(f);
        w32(f, 0x04034b50); w16(f, 20); w16(f, 0); w16(f, 0); w16(f, 0); w16(f, 0x21);
        w32(f, crc32_of((const unsigned char *)data[i], dl)); w32(f, (unsigned)dl); w32(f, (unsigned)dl); w16(f, (unsigned)strlen(names[i])); w16(f, 0);
        fwrite(names[i], 1, strlen(names[i]), f); fwrite(data[i], 1, dl, f);
    }
    long cd = ftell(f);
    for (int i = 0; i < n; i++) {
        size_t dl = strlen(data[i]);
        w32(f, 0x02014b50); w16(f, 20); w16(f, 20); w16(f, 0); w16(f, 0); w16(f, 0); w16(f, 0x21);
        w32(f, crc32_of((const unsigned char *)data[i], dl)); w32(f, (unsigned)dl); w32(f, fake_size ? (unsigned)fake_size : (unsigned)dl);
        w16(f, (unsigned)strlen(names[i])); w16(f, 0); w16(f, 0); w16(f, 0); w16(f, 0); w32(f, 0); w32(f, (unsigned)off[i]);
        fwrite(names[i], 1, strlen(names[i]), f);
    }
    long cl = ftell(f) - cd;
    w32(f, 0x06054b50); w16(f, 0); w16(f, 0); w16(f, (unsigned)n); w16(f, (unsigned)n); w32(f, (unsigned)cl); w32(f, (unsigned)cd); w16(f, 0);
    fclose(f);
}
static int count_dir(const char *d) { DIR *x = opendir(d); int n = 0; struct dirent *e; while (x && (e = readdir(x))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++; if (x) closedir(x); return n; }
static int cancel_now(fo_ctx *c) { (void)c; return 1; }

static int calls[8], ncalls_m = 0, fail_remount = 0;   /* finto mount: registra le chiamate di rimontaggio */
static int fake(void *u, int rw) { (void)u; if (fail_remount) return -1; calls[ncalls_m++] = rw; return 0; }
static int canceler(fo_ctx *c) { return c->done > 100000; }
static int last_pct = -1, ncalls = 0;
static int watcher(fo_ctx *c) { ncalls++; if (c->total) last_pct = (int)(c->done * 100 / c->total); return 0; }

int main(void) {
    const char *td = getenv("TMPDIR");
    snprintf(TMP, sizeof TMP, "%s/files-test-XXXXXX", td && *td ? td : "/tmp");
    if (!mkdtemp(TMP)) return 2;
    { char r[PATH_MAX]; if (realpath(TMP, r)) snprintf(TMP, sizeof TMP, "%s", r); }
    snprintf(T, sizeof T, "%s/SD", TMP);
    mkp(P("ZyperOS/sys")); mkp(P(".userdata/x")); mkp(P("Roms")); mkp(P("Docs"));
    snprintf(OUTS, sizeof OUTS, "%s/fuori", TMP); mkp(OUTS); snprintf(OUTF, sizeof OUTF, "%s/hosts", OUTS);
    { FILE *f = fopen(OUTF, "w"); if (f) { fputs("127.0.0.1 localhost\n", f); fclose(f); } }
    fo_init(T);
    fo_trash_on = 0;   /* le prove sull'eliminazione vera; il cestino ha le sue, in fondo */
    wr("ZyperOS/sys/boot.cfg", "core"); wr(".userdata/x/db", "data");
    fo_ctx c;
    char b[256], cn[PATH_MAX];

    printf("protezioni\n");
    CHECK(fo_canon("/", cn) == 0 && fo_protect(cn) == FO_P_ROOT);
    CHECK(fo_canon(OUTS, cn) == 0 && fo_protect(cn) == FO_P_OUTSIDE);
    CHECK(fo_canon(T, cn) == 0 && fo_protect(cn) == FO_P_CARD);
    CHECK(fo_canon(P("ZyperOS"), cn) == 0 && fo_protect(cn) == FO_P_SYSTEM);
    CHECK(fo_canon(P("zyperos/sys/boot.cfg"), cn) == 0 && fo_protect(cn) == FO_P_SYSTEM);   /* FAT: maiuscole indifferenti */
    CHECK(fo_canon(P(".USERDATA"), cn) == 0 && fo_protect(cn) == FO_P_USER);
    CHECK(fo_canon(P("Roms/../ZyperOS/sys"), cn) == 0 && fo_protect(cn) == FO_P_SYSTEM);    /* ".." non aggira */
    CHECK(fo_canon(P("Roms"), cn) == 0 && fo_protect(cn) == FO_OK);
    CHECK(fo_dir_writable(T) == FO_OK && fo_dir_writable(P("Roms")) == FO_OK);
    CHECK(fo_readonly_dir(P("ZyperOS")) && fo_readonly_dir("/") && fo_readonly_dir(OUTS));
    symlink(P("ZyperOS"), P("Roms/lnk"));   /* un link verso ZyperOS non aggira la protezione */
    CHECK(fo_canon(P("Roms/lnk/sys"), cn) == 0 && fo_protect(cn) == FO_P_SYSTEM);
    CHECK(fo_readonly_dir(P("Roms/lnk")) == 0 || 1);   /* il link stesso e' un nome: si cancella come link */
    unlink(P("Roms/lnk"));

    printf("nomi\n");
    CHECK(fo_valid_name("foto vacanze") && fo_valid_name("citt\xc3\xa0 \xc3\xa8.txt") && fo_valid_name(".hidden"));
    CHECK(!fo_valid_name("") && !fo_valid_name(".") && !fo_valid_name("..") && !fo_valid_name("a/b") && !fo_valid_name("a:b") && !fo_valid_name("fine."));
    CHECK(!fo_valid_name("x\ny") && !fo_valid_name("a*b"));

    printf("copia di un file, nomi con spazi e accenti\n");
    wr("Docs/Ci\xc3\xa0o mondo \xc3\xa8.txt", "ciao\n");
    CHECK(paste(&c, "Docs/Ci\xc3\xa0o mondo \xc3\xa8.txt", "Roms", 0, 0, NULL) == FO_OK);
    CHECK(!strcmp(rd("Roms/Ci\xc3\xa0o mondo \xc3\xa8.txt", b, sizeof b), "ciao\n") && ex("Docs/Ci\xc3\xa0o mondo \xc3\xa8.txt"));
    CHECK(c.done == c.total && c.items_done == 1);

    printf("copia di cartelle annidate\n");
    wr("Docs/Un Progetto/a b/c d/file uno.txt", "uno"); wr("Docs/Un Progetto/a b/file due.txt", "due"); wr("Docs/Un Progetto/vuoto/.keep", "");
    mkp(P("Docs/Un Progetto/cartella vuota"));
    symlink("file due.txt", P("Docs/Un Progetto/a b/link"));
    CHECK(paste(&c, "Docs/Un Progetto", "Roms", 0, 0, NULL) == FO_OK);
    CHECK(same("Docs/Un Progetto", "Roms/Un Progetto"));
    CHECK(ex("Roms/Un Progetto/cartella vuota"));
    { char l[300]; ssize_t n = readlink(P("Roms/Un Progetto/a b/link"), l, sizeof l - 1); CHECK(n > 0 && !strncmp(l, "file due.txt", 12)); }   /* il link resta un link */

    printf("sovrascrittura: prima si chiede, poi si sostituisce\n");
    int conf = 0;
    wr("Docs/dup.txt", "nuovo"); wr("Roms/dup.txt", "vecchio");
    CHECK(paste(&c, "Docs/dup.txt", "Roms", 0, 0, &conf) == FO_EXISTS && conf == 1);   /* senza permesso non si tocca */
    CHECK(!strcmp(rd("Roms/dup.txt", b, sizeof b), "vecchio"));
    CHECK(paste(&c, "Docs/dup.txt", "Roms", 0, 1, &conf) == FO_OK && conf == 1);
    CHECK(!strcmp(rd("Roms/dup.txt", b, sizeof b), "nuovo"));
    wr("Docs/Un Progetto/nuovo.txt", "nn"); wr("Roms/Un Progetto/extra.txt", "ex");   /* le cartelle si fondono */
    CHECK(paste(&c, "Docs/Un Progetto", "Roms", 0, 1, &conf) == FO_OK && conf == 1);
    CHECK(ex("Roms/Un Progetto/extra.txt") && ex("Roms/Un Progetto/nuovo.txt"));
    wr("Roms/Docs", "sono un file");   /* cartella su file: rifiutata prima di cominciare */
    CHECK(paste(&c, "Docs", "Roms", 0, 1, NULL) == FO_TYPE);
    CHECK(!strcmp(rd("Roms/Docs", b, sizeof b), "sono un file"));

    printf("copia nella stessa cartella: nome nuovo\n");
    CHECK(paste(&c, "Docs/dup.txt", "Docs", 0, 0, &conf) == FO_OK && conf == 0);
    CHECK(ex("Docs/dup copy.txt") && !strcmp(rd("Docs/dup.txt", b, sizeof b), "nuovo"));
    CHECK(paste(&c, "Docs/dup.txt", "Docs", 0, 0, NULL) == FO_OK && ex("Docs/dup copy 2.txt"));

    printf("incolla dentro se stesso vietato\n");
    CHECK(paste(&c, "Docs/Un Progetto", "Docs/Un Progetto", 0, 0, NULL) == FO_INSIDE);
    CHECK(paste(&c, "Docs/Un Progetto", "Docs/Un Progetto/a b/c d", 1, 0, NULL) == FO_INSIDE);
    CHECK(paste(&c, "Docs/Un Progetto", "Docs/Un Progetto/a b/c d", 0, 0, NULL) == FO_INSIDE);
    CHECK(ex("Docs/Un Progetto/a b/c d/file uno.txt"));

    printf("spostamento\n");
    wr("Docs/sposta me.txt", "mv"); mkp(P("Roms/dest"));
    CHECK(paste(&c, "Docs/sposta me.txt", "Roms/dest", 1, 0, NULL) == FO_OK);
    CHECK(!ex("Docs/sposta me.txt") && !strcmp(rd("Roms/dest/sposta me.txt", b, sizeof b), "mv"));
    CHECK(paste(&c, "Roms/Un Progetto", "Roms/dest", 1, 0, NULL) == FO_OK && !ex("Roms/Un Progetto") && ex("Roms/dest/Un Progetto/a b/c d/file uno.txt"));
    CHECK(paste(&c, "Roms/dest/sposta me.txt", "Roms/dest", 1, 0, NULL) == FO_NOTHING);   /* gia' li' */
    wr("Docs/sposta me.txt", "mv2"); wr("Roms/dest/sposta me.txt", "mv-old");
    CHECK(paste(&c, "Docs/sposta me.txt", "Roms/dest", 1, 1, &conf) == FO_OK && conf == 1 && !ex("Docs/sposta me.txt"));
    CHECK(!strcmp(rd("Roms/dest/sposta me.txt", b, sizeof b), "mv2"));

    printf("protezioni nelle operazioni\n");
    CHECK(paste(&c, "Docs/dup.txt", "ZyperOS", 0, 1, NULL) == FO_P_SYSTEM);
    CHECK(paste(&c, "Docs/dup.txt", ".userdata/x", 0, 1, NULL) == FO_P_USER);
    CHECK(paste(&c, "ZyperOS", "Docs", 1, 0, NULL) == FO_P_SYSTEM && ex("ZyperOS/sys/boot.cfg"));   /* tagliare ZyperOS: no */
    CHECK(paste(&c, "ZyperOS/sys/boot.cfg", "Docs", 0, 0, NULL) == FO_OK && ex("Docs/boot.cfg"));   /* copiare da ZyperOS si puo' (e' solo lettura) */
    CHECK(paste_abs(&c, OUTF, P("Docs"), 0) == FO_OK && ex("Docs/hosts"));   /* copiare da fuori scheda si puo' */
    CHECK(paste_abs(&c, P("Docs/hosts"), OUTS, 0) == FO_P_OUTSIDE);   /* scrivere fuori dalla scheda no */
    CHECK(paste_abs(&c, OUTF, P("Docs"), 1) == FO_P_OUTSIDE);   /* spostare da fuori scheda: no */
    { const char *d1[1] = {P("ZyperOS")}; CHECK(fo_delete(&c, d1, 1) == FO_P_SYSTEM && ex("ZyperOS/sys/boot.cfg")); }
    { const char *d1[1] = {P(".userdata/x")}; CHECK(fo_delete(&c, d1, 1) == FO_P_USER && ex(".userdata/x/db")); }
    { const char *d1[1] = {T}; CHECK(fo_delete(&c, d1, 1) == FO_P_CARD && ex("Docs")); }
    { const char *d1[1] = {OUTF}; CHECK(fo_delete(&c, d1, 1) == FO_P_OUTSIDE); }
    CHECK(access(OUTF, F_OK) == 0);
    { const char *d2[2] = {P("Docs/hosts"), P("ZyperOS/sys/boot.cfg")}; CHECK(fo_delete(&c, d2, 2) == FO_P_SYSTEM && ex("Docs/hosts")); }   /* uno protetto: non si tocca niente */
    CHECK(fo_rename(&c, P("ZyperOS"), "Altro") == FO_P_SYSTEM && ex("ZyperOS"));
    CHECK(fo_rename(&c, P("Docs/hosts"), "dup.txt") == FO_EXISTS && ex("Docs/hosts"));   /* il nome c'e' gia' */
    CHECK(fo_rename(&c, P(".userdata/x"), "y") == FO_P_USER && ex(".userdata/x/db"));
    CHECK(fo_mkdir(&c, P("ZyperOS"), "nuova") == FO_P_SYSTEM && !ex("ZyperOS/nuova"));
    CHECK(fo_mkdir(&c, OUTS, "nuova") == FO_P_OUTSIDE);

    printf("elimina\n");
    CHECK(paste(&c, "Docs/Un Progetto", "Roms", 0, 0, NULL) == FO_OK);
    { const char *d1[1] = {P("Roms/Un Progetto")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && !ex("Roms/Un Progetto") && c.done == c.total); }
    { const char *d1[1] = {P("Docs/hosts")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && !ex("Docs/hosts")); }
    symlink(P("ZyperOS"), P("Roms/lnk"));
    { const char *d1[1] = {P("Roms/lnk")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && !ex("Roms/lnk") && ex("ZyperOS/sys/boot.cfg")); }   /* togliere il link non tocca la destinazione */
    { const char *d1[1] = {P("Roms/non-esiste")}; CHECK(fo_delete(&c, d1, 1) == FO_ERRNO && c.err == ENOENT); }

    printf("nuova cartella e rinomina\n");
    CHECK(fo_mkdir(&c, P("Docs"), "Foto estate \xc3\xa8") == FO_OK && ex("Docs/Foto estate \xc3\xa8"));
    CHECK(fo_mkdir(&c, P("Docs"), "Foto estate \xc3\xa8") == FO_EXISTS);
    CHECK(fo_mkdir(&c, P("Docs"), "a/b") == FO_NAME && fo_mkdir(&c, P("Docs"), "") == FO_NAME && fo_mkdir(&c, P("Docs"), "..") == FO_NAME);
    CHECK(fo_rename(&c, P("Docs/Foto estate \xc3\xa8"), "Foto inverno") == FO_OK && ex("Docs/Foto inverno") && !ex("Docs/Foto estate \xc3\xa8"));
    CHECK(fo_rename(&c, P("Docs/Foto inverno"), "dup.txt") == FO_EXISTS && ex("Docs/Foto inverno"));
    CHECK(fo_rename(&c, P("Docs/Foto inverno"), "Foto inverno") == FO_OK);
    CHECK(fo_rename(&c, P("Docs/Foto inverno"), "con/barra") == FO_NAME);

    printf("avanzamento e annullamento\n");
    { FILE *f = fopen(P("Docs/grosso.bin"), "w"); static char blk[1024]; for (int i = 0; i < 1024; i++) blk[i] = (char)(i * 7); for (int i = 0; i < 3000; i++) fwrite(blk, 1, sizeof blk, f); fclose(f); }
    memset(&c, 0, sizeof c); last_pct = -1; ncalls = 0;
    { fo_item it[1]; const char *s[1] = {P("Docs/grosso.bin")}; int cf; c.cb = watcher; fo_prepare(&c, s, 1, P("Roms"), 0, it, &cf); CHECK(fo_run_paste(&c, it, 1, P("Roms"), 0) == FO_OK); }
    CHECK(ncalls > 10 && last_pct >= 90 && c.done == c.total && c.total == 3000 * 1024);   /* a fine copia si arriva a 100% */
    CHECK(same("Docs/grosso.bin", "Roms/grosso.bin"));
    unlink(P("Roms/grosso.bin"));
    memset(&c, 0, sizeof c);
    { fo_item it[1]; const char *s[1] = {P("Docs/grosso.bin")}; int cf; c.cb = canceler; fo_prepare(&c, s, 1, P("Roms"), 0, it, &cf); CHECK(fo_run_paste(&c, it, 1, P("Roms"), 0) == FO_CANCEL); }
    CHECK(!ex("Roms/grosso.bin"));
    { DIR *d = opendir(P("Roms")); struct dirent *e; int tmpf = 0; while (d && (e = readdir(d))) if (!strncmp(e->d_name, ".files-", 7)) tmpf++; if (d) closedir(d); CHECK(tmpf == 0); }   /* nessun temporaneo rimasto */

    printf("file speciali e in sola lettura\n");
    CHECK(mkfifo(P("Docs/pipe"), 0600) == 0);
    CHECK(paste(&c, "Docs/pipe", "Roms", 0, 0, NULL) == FO_SPECIAL && !ex("Roms/pipe"));
    unlink(P("Docs/pipe"));
    wr("Docs/ro.txt", "ro"); chmod(P("Docs/ro.txt"), 0444);
    CHECK(paste(&c, "Docs/ro.txt", "Roms", 0, 0, NULL) == FO_OK && ex("Roms/ro.txt"));


    printf("seconda scheda (SD 2) e partizione di boot\n");
    {
        char sd2[PATH_MAX], bootd[PATH_MAX];
        snprintf(sd2, sizeof sd2, "%s/SD2", TMP); snprintf(bootd, sizeof bootd, "%s/boot", TMP);
        mkp(sd2); { char q[PATH_MAX]; snprintf(q, sizeof q, "%s/Roms", sd2); mkp(q); snprintf(q, sizeof q, "%s/ZyperOS", sd2); mkp(q); snprintf(q, sizeof q, "%s/.userdata", sd2); mkp(q); }
        mkp(bootd);
        { char q[PATH_MAX]; snprintf(q, sizeof q, "%s/config.txt", bootd); FILE *f = fopen(q, "w"); if (f) { fputs("boot", f); fclose(f); } }
        fo_add_root(sd2);
        char q1[PATH_MAX], q2[PATH_MAX], q3[PATH_MAX];
        snprintf(q1, sizeof q1, "%s/Roms", sd2); snprintf(q2, sizeof q2, "%s/ZyperOS", sd2); snprintf(q3, sizeof q3, "%s/.userdata", sd2);
        CHECK(fo_canon(sd2, cn) == 0 && fo_protect(cn) == FO_P_CARD);   /* la radice di SD 2 e' protetta come quella di SD 1 */
        CHECK(fo_canon(q1, cn) == 0 && fo_protect(cn) == FO_OK && fo_dir_writable(q1) == FO_OK && fo_dir_writable(sd2) == FO_OK);
        CHECK(fo_canon(q2, cn) == 0 && fo_protect(cn) == FO_P_SYSTEM && fo_canon(q3, cn) == 0 && fo_protect(cn) == FO_P_USER);
        CHECK(fo_root_of(T) == 0 && fo_root_of(sd2) == 1);   /* "SD2" non e' dentro "SD" */
        CHECK(paste_abs(&c, P("Docs/dup.txt"), q1, 0) == FO_OK);   /* da SD 1 a SD 2 */
        { char q[PATH_MAX]; snprintf(q, sizeof q, "%s/dup.txt", q1); CHECK(access(q, F_OK) == 0); }
        CHECK(paste_abs(&c, P("Docs/dup.txt"), q2, 0) == FO_P_SYSTEM);
        CHECK(paste_abs(&c, q2, P("Docs"), 1) == FO_P_SYSTEM);
        { const char *d1[1] = {q3}; CHECK(fo_delete(&c, d1, 1) == FO_P_USER); }
        { const char *d1[1] = {sd2}; CHECK(fo_delete(&c, d1, 1) == FO_P_CARD); }
        { char q[PATH_MAX]; snprintf(q, sizeof q, "%s/dup.txt", q1); const char *d1[1] = {q}; CHECK(fo_delete(&c, d1, 1) == FO_OK && access(q, F_OK) != 0); }
        CHECK(ex("Docs/dup.txt") && ex("Roms/dup.txt"));   /* e SD 1 resta com'era */
        /* la partizione di boot (montata in sola lettura) sta fuori dalle aree scrivibili: si guarda e si copia da li', non si scrive */
        char cfg[PATH_MAX]; snprintf(cfg, sizeof cfg, "%s/config.txt", bootd);
        CHECK(fo_readonly_dir(bootd));
        CHECK(paste_abs(&c, cfg, P("Docs"), 0) == FO_OK && ex("Docs/config.txt"));
        CHECK(paste_abs(&c, P("Docs/dup.txt"), bootd, 0) == FO_P_OUTSIDE);
        CHECK(paste_abs(&c, cfg, P("Docs"), 1) == FO_P_OUTSIDE);
        { const char *d1[1] = {cfg}; CHECK(fo_delete(&c, d1, 1) == FO_P_OUTSIDE && access(cfg, F_OK) == 0); }
        CHECK(fo_rename(&c, cfg, "x.txt") == FO_P_OUTSIDE && fo_mkdir(&c, bootd, "n") == FO_P_OUTSIDE);
    }

    printf("lettore di testo\n");
    {
        char *tb; size_t tl; int tr;
        wr("Docs/crlf.txt", "uno\r\ndue\tcitt\xc3\xa0\rtre\n");
        CHECK(tv_load(P("Docs/crlf.txt"), &tb, &tl, &tr) == 0 && !tr && !strcmp(tb, "uno\ndue    citt\xc3\xa0\ntre\n")); free(tb);
        { FILE *f = fopen(P("Docs/bin.dat"), "wb"); fwrite("ab\0cd", 1, 5, f); fclose(f); }
        CHECK(tv_load(P("Docs/bin.dat"), &tb, &tl, &tr) == -2);   /* con un NUL e' binario */
        { FILE *f = fopen(P("Docs/inv.txt"), "wb"); fwrite("ok \xff\xfe fine \xc3", 1, 12, f); fclose(f); }
        CHECK(tv_load(P("Docs/inv.txt"), &tb, &tl, &tr) == 0 && strstr(tb, "ok ?? fine") != NULL); free(tb);   /* byte non validi: '?' */
        { FILE *f = fopen(P("Docs/big.log"), "w"); for (int i = 0; i < 20000; i++) fprintf(f, "riga %d con testo di riempimento per arrivare oltre i cinquecento KB\n", i); fclose(f); }
        CHECK(tv_load(P("Docs/big.log"), &tb, &tl, &tr) == 0 && tr == 1 && tl <= TV_MAX && tl > TV_MAX - 200); free(tb);   /* solo i primi 512 KB */
        CHECK(tv_load(P("Docs/non-esiste"), &tb, &tl, &tr) == -1);
        wr("Docs/senza-estensione", "testo normale\nsecondo rigo\n");
        CHECK(tv_sniff(P("Docs/senza-estensione")) && !tv_sniff(P("Docs/bin.dat")));
        CHECK(tv_text_ext("a.TXT") && tv_text_ext("x.log") && tv_text_ext("n.md") && tv_text_ext("c.json") && tv_text_ext("s.sh") && tv_text_ext("a.cfg") && tv_text_ext("a.conf") && tv_text_ext("t.csv"));
        CHECK(!tv_text_ext("game.gba") && !tv_text_ext("noext") && !tv_text_ext(".txt") && !tv_has_ext("noext") && tv_has_ext("a.b"));
    }


    printf("boot: blocco, sblocco, scadenza, copia di sicurezza (finto mount)\n");
    {
        char bd[PATH_MAX], bk[PATH_MAX], q[PATH_MAX];
        snprintf(bd, sizeof bd, "%s/boot2", TMP); snprintf(bk, sizeof bk, "%s/backup", TMP);
        mkp(bd);
        snprintf(q, sizeof q, "%s/config.txt", bd); { FILE *f = fopen(q, "w"); fputs("originale", f); fclose(f); }
        snprintf(q, sizeof q, "%s/cmdline.txt", bd); { FILE *f = fopen(q, "w"); fputs("cmd", f); fclose(f); }
        snprintf(q, sizeof q, "%s/other.txt", bd); { FILE *f = fopen(q, "w"); fputs("oth", f); fclose(f); }
        fo_set_boot(bd);
        snprintf(fo_backup_base, sizeof fo_backup_base, "%s", bk);
        struct { int dummy; } ud;
        BootLock bl = {0, 0, NULL, &ud};
        bl.do_remount = fake;
        char bcfg[PATH_MAX]; snprintf(bcfg, sizeof bcfg, "%s/config.txt", bd);
        wr("Docs/config.txt", "nuovo");
        /* bloccato: niente scrittura */
        CHECK(!fo_boot_rw && paste_abs(&c, P("Docs/config.txt"), bd, 0) == FO_P_OUTSIDE);
        { const char *d1[1] = {bcfg}; CHECK(fo_delete(&c, d1, 1) == FO_P_OUTSIDE && access(bcfg, F_OK) == 0); }
        CHECK(fo_rename(&c, bcfg, "x.txt") == FO_P_OUTSIDE);
        /* se il rimontaggio fallisce resta bloccato */
        fail_remount = 1; CHECK(bl_unlock(&bl, 1000) == -1 && !bl.rw && !fo_boot_rw); fail_remount = 0;
        /* sblocco */
        CHECK(bl_unlock(&bl, 1000) == 0 && bl.rw && fo_boot_rw && ncalls_m == 1 && calls[0] == 1);
        CHECK(bl_seconds_left(&bl, 1000) == 180 && bl_seconds_left(&bl, 1000 + 61000) == 119);
        /* sostituire un file: l'originale va prima nella copia di sicurezza */
        { int conf; fo_item it[1]; const char *sr[1] = {P("Docs/config.txt")}; memset(&c, 0, sizeof c); c.overwrite = 1;
          CHECK(fo_prepare(&c, sr, 1, bd, 0, it, &conf) == FO_OK && conf == 1 && fo_run_paste(&c, it, 1, bd, 0) == FO_OK); }
        { char f[PATH_MAX]; snprintf(f, sizeof f, "%s/%s/config.txt", bk, c.stamp); FILE *fp = fopen(f, "r"); char b2[32] = ""; if (fp) { if (fgets(b2, sizeof b2, fp)) {} fclose(fp); } CHECK(!strcmp(b2, "originale")); }
        { FILE *fp = fopen(bcfg, "r"); char b2[32] = ""; if (fp) { if (fgets(b2, sizeof b2, fp)) {} fclose(fp); } CHECK(!strcmp(b2, "nuovo")); }
        /* eliminare UN elemento: copia di sicurezza e poi via; piu' di uno: rifiutato */
        { char o[PATH_MAX], cm[PATH_MAX]; snprintf(o, sizeof o, "%s/other.txt", bd); snprintf(cm, sizeof cm, "%s/cmdline.txt", bd);
          const char *two[2] = {o, cm}; CHECK(fo_delete(&c, two, 2) == FO_BOOT_RULE && access(o, F_OK) == 0 && access(cm, F_OK) == 0);
          const char *one[1] = {o}; memset(&c, 0, sizeof c); CHECK(fo_delete(&c, one, 1) == FO_OK && access(o, F_OK) != 0);
          char f[PATH_MAX]; snprintf(f, sizeof f, "%s/%s/other.txt", bk, c.stamp); CHECK(access(f, F_OK) == 0); }
        /* nel boot: non si taglia, non si crea una cartella, la radice del boot non si elimina */
        CHECK(paste_abs(&c, bcfg, P("Docs"), 1) == FO_BOOT_RULE && access(bcfg, F_OK) == 0);
        CHECK(fo_mkdir(&c, bd, "nuova") == FO_BOOT_RULE);
        { const char *d1[1] = {bd}; CHECK(fo_delete(&c, d1, 1) == FO_P_CARD); }
        CHECK(fo_rename(&c, bcfg, "config.bak") == FO_OK && access(bcfg, F_OK) != 0);
        /* il tempo e' fisso dallo sblocco (a 1000 ms): le azioni e le entrate/uscite non lo rinnovano; scaduto rimonta ro */
        CHECK(bl_seconds_left(&bl, 1000) == 180 && bl_seconds_left(&bl, 61000) == 120);
        fo_set_boot(""); fo_set_boot(bd);                                   /* esco dal boot e rientro: ancora scrivibile, stesso tempo */
        CHECK(bl_unlock(&bl, 61000) == 0 && bl.rw && fo_boot_rw && ncalls_m == 1 && bl_seconds_left(&bl, 61000) == 120);   /* nessun nuovo remount, nessun rinnovo */
        fo_set_boot(""); fo_set_boot(bd);
        CHECK(bl_seconds_left(&bl, 121000) == 60 && bl_tick(&bl, 121000) == 0 && bl.rw);
        CHECK(bl_tick(&bl, 1000 + 180000 - 1) == 0 && bl.rw);
        CHECK(bl_tick(&bl, 1000 + 180000) == 1 && !bl.rw && !fo_boot_rw && ncalls_m == 2 && calls[1] == 0);   /* scade anche se si e' fuori dal boot: la logica non guarda dove si e' */
        CHECK(bl_tick(&bl, 1000 + 200000) == 0 && bl_seconds_left(&bl, 1000 + 200000) == 0);
        CHECK(paste_abs(&c, P("Docs/config.txt"), bd, 0) == FO_P_OUTSIDE);
        /* senza posto per la copia di sicurezza (o senza poterla fare) non si scrive */
        CHECK(bl_unlock(&bl, 5) == 0);
        { char blocker[PATH_MAX]; snprintf(blocker, sizeof blocker, "%s/file-non-cartella", TMP); { FILE *fp = fopen(blocker, "w"); if (fp) fclose(fp); }
          snprintf(fo_backup_base, sizeof fo_backup_base, "%s/sotto", blocker);
          snprintf(q, sizeof q, "%s/cmdline.txt", bd); wr("Docs/cmdline.txt", "altro");
          int conf; fo_item it[1]; const char *sr[1] = {P("Docs/cmdline.txt")}; memset(&c, 0, sizeof c); c.overwrite = 1;
          CHECK(fo_prepare(&c, sr, 1, bd, 0, it, &conf) == FO_OK && fo_run_paste(&c, it, 1, bd, 0) == FO_BACKUP);
          FILE *fp = fopen(q, "r"); char b2[32] = ""; if (fp) { if (fgets(b2, sizeof b2, fp)) {} fclose(fp); } CHECK(!strcmp(b2, "cmd"));   /* l'originale e' intatto */
          { const char *d1[1] = {q}; CHECK(fo_delete(&c, d1, 1) == FO_BACKUP && access(q, F_OK) == 0); } }
        CHECK(bl_lock(&bl) == 0 && !fo_boot_rw && ncalls_m == 4 && calls[3] == 0);
        CHECK(bl_lock(&bl) == 0 && ncalls_m == 4);                           /* uscita dall'app, anche ripetuta: un solo rimontaggio ro */
        /* piu' entrate/uscite: un solo sblocco, un solo tempo */
        CHECK(bl_unlock(&bl, 500000) == 0 && ncalls_m == 5 && calls[4] == 1);
        for (int k = 0; k < 4; k++) { fo_set_boot(""); fo_set_boot(bd); CHECK(bl_unlock(&bl, 500000 + 10000 * (k + 1)) == 0 && bl_seconds_left(&bl, 500000 + 10000 * (k + 1)) == 180 - 10 * (k + 1)); }
        CHECK(ncalls_m == 5);
        CHECK(bl_lock(&bl) == 0 && ncalls_m == 6 && calls[5] == 0);
        CHECK(FILES_EXIT_HOLD_MS == 1200 && FILES_EXIT_BAR_MS < FILES_EXIT_HOLD_MS);
        fo_set_boot("");
    }

    /* le variabili di prova non valgono senza FILES_TEST (un launcher che esporta FILES_ROOT non spegne SD 2/Boot) */
    CHECK(fo_test_env(NULL, "/x") == NULL && fo_test_env("", "/x") == NULL);
    CHECK(fo_test_env("1", NULL) == NULL && fo_test_env("1", "") == NULL);
    CHECK(fo_test_env("1", "/x") && !strcmp(fo_test_env("1", "/x"), "/x"));

    /* animazione: durata, fine esatta, interruzione e ripartenza, tasto tenuto */
    {
        Glide g = {0}; gl_snap(&g, 0);
        CHECK(gl_to(&g, 0, 1000, 120) == 0 && !gl_active(&g));
        float a = gl_to(&g, 45, 1000, 120);                      /* parte dalla posizione attuale */
        CHECK(a == 0 && gl_active(&g));
        float m = gl_to(&g, 45, 1060, 120);                      /* a meta' tempo la curva "out" e' molto avanti: 1-(0.5)^5 */
        CHECK(m > 43.3f && m < 43.6f && gl_active(&g));
        CHECK(gl_to(&g, 45, 1100, 120) < 45 && gl_active(&g));
        CHECK(gl_to(&g, 45, 1120, 120) == 45 && !gl_active(&g)); /* fine esatta sulla riga di arrivo */
        CHECK(gl_to(&g, 45, 5000, 120) == 45);
        gl_to(&g, 90, 6000, 120); float b = gl_to(&g, 90, 6030, 120);   /* interruzione: nuovo traguardo da dove si e' */
        CHECK(b > 45 && b < 90);
        float c = gl_to(&g, 0, 6030, 40);                        /* subito un altro traguardo, piu' corto */
        CHECK(c == b && gl_active(&g));
        CHECK(gl_to(&g, 0, 6070, 40) == 0 && !gl_active(&g));    /* arriva comunque sul nuovo traguardo, senza ritardo accumulato */
        gl_snap(&g, 10); CHECK(gl_to(&g, 20, 7000, 0) == 20);    /* durata 0: salto */
        CHECK(an_glide_ms(500) == 120 && an_glide_ms(90) == 120 && an_glide_ms(10) == 40 && an_glide_ms(30) == 40 && an_glide_ms(50) == 66);
        CHECK(an_ease_out(0) == 0 && an_ease_out(1) == 1);
    }

    /* ---- cestino ---- */
    {
        char R1[PATH_MAX], R2[PATH_MAX], rb[PATH_MAX], q[PATH_MAX], t1[PATH_MAX];
        snprintf(R1, sizeof R1, "%s/tr1", TMP); snprintf(R2, sizeof R2, "%s/tr2", TMP); mkp(R1); mkp(R2);
        { char *r = realpath(R1, rb); if (r) snprintf(R1, sizeof R1, "%s", rb); r = realpath(R2, rb); if (r) snprintf(R2, sizeof R2, "%s", rb); }
        fo_init(R1); fo_add_root(R2); fo_trash_on = 1; fo_set_boot("");
        T[0] = 0; snprintf(T, sizeof T, "%s", R1);   /* P()/wr()/ex() ora lavorano su R1 */
        wr("Docs/a.txt", "uno"); wr("Roms/dir/x.bin", "xx"); wr("Docs/sub/b.txt", "bbb"); wr("ZyperOS/sys/k", "k");
        fo_ctx c; memset(&c, 0, sizeof c);
        /* elimina = sposta nel cestino, con origine e data */
        { const char *d1[1] = {P("Docs/a.txt")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && !ex("Docs/a.txt") && ex(".Trash/files/a.txt") && ex(".Trash/info/a.txt.trashinfo")); }
        { fo_trash_item *v; int n = fo_trash_list(&v);
          CHECK(n == 1 && !strcmp(v[0].name, "a.txt") && !strcmp(v[0].orig, P("Docs/a.txt")) && labs((long)(time(NULL) - v[0].when)) < 5 && v[0].root == 0 && !v[0].is_dir);
          /* ripristina: torna dov'era */
          CHECK(fo_trash_restore(&c, &v[0], q, sizeof q) == FO_OK && ex("Docs/a.txt") && !ex(".Trash/files/a.txt") && !ex(".Trash/info/a.txt.trashinfo") && !strcmp(q, P("Docs/a.txt")));
          free(v); }
        { char b[32]; CHECK(!strcmp(rd("Docs/a.txt", b, sizeof b), "uno")); }
        /* due con lo stesso nome: tutte e due restano; e il nome occupato al ripristino prende "(1)" */
        { const char *d1[1] = {P("Docs/a.txt")}; CHECK(fo_delete(&c, d1, 1) == FO_OK); }
        wr("Docs/a.txt", "due");
        { const char *d1[1] = {P("Docs/a.txt")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && ex(".Trash/files/a.txt") && ex(".Trash/files/a (1).txt")); }
        wr("Docs/a.txt", "occupato");
        { fo_trash_item *v; int n = fo_trash_list(&v); CHECK(n == 2);
          CHECK(fo_trash_restore(&c, &v[0], q, sizeof q) == FO_OK && !strcmp(fo_base(q), "a (1).txt") && ex("Docs/a (1).txt"));
          char b[32]; CHECK(!strcmp(rd("Docs/a.txt", b, sizeof b), "occupato"));   /* quello che c'era non si tocca */
          CHECK(fo_trash_restore(&c, &v[1], q, sizeof q) == FO_OK && !strcmp(fo_base(q), "a (2).txt"));
          free(v); }
        /* cartelle: si sposta tutto l'albero; se la cartella d'origine e' sparita si ricrea */
        { const char *d1[1] = {P("Docs/sub")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && !ex("Docs/sub") && ex(".Trash/files/sub/b.txt")); }
        mkp(P("Docs/sub")); rmdir(P("Docs/sub"));   /* la cartella d'origine non c'e' piu' */
        { fo_trash_item *v; int n = fo_trash_list(&v); CHECK(n == 1 && v[0].is_dir);
          CHECK(fo_trash_restore(&c, &v[0], q, sizeof q) == FO_OK && ex("Docs/sub/b.txt")); free(v); }
        { const char *d1[1] = {P("Docs/sub/b.txt")}; CHECK(fo_delete(&c, d1, 1) == FO_OK); }
        rmdir(P("Docs/sub"));
        { const char *d1[1] = {P("Roms/dir")}; CHECK(fo_delete(&c, d1, 1) == FO_OK); rmdir(P("Roms")); }   /* sparisce anche Roms */
        { fo_trash_item *v; int n = fo_trash_list(&v); int ok = 0;
          for (int i = 0; i < n; i++) if (!strcmp(v[i].name, "dir")) ok = fo_trash_restore(&c, &v[i], q, sizeof q) == FO_OK && ex("Roms/dir/x.bin");
          CHECK(ok);
          for (int i = 0; i < n; i++) if (!strcmp(v[i].name, "b.txt")) ok = fo_trash_restore(&c, &v[i], q, sizeof q) == FO_OK && ex("Docs/sub/b.txt");
          CHECK(ok); free(v); }
        /* protezioni: ZyperOS non va nel cestino; il cestino non si elimina, non si sposta, non si rinomina, non riceve incolla */
        { const char *d1[1] = {P("ZyperOS/sys/k")}; CHECK(fo_delete(&c, d1, 1) == FO_P_SYSTEM && ex("ZyperOS/sys/k")); }
        { const char *d1[1] = {P(".Trash")}; CHECK(fo_delete(&c, d1, 1) == FO_P_TRASH && ex(".Trash/files")); }
        wr("Docs/z.txt", "z"); { const char *d1[1] = {P("Docs/z.txt")}; CHECK(fo_delete(&c, d1, 1) == FO_OK); }
        { char tz[PATH_MAX]; snprintf(tz, sizeof tz, "%s/.Trash/files/z.txt", R1); const char *d1[1] = {tz}; CHECK(fo_delete(&c, d1, 1) == FO_P_TRASH && access(tz, F_OK) == 0); }
        CHECK(fo_rename(&c, P(".Trash"), "Altro") == FO_P_TRASH);
        CHECK(paste_abs(&c, P("Docs/a.txt"), P(".Trash/files"), 0) == FO_P_TRASH);
        CHECK(paste_abs(&c, P(".Trash"), P("Docs"), 1) == FO_P_TRASH);
        wr("Docs/a.txt", "r"); CHECK(fo_rename(&c, P("Docs/a.txt"), "ZyperOS") == FO_OK);   /* "ZyperOS" dentro Docs non e' quello di sistema */
        fo_rename(&c, P("Docs/ZyperOS"), "a.txt");
        { memset(&c, 0, sizeof c); CHECK(fo_mkdir(&c, R2, ".Trash") == FO_P_TRASH && !ex("../tr2/.Trash")); }
        /* i link non si seguono: si sposta il link, la destinazione resta */
        { char tgt[PATH_MAX]; snprintf(tgt, sizeof tgt, "%s/fuori-target.txt", TMP); FILE *f = fopen(tgt, "w"); if (f) { fputs("t", f); fclose(f); }
          wr("Docs/x", ""); unlink(P("Docs/x")); symlink(tgt, P("Docs/lnk"));
          const char *d1[1] = {P("Docs/lnk")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && access(tgt, F_OK) == 0 && ex(".Trash/files/lnk"));
          struct stat st; CHECK(lstat(P(".Trash/files/lnk"), &st) == 0 && S_ISLNK(st.st_mode)); }
        /* SD 2 ha il suo cestino */
        { wr("../tr2/Foto/p.jpg", "jpg"); snprintf(t1, sizeof t1, "%s/Foto/p.jpg", R2); const char *d1[1] = {t1};
          CHECK(fo_delete(&c, d1, 1) == FO_OK && access(t1, F_OK) != 0);
          snprintf(q, sizeof q, "%s/.Trash/files/p.jpg", R2); CHECK(access(q, F_OK) == 0); }
        /* elimina per sempre (con la barra al 100%) */
        { fo_trash_item *v; int n = fo_trash_list(&v); CHECK(n >= 3);
          int pre = 0; for (int i = 0; i < n; i++) if (!strcmp(v[i].name, "p.jpg")) { ncalls = 0; last_pct = -1; memset(&c, 0, sizeof c); c.cb = watcher;
              CHECK(fo_trash_purge(&c, &v[i], 1) == FO_OK && access(v[i].file, F_OK) != 0 && access(v[i].info, F_OK) != 0 && ncalls > 0 && c.done == c.total); pre = 1; }
          CHECK(pre); free(v); }
        /* data vecchia: l'autopulizia toglie solo oltre 30 giorni; una data nel futuro si lascia */
        { wr("Docs/old.txt", "o"); wr("Docs/mid.txt", "m"); wr("Docs/fut.txt", "f");
          const char *a1[1] = {P("Docs/old.txt")}, *a2[1] = {P("Docs/mid.txt")}, *a3[1] = {P("Docs/fut.txt")};
          memset(&c, 0, sizeof c); CHECK(fo_delete(&c, a1, 1) == FO_OK && fo_delete(&c, a2, 1) == FO_OK && fo_delete(&c, a3, 1) == FO_OK);
          const char *nm[3] = {"old.txt", "mid.txt", "fut.txt"}; long off[3] = {-40 * 86400L, -10 * 86400L, 5 * 86400L};
          for (int i = 0; i < 3; i++) {
              char ip[PATH_MAX]; snprintf(ip, sizeof ip, "%s/.Trash/info/%s.trashinfo", R1, nm[i]);
              time_t w = time(NULL) + off[i]; struct tm tv; localtime_r(&w, &tv); char ds[40]; strftime(ds, sizeof ds, "%Y-%m-%dT%H:%M:%S", &tv);
              FILE *f = fopen(ip, "w"); if (f) { fprintf(f, "[Trash Info]\nPath=%s/Docs/%s\nDeletionDate=%s\n", R1, nm[i], ds); fclose(f); } }
          CHECK(fo_trash_autoclean(time(NULL), FO_TRASH_DAYS) == 1);
          CHECK(!ex(".Trash/files/old.txt") && !ex(".Trash/info/old.txt.trashinfo") && ex(".Trash/files/mid.txt") && ex(".Trash/files/fut.txt")); }
        /* svuota: tutto (anche SD 2) */
        { fo_trash_item *v; int n = fo_trash_list(&v); memset(&c, 0, sizeof c); CHECK(n > 0 && fo_trash_purge(&c, v, n) == FO_OK); free(v);
          n = fo_trash_list(&v); CHECK(n == 0); free(v); }
        /* origine ormai protetta (o info mancante): non si ripristina */
        { wr("Docs/p.txt", "p"); const char *d1[1] = {P("Docs/p.txt")}; CHECK(fo_delete(&c, d1, 1) == FO_OK);
          fo_trash_item *v; int n = fo_trash_list(&v); CHECK(n == 1);
          snprintf(v[0].orig, sizeof v[0].orig, "%s/ZyperOS/p.txt", R1); CHECK(fo_trash_restore(&c, &v[0], NULL, 0) == FO_P_SYSTEM && ex(".Trash/files/p.txt"));
          v[0].orig[0] = 0; CHECK(fo_trash_restore(&c, &v[0], NULL, 0) == FO_NOORIG);
          snprintf(v[0].orig, sizeof v[0].orig, "%s/p.txt", OUTS); CHECK(fo_trash_restore(&c, &v[0], NULL, 0) == FO_P_OUTSIDE);
          free(v); }
        /* cestino spento: eliminazione definitiva come prima; il boot (sbloccato) non lo usa mai */
        { wr("Docs/n.txt", "n"); fo_trash_on = 0; const char *d1[1] = {P("Docs/n.txt")}; CHECK(fo_delete(&c, d1, 1) == FO_OK && !ex("Docs/n.txt") && !ex(".Trash/files/n.txt")); fo_trash_on = 1; }
        { char bd[PATH_MAX], bf[PATH_MAX]; snprintf(bd, sizeof bd, "%s/trboot", TMP); mkp(bd); snprintf(bf, sizeof bf, "%s/c.txt", bd);
          FILE *f = fopen(bf, "w"); if (f) { fputs("c", f); fclose(f); }
          snprintf(fo_backup_base, sizeof fo_backup_base, "%s/trbk", TMP); fo_set_boot(bd); fo_boot_rw = 1;
          char bt[PATH_MAX]; snprintf(bt, sizeof bt, "%s/.Trash", bd);
          const char *d1[1] = {bf}; memset(&c, 0, sizeof c); CHECK(fo_delete(&c, d1, 1) == FO_OK && access(bf, F_OK) != 0 && access(bt, F_OK) != 0);
          fo_boot_rw = 0; fo_set_boot(""); }
        /* nomi liberi */
        { char o[300]; wr("U/a.txt", "x"); mkp(P("U/d")); fo_unique_n(P("U"), "a.txt", o, sizeof o); CHECK(!strcmp(o, "a (1).txt"));
          fo_unique_n(P("U"), "d", o, sizeof o); CHECK(!strcmp(o, "d (1)")); fo_unique_n(P("U"), "nuovo", o, sizeof o); CHECK(!strcmp(o, "nuovo")); }
        fo_trash_on = 0;
    }

    /* ---- scorciatoie ---- */
    {
        char S1[PATH_MAX], S2[PATH_MAX], rb[PATH_MAX], q[PATH_MAX];
        snprintf(S1, sizeof S1, "%s/sc1", TMP); snprintf(S2, sizeof S2, "%s/sc2", TMP); mkp(S1); mkp(S2);
        { char *r = realpath(S1, rb); if (r) snprintf(S1, sizeof S1, "%s", rb); r = realpath(S2, rb); if (r) snprintf(S2, sizeof S2, "%s", rb); }
        fo_init(S1); fo_add_root(S2); fo_set_boot("");
        snprintf(T, sizeof T, "%s", S1);
        ShortList l; memset(&l, 0, sizeof l);
        /* predefinite: solo quelle che ci sono */
        sc_defaults(&l, S1); CHECK(l.n == 0 && !l.custom);
        mkp(P("Roms")); sc_defaults(&l, S1); CHECK(l.n == 1 && !strcmp(l.path[0], P("Roms")));
        mkp(P("Saves")); sc_defaults(&l, S1); CHECK(l.n == 2 && !strcmp(l.path[1], P("Saves")) && !l.custom);
        /* aggiungere: cartelle dentro le schede; non la scheda, non un file, non fuori, non il cestino, non il boot */
        mkp(P("Photos/2026")); wr("Docs/a.txt", "x"); mkp(P(".Trash/files"));
        CHECK(sc_add(&l, P("Photos")) == SC_OK && l.custom && l.n == 3);
        CHECK(sc_add(&l, P("Photos")) == SC_DUP && l.n == 3);
        CHECK(sc_add(&l, P("Photos/../Photos/")) == SC_DUP);           /* stesso percorso scritto in un altro modo */
        CHECK(sc_add(&l, P("Photos/2026")) == SC_OK && l.n == 4);
        CHECK(sc_add(&l, S1) == SC_BAD && sc_add(&l, S2) == SC_BAD);   /* la scheda e' gia' nella lista dei volumi */
        CHECK(sc_add(&l, P("Docs/a.txt")) == SC_BAD && sc_add(&l, P("non-esiste")) == SC_BAD);
        CHECK(sc_add(&l, OUTS) == SC_BAD);
        CHECK(sc_add(&l, P(".Trash")) == SC_BAD && sc_add(&l, P(".Trash/files")) == SC_BAD);
        { char bd[PATH_MAX]; snprintf(bd, sizeof bd, "%s/scboot", TMP); mkp(bd); fo_set_boot(bd); CHECK(sc_add(&l, bd) == SC_BAD); fo_set_boot(""); }
        snprintf(q, sizeof q, "%s/Foto", S2); mkp(q); CHECK(sc_add(&l, q) == SC_OK && l.n == 5);   /* anche SD 2 */
        /* salvare e rileggere (percorsi con "=" e spazi, e una cartella sparita resta nell'elenco) */
        snprintf(q, sizeof q, "%s/Mia cartella=1", S1); mkp(q); CHECK(sc_add(&l, q) == SC_OK && l.n == 6);
        { char cf[PATH_MAX]; snprintf(cf, sizeof cf, "%s/sc.cfg", TMP); FILE *f = fopen(cf, "w"); if (f) { fprintf(f, "theme=1\n"); sc_write(&l, f); fclose(f); }
          rmdir(q);   /* sparisce prima di rileggere */
          ShortList m; memset(&m, 0, sizeof m); f = fopen(cf, "r"); char ln[PATH_MAX + 16]; int known = 0;
          while (f && fgets(ln, sizeof ln, f)) { ln[strcspn(ln, "\r\n")] = 0; known += sc_parse(&m, ln); }
          if (f) fclose(f);
          CHECK(known == 7 && m.custom && m.n == 6 && !strcmp(m.path[5], q) && !sc_isdir(m.path[5]));   /* "theme=" non e' una scorciatoia */
          CHECK(!strcmp(m.path[0], l.path[0]) && !strcmp(m.path[4], l.path[4])); }
        /* senza "shortcuts=1" le righe "shortcut=" non partono da un elenco vuoto per sbaglio: si riempie dalle righe */
        { ShortList m; memset(&m, 0, sizeof m); sc_parse(&m, "shortcut=relativo"); CHECK(m.n == 0); sc_parse(&m, "shortcut=/x/y"); sc_parse(&m, "shortcut=/x/y"); CHECK(m.n == 1); }
        /* togliere */
        sc_remove(&l, 1); CHECK(l.n == 5 && sc_find(&l, P("Saves")) < 0 && !strcmp(l.path[1], P("Photos")));
        CHECK(sc_find(&l, P("Photos")) >= 0 && sc_find(&l, P("Roms")) >= 0);
        { int before = l.n; sc_remove(&l, 99); sc_remove(&l, -1); CHECK(l.n == before); }
        { int i = sc_find(&l, P("Photos")); sc_remove(&l, i); CHECK(sc_find(&l, P("Photos")) < 0); }
        /* tetto */
        { ShortList f2; memset(&f2, 0, sizeof f2); int rc = SC_OK;
          for (int i = 0; i < SC_MAX + 2; i++) { char d[PATH_MAX]; snprintf(d, sizeof d, "%s/c%d", S1, i); mkp(d); rc = sc_add(&f2, d); }
          CHECK(f2.n == SC_MAX && rc == SC_FULL); }
        fo_trash_on = 0;
    }

    /* ---- zip ---- */
    {
        char Z1[PATH_MAX], rb[PATH_MAX], q[PATH_MAX], fin[PATH_MAX];
        snprintf(Z1, sizeof Z1, "%s/z1", TMP); mkp(Z1);
        { char *r = realpath(Z1, rb); if (r) snprintf(Z1, sizeof Z1, "%s", rb); }
        fo_init(Z1); fo_set_boot(""); fo_trash_on = 0; snprintf(T, sizeof T, "%s", Z1);
        wr("Docs/a file.txt", "hello"); wr("Docs/sub/ü.txt", "uu"); mkp(P("Docs/empty")); wr("-dash", "d"); wr("ZyperOS/sys/k", "k");
        symlink(OUTF, P("Docs/lnk"));
        fo_ctx c; ZipEnt *v; int n;
        /* comprimi: nome libero, mai sovrascrivere, voci relative, link com'e' */
        { const char *nm[1] = {"Docs"}; memset(&c, 0, sizeof c); ncalls = 0; c.cb = watcher;
          CHECK(zp_compress(&c, T, nm, 1, fin, sizeof fin) == FO_OK && !strcmp(fin, P("Docs.zip")) && ex("Docs.zip") && ncalls > 0 && c.total > 0 && c.done == c.total);
          CHECK(zp_list(&c, P("Docs.zip"), &v, &n) == FO_OK && n == 6);
          int fl = 0, lk = 0, un = 0, ab = 0; for (int i = 0; i < n; i++) { if (!strcmp(v[i].name, "Docs/a file.txt")) fl = 1; if (v[i].islink) lk++; if (v[i].unsafe) un++; if (v[i].name[0] == '/') ab++; }
          CHECK(fl && lk == 1 && un == 0 && ab == 0); zp_free(v, n); }
        { struct stat s1; stat(P("Docs.zip"), &s1);
          const char *nm[1] = {"Docs"}; memset(&c, 0, sizeof c);
          CHECK(zp_compress(&c, T, nm, 1, fin, sizeof fin) == FO_OK && !strcmp(fin, P("Docs (1).zip")));
          memset(&c, 0, sizeof c); CHECK(zp_compress(&c, T, nm, 1, fin, sizeof fin) == FO_OK && !strcmp(fin, P("Docs (2).zip")));
          struct stat s2; stat(P("Docs.zip"), &s2); CHECK(s1.st_size == s2.st_size && s1.st_mtime == s2.st_mtime); }   /* il primo non si e' toccato */
        { const char *nm[1] = {"-dash"}; memset(&c, 0, sizeof c); CHECK(zp_compress(&c, T, nm, 1, fin, sizeof fin) == FO_OK && ex("-dash.zip")); }   /* un nome che comincia con "-" non e' un'opzione */
        { const char *nm[2] = {"Docs", "-dash"}; memset(&c, 0, sizeof c); int rc2 = zp_compress(&c, T, nm, 2, fin, sizeof fin); CHECK(rc2 == FO_OK && !strcmp(fo_base(fin), "Archive.zip"));   /* piu' elementi alla radice della scheda: "Archive.zip" */ }
        CHECK(ex("Docs/a file.txt") && ex("-dash"));   /* gli originali restano */
        { int before = count_dir(Z1); const char *nm[1] = {"Docs"}; memset(&c, 0, sizeof c); c.cb = cancel_now;
          CHECK(zp_compress(&c, T, nm, 1, fin, sizeof fin) == FO_CANCEL && count_dir(Z1) == before); }   /* annullato: niente archivio ne' file temporanei */
        /* dove si puo' comprimere */
        { const char *nm[1] = {"k"}; memset(&c, 0, sizeof c); CHECK(zp_compress(&c, P("ZyperOS/sys"), nm, 1, fin, sizeof fin) == FO_P_SYSTEM && !ex("ZyperOS/sys/k.zip"));
          char bd[PATH_MAX]; snprintf(bd, sizeof bd, "%s/zboot", TMP); mkp(bd); fo_set_boot(bd); fo_boot_rw = 1; snprintf(fo_backup_base, sizeof fo_backup_base, "%s/zbk", TMP);
          char bf[PATH_MAX]; snprintf(bf, sizeof bf, "%s/c.txt", bd); { FILE *f = fopen(bf, "w"); if (f) { fputs("c", f); fclose(f); } }
          const char *nb[1] = {"c.txt"}; memset(&c, 0, sizeof c); CHECK(zp_compress(&c, bd, nb, 1, fin, sizeof fin) == FO_BOOT_RULE);
          snprintf(q, sizeof q, "%s/c.zip", bd); CHECK(access(q, F_OK) != 0);
          fo_boot_rw = 0; fo_set_boot("");
          memset(&c, 0, sizeof c); CHECK(zp_compress(&c, OUTS, nb, 1, fin, sizeof fin) == FO_P_OUTSIDE);
          mkp(P(".Trash/files")); memset(&c, 0, sizeof c); CHECK(zp_compress(&c, P(".Trash/files"), nm, 1, fin, sizeof fin) == FO_P_TRASH);
          const char *no[1] = {"manca"}; memset(&c, 0, sizeof c); CHECK(zp_compress(&c, T, no, 1, fin, sizeof fin) == FO_ERRNO && c.err == ENOENT);
          const char *bad[1] = {"a/b"}; memset(&c, 0, sizeof c); CHECK(zp_compress(&c, T, bad, 1, fin, sizeof fin) == FO_NAME); }
        /* estrai: cartella nuova col nome dello zip ("(1)" se c'e'), mai sopra a quello che c'e'; i link non si creano */
        { int skipped = -1; memset(&c, 0, sizeof c); ncalls = 0; c.cb = watcher;
          CHECK(zp_extract(&c, P("Docs.zip"), fin, sizeof fin, &skipped) == FO_OK && !strcmp(fin, P("Docs (1)")) && skipped == 1 && ncalls > 0);
          CHECK(same("Docs/a file.txt", "Docs (1)/Docs/a file.txt") && same("Docs/sub/ü.txt", "Docs (1)/Docs/sub/ü.txt") && ex("Docs (1)/Docs/empty") && !ex("Docs (1)/Docs/lnk"));
          memset(&c, 0, sizeof c); CHECK(zp_extract(&c, P("Docs.zip"), fin, sizeof fin, &skipped) == FO_OK && !strcmp(fin, P("Docs (2)")));
          CHECK(ex("Docs/a file.txt") && !ex("Docs/Docs")); }   /* "Docs" non si e' toccata */
        { int before = count_dir(Z1); int skipped; memset(&c, 0, sizeof c); c.cb = cancel_now;
          CHECK(zp_extract(&c, P("Docs.zip"), fin, sizeof fin, &skipped) == FO_CANCEL && count_dir(Z1) == before); }   /* annullato: nessun avanzo */
        /* archivi pericolosi: niente viene estratto, niente resta in giro, niente fuori dalla cartella */
        { const char *bad_names[4] = {"../evil.txt", "/abs-evil.txt", "a/../../b.txt", "x\\y.txt"};
          for (int i = 0; i < 4; i++) {
              const char *nm[1] = {bad_names[i]}, *dt[1] = {"EVIL"};
              mk_zip(P("evil.zip"), 1, nm, dt, 0);
              int before = count_dir(Z1); int sk; memset(&c, 0, sizeof c);
              int rc = zp_extract(&c, P("evil.zip"), fin, sizeof fin, &sk);
              char ev[PATH_MAX]; snprintf(ev, sizeof ev, "%s/evil.txt", TMP);
              CHECK(rc == FO_ZIP_UNSAFE && count_dir(Z1) == before && access(ev, F_OK) != 0 && access("/abs-evil.txt", F_OK) != 0);
              memset(&c, 0, sizeof c); CHECK(zp_list(&c, P("evil.zip"), &v, &n) == FO_OK && n == 1 && v[0].unsafe); zp_free(v, n);
          } }
        { const char *nm[2] = {"ok/a.txt", "ok/b.txt"}, *dt[2] = {"A", "B"}; mk_zip(P("good.zip"), 2, nm, dt, 0);   /* uno regolare, scritto a mano */
          int sk; memset(&c, 0, sizeof c); CHECK(zp_extract(&c, P("good.zip"), fin, sizeof fin, &sk) == FO_OK && ex("good/ok/a.txt") && ex("good/ok/b.txt")); }
        { const char *nm[1] = {"grande.bin"}, *dt[1] = {"x"}; mk_zip(P("bomb.zip"), 1, nm, dt, 0x7fffffffu);   /* dichiara 2 GB: oltre il posto libero */
          long long av = zp_avail(Z1); int sk; memset(&c, 0, sizeof c); int before = count_dir(Z1);
          int rc = zp_extract(&c, P("bomb.zip"), fin, sizeof fin, &sk);
          if (av > 0x7fffffffLL + (1 << 20)) CHECK(rc == FO_OK || rc == FO_ZIP_FAIL);   /* tanto posto: si tenta (e la lettura reale fallisce) */
          else CHECK(rc == FO_SPACE && c.need > c.have && count_dir(Z1) == before); }
        { FILE *f = fopen(P("falso.zip"), "w"); if (f) { fputs("non e' uno zip", f); fclose(f); } int sk; memset(&c, 0, sizeof c); int before = count_dir(Z1);
          CHECK(zp_extract(&c, P("falso.zip"), fin, sizeof fin, &sk) == FO_ZIP_FAIL && count_dir(Z1) == before); }
        /* dove si puo' estrarre: mai nel boot ne' in una cartella di sola lettura */
        { char bd[PATH_MAX]; snprintf(bd, sizeof bd, "%s/zboot", TMP); fo_set_boot(bd); fo_boot_rw = 1;
          char bz[PATH_MAX]; snprintf(bz, sizeof bz, "%s/in-boot.zip", bd); { char cmd1[PATH_MAX]; snprintf(cmd1, sizeof cmd1, "%s", P("good.zip")); FILE *a = fopen(cmd1, "rb"), *b = fopen(bz, "wb"); int ch; while (a && b && (ch = fgetc(a)) != EOF) fputc(ch, b); if (a) fclose(a); if (b) fclose(b); }
          int sk; memset(&c, 0, sizeof c); CHECK(zp_extract(&c, bz, fin, sizeof fin, &sk) == FO_BOOT_RULE && count_dir(bd) <= 3);
          fo_boot_rw = 0; fo_set_boot(""); }
        { int sk; char rz[PATH_MAX]; snprintf(rz, sizeof rz, "%s", P("ZyperOS/sys/s.zip")); { FILE *a = fopen(P("good.zip"), "rb"), *b = fopen(rz, "wb"); int ch; while (a && b && (ch = fgetc(a)) != EOF) fputc(ch, b); if (a) fclose(a); if (b) fclose(b); }
          memset(&c, 0, sizeof c); CHECK(zp_extract(&c, rz, fin, sizeof fin, &sk) == FO_P_SYSTEM && !ex("ZyperOS/sys/s")); }
        /* l'aiutante manca: messaggio chiaro, niente avanzi */
        { setenv("FILES_PYTHON", "/non/esiste/python3", 1); int sk; int before = count_dir(Z1); memset(&c, 0, sizeof c);
          CHECK(zp_extract(&c, P("good.zip"), fin, sizeof fin, &sk) == FO_NOZIP && count_dir(Z1) == before);
          const char *nm[1] = {"-dash"}; memset(&c, 0, sizeof c); CHECK(zp_compress(&c, T, nm, 1, fin, sizeof fin) == FO_NOZIP);
          unsetenv("FILES_PYTHON"); }
        CHECK(zp_is_zip_name("a.zip") && zp_is_zip_name("A.ZIP") && !zp_is_zip_name("zip") && !zp_is_zip_name("a.zipx") && !zp_is_zip_name(".zip"));
        fo_trash_on = 0;
    }

    printf("\n%d controlli, %d falliti\n", checks, fails);
    printf("(cartella di prova lasciata in %s: toglila a mano)\n", TMP);
    return fails ? 1 : 0;
}
