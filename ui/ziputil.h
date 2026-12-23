/* Files: ZIP in entrambi i versi, tramite l'aiutante zip_helper.py (python3 + zipfile) lanciato SENZA shell, con gli argomenti uno per uno.
 * Qui: elenco del contenuto, comprimi ed estrai con avanzamento, scelta dei nomi liberi ("nome (1).zip") e controlli (zip slip, link,
 * troppe voci, posto). Solo dentro SD 1 / SD 2 scrivibili: il boot non e' mai una destinazione. */
#ifndef ZIPUTIL_H
#define ZIPUTIL_H
#include "fileops.h"
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>

#define ZP_MAX_ENTRIES 100000
static char zp_helper[PATH_MAX] = "";   /* percorso di zip_helper.py (lo mette chi chiama; oppure FILES_ZIPHELPER) */

typedef struct { char *name; long long size; time_t mtime; unsigned char isdir, islink, unsafe; } ZipEnt;
static void zp_free(ZipEnt *v, int n) { if (!v) return; for (int i = 0; i < n; i++) free(v[i].name); free(v); }

static int zp_is_zip_name(const char *n) { size_t l = strlen(n); return l > 4 && !strcasecmp(n + l - 4, ".zip"); }

/* lancia l'aiutante: stdout in una pipe (letta da chi chiama), stdin e stderr su /dev/null; senza shell */
static int zp_spawn(char *const extra[], int nextra, int *rfd, pid_t *pid) {
    const char *h = getenv("FILES_ZIPHELPER"); if (!h || !*h) h = zp_helper;
    const char *py = getenv("FILES_PYTHON"); if (!py || !*py) py = "python3";
    if (!h[0]) return -1;
    char **av = malloc((size_t)(nextra + 3) * sizeof *av);
    if (!av) return -1;
    av[0] = (char *)py; av[1] = (char *)h;
    for (int i = 0; i < nextra; i++) av[2 + i] = extra[i];
    av[2 + nextra] = NULL;
    int pf[2];
    if (pipe(pf) != 0) { free(av); return -1; }
    pid_t p = fork();
    if (p < 0) { close(pf[0]); close(pf[1]); free(av); return -1; }
    if (p == 0) {
        close(pf[0]);
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) { dup2(dn, 0); dup2(dn, 2); if (dn > 2) close(dn); }
        dup2(pf[1], 1); if (pf[1] > 2) close(pf[1]);
        execvp(av[0], av);
        _exit(127);
    }
    close(pf[1]); free(av);
    *rfd = pf[0]; *pid = p;
    return 0;
}
static int zp_reap(pid_t p, int kill_it) {   /* codice di uscita (-1 se non e' uscito bene) */
    if (kill_it) kill(p, SIGTERM);
    int st = 0;
    while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static int zp_code(const char *code) { return !strcmp(code, "unsafe") ? FO_ZIP_UNSAFE : !strcmp(code, "toomany") ? FO_ZIP_BIG : FO_ZIP_FAIL; }

/* il contenuto di un archivio; *out va liberato con zp_free. Torna FO_OK o l'errore (c->errpath = il perche') */
static int zp_list(fo_ctx *c, const char *zip, ZipEnt **out, int *n) {
    *out = NULL; *n = 0;
    int fd; pid_t pid;
    if (zp_spawn((char *[]){"list", (char *)zip}, 2, &fd, &pid) != 0) return fo_fail(c, FO_NOZIP, errno, zip);
    size_t cap = 1 << 16, len = 0;
    char *buf = malloc(cap);
    if (!buf) { close(fd); zp_reap(pid, 1); return fo_fail(c, FO_ERRNO, ENOMEM, zip); }
    for (;;) {
        if (len + 4096 > cap) { if (cap > (64u << 20)) break; cap *= 2; char *nb = realloc(buf, cap); if (!nb) break; buf = nb; }
        ssize_t r = read(fd, buf + len, cap - len);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        len += (size_t)r;
    }
    close(fd);
    int rc = zp_reap(pid, 0);
    if (rc == 127) { free(buf); return fo_fail(c, FO_NOZIP, 0, zip); }
    if (len >= 4 && !memcmp(buf, "ERR ", 4)) {
        char code[32] = "", text[300] = "";
        buf[len < cap ? len : cap - 1] = 0;
        sscanf(buf + 4, "%31s %299[^\n]", code, text);
        free(buf);
        fo_fail(c, zp_code(code), 0, zip);
        if (c->code == FO_ZIP_FAIL) snprintf(c->errpath, sizeof c->errpath, "%s", text);
        return c->code;
    }
    ZipEnt *v = malloc(sizeof *v * 64); int cp = 64, cnt = 0;
    size_t i = 0;
    while (v && i < len && buf[i] != '\n') {
        char *f[6]; int k = 0;
        while (k < 6 && i < len) { f[k++] = buf + i; while (i < len && buf[i]) i++; i++; }
        if (k < 6) break;
        if (cnt == cp) { cp *= 2; ZipEnt *nv = realloc(v, sizeof *v * (size_t)cp); if (!nv) break; v = nv; }
        ZipEnt *e = &v[cnt++];
        e->isdir = f[0][0] == '1'; e->islink = f[1][0] == '1'; e->unsafe = f[2][0] == '1';
        e->size = atoll(f[3]); e->mtime = (time_t)atoll(f[4]); e->name = strdup(f[5]);
    }
    free(buf);
    if (!v) return fo_fail(c, FO_ERRNO, ENOMEM, zip);
    *out = v; *n = cnt;
    return FO_OK;
}

/* corre l'aiutante di comprimi/estrai: legge T/P/OK/ERR, ridisegna (c->cb) e si ferma se chi chiama dice di annullare */
static int zp_run(fo_ctx *c, char *const extra[], int nextra, int *skipped) {
    int fd; pid_t pid;
    if (skipped) *skipped = 0;
    if (zp_spawn(extra, nextra, &fd, &pid) != 0) return fo_fail(c, FO_NOZIP, errno, "");
    char line[1200]; size_t ll = 0;
    int ok = 0, have_err = 0, use_bytes = 0;
    char ecode[32] = "", etext[300] = "";
    c->total = 0; c->done = 0; c->items_total = 1; c->items_done = 0;
    for (;;) {
        struct pollfd pf = {fd, POLLIN, 0};
        int pr = poll(&pf, 1, 100);
        if (fo_tick(c)) { close(fd); zp_reap(pid, 1); return FO_CANCEL; }
        if (pr < 0 && errno != EINTR) break;
        if (pr <= 0) continue;
        char b[512];
        ssize_t r = read(fd, b, sizeof b);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        for (ssize_t i = 0; i < r; i++) {
            if (b[i] != '\n') { if (ll < sizeof line - 1) line[ll++] = b[i]; continue; }
            line[ll] = 0; ll = 0;
            if (!strncmp(line, "T ", 2)) { long long e = 0, by = 0; if (sscanf(line + 2, "%lld %lld", &e, &by) >= 1) { c->items_total = e > 0 ? e : 1; c->total = by > 0 ? by : e; use_bytes = by > 0; } }
            else if (!strncmp(line, "P ", 2)) {
                long long n = 0, fsz = 0; sscanf(line + 2, "%lld %lld", &n, &fsz); c->items_done = n > 0 ? n - 1 : 0; if (!use_bytes) c->done = n;
                c->fstart = c->done; c->ftotal = fsz; c->fdone = 0;
                const char *t = strchr(line, '\t'); if (t) snprintf(c->cur, sizeof c->cur, "%s", t + 1);
                if (fo_tick(c)) { close(fd); zp_reap(pid, 1); return FO_CANCEL; }
            }
            else if (!strncmp(line, "B ", 2)) { if (use_bytes) c->done = atoll(line + 2); c->fdone = c->done - c->fstart; if (fo_tick(c)) { close(fd); zp_reap(pid, 1); return FO_CANCEL; } }
            else if (!strncmp(line, "OK", 2)) { ok = 1; if (skipped) *skipped = atoi(line + 2); }
            else if (!strncmp(line, "ERR ", 4)) { have_err = 1; sscanf(line + 4, "%31s %299[^\n]", ecode, etext); }
        }
    }
    close(fd);
    int rc = zp_reap(pid, 0);
    if (rc == 127) return fo_fail(c, FO_NOZIP, 0, "");
    if (have_err) { fo_fail(c, zp_code(ecode), 0, etext); if (c->code == FO_ZIP_FAIL) snprintf(c->errpath, sizeof c->errpath, "%s", etext); return c->code; }
    if (!ok || rc != 0) return fo_fail(c, FO_ZIP_FAIL, 0, "");
    c->done = c->total; c->items_done = c->items_total;
    return FO_OK;
}

static long long zp_avail(const char *dir) { struct statvfs sv; return statvfs(dir, &sv) == 0 ? (long long)sv.f_bavail * (long long)sv.f_frsize : -1; }
/* dove si puo' scrivere un archivio o una cartella estratta: dentro SD 1/SD 2, mai nel boot, mai nel cestino */
static int zp_dest_ok(fo_ctx *c, const char *dir, char *canon) {
    if (fo_canon(dir, canon) != 0) return fo_fail(c, FO_ERRNO, errno, dir);
    if (fo_in_boot(canon)) return fo_fail(c, FO_BOOT_RULE, 0, dir);
    int w = fo_is_root(canon) ? FO_OK : fo_protect(canon);
    if (w) return fo_fail(c, w, 0, dir);
    if (fo_root_of(canon) < 0) return fo_fail(c, FO_P_OUTSIDE, 0, dir);
    return FO_OK;
}
static void zp_stem(const char *name, char *out, size_t n, int any_ext) {   /* "a.zip" -> "a"; con any_ext toglie l'ultima estensione qualunque */
    snprintf(out, n, "%s", name);
    char *dot = strrchr(out, '.');
    if (dot && dot != out && (any_ext || !strcasecmp(dot, ".zip"))) *dot = 0;
}

/* comprime i nomi (elementi di dir) in "<nome>.zip" dentro dir; final = il percorso creato. dir deve essere scrivibile */
static int zp_compress(fo_ctx *c, const char *dir, const char *const *names, int n, char *final, size_t fn) {
    c->code = 0; c->err = 0; c->errpath[0] = 0; c->skipped = 0;
    char d[PATH_MAX];
    if (zp_dest_ok(c, dir, d)) return c->code;
    if (n < 1) return fo_fail(c, FO_NOTHING, 0, dir);
    long long bytes = 0, cnt = 0;
    for (int i = 0; i < n; i++) {
        char p[PATH_MAX]; struct stat st;
        if (!fo_valid_name(names[i])) return fo_fail(c, FO_NAME, 0, names[i]);
        snprintf(p, sizeof p, "%s/%s", d, names[i]);
        if (lstat(p, &st) != 0) return fo_fail(c, FO_ERRNO, errno, p);
        if (fo_measure(p, &bytes, &cnt, 0) != 0) return fo_fail(c, FO_ERRNO, errno, p);
    }
    long long av = zp_avail(d);
    if (av >= 0 && bytes + (1 << 20) > av) { c->need = bytes; c->have = av; return fo_fail(c, FO_SPACE, 0, d); }   /* conservativo: nel peggiore dei casi non si comprime */
    char base[300];
    if (n == 1) { struct stat st; char p[PATH_MAX]; snprintf(p, sizeof p, "%s/%s", d, names[0]); lstat(p, &st); zp_stem(names[0], base, sizeof base, S_ISREG(st.st_mode)); }
    else { const char *b = fo_base(d); snprintf(base, sizeof base, "%s", fo_is_root(d) || !*b ? "Archive" : b); }
    char want[320], uniq[330];
    snprintf(want, sizeof want, "%.250s.zip", base);
    fo_unique_n(d, want, uniq, sizeof uniq);
    char tmp[PATH_MAX], fin[PATH_MAX];
    snprintf(tmp, sizeof tmp, "%s/.files-%d-%s.tmp", d, (int)getpid(), uniq);
    snprintf(fin, sizeof fin, "%s/%s", d, uniq);
    char **args = malloc((size_t)(n + 3) * sizeof *args);
    if (!args) return fo_fail(c, FO_ERRNO, ENOMEM, d);
    args[0] = "compress"; args[1] = tmp; args[2] = d;
    for (int i = 0; i < n; i++) args[3 + i] = (char *)names[i];
    unlink(tmp);
    int rc = zp_run(c, args, n + 3, NULL);
    free(args);
    if (rc) { unlink(tmp); return rc; }
    char again[330];
    fo_unique_n(d, uniq, again, sizeof again);   /* se nel frattempo e' comparso lo stesso nome: mai sovrascrivere */
    if (strcmp(again, uniq)) snprintf(fin, sizeof fin, "%s/%s", d, again);
    if (rename(tmp, fin) != 0) { int e = errno; unlink(tmp); return fo_fail(c, FO_ERRNO, e, fin); }
    if (c->do_sync) sync();
    if (final) snprintf(final, fn, "%s", fin);
    return FO_OK;
}

/* estrae l'archivio in una cartella nuova "<nome zip>" (o "(1)") accanto a lui; skipped = voci di tipo link che non si creano */
static int zp_extract(fo_ctx *c, const char *zip, char *final, size_t fn, int *skipped) {
    c->code = 0; c->err = 0; c->errpath[0] = 0; c->skipped = 0;
    if (skipped) *skipped = 0;
    char z[PATH_MAX], d[PATH_MAX];
    if (fo_canon(zip, z) != 0) return fo_fail(c, FO_ERRNO, errno, zip);
    snprintf(d, sizeof d, "%s", z);
    char *sl = strrchr(d, '/'); if (sl && sl != d) *sl = 0; else if (sl) sl[1] = 0;
    char dc[PATH_MAX];
    if (zp_dest_ok(c, d, dc)) return c->code;
    struct stat st;
    if (lstat(z, &st) != 0) return fo_fail(c, FO_ERRNO, errno, z);
    if (!S_ISREG(st.st_mode)) return fo_fail(c, FO_TYPE, 0, z);
    ZipEnt *v; int n;
    if (zp_list(c, z, &v, &n)) return c->code;
    long long bytes = 0; int links = 0;
    for (int i = 0; i < n; i++) { if (v[i].unsafe) { fo_fail(c, FO_ZIP_UNSAFE, 0, v[i].name); zp_free(v, n); return FO_ZIP_UNSAFE; } if (v[i].islink) links++; else bytes += v[i].size; }
    zp_free(v, n);
    if (n > ZP_MAX_ENTRIES) return fo_fail(c, FO_ZIP_BIG, 0, z);
    long long av = zp_avail(dc);
    if (av >= 0 && bytes + (1 << 20) > av) { c->need = bytes; c->have = av; return fo_fail(c, FO_SPACE, 0, dc); }   /* avviso: non c'e' posto per tutto */
    char base[300], uniq[330];
    zp_stem(fo_base(z), base, sizeof base, 0);
    if (!base[0] || !fo_valid_name(base)) snprintf(base, sizeof base, "Extracted");
    fo_unique_n(dc, base, uniq, sizeof uniq);
    char tmp[PATH_MAX], fin[PATH_MAX];
    snprintf(tmp, sizeof tmp, "%s/.files-%d-%s.tmp", dc, (int)getpid(), uniq);
    snprintf(fin, sizeof fin, "%s/%s", dc, uniq);
    if (mkdir(tmp, 0755) != 0) return fo_fail(c, FO_ERRNO, errno, tmp);
    int sk = 0;
    int rc = zp_run(c, (char *[]){"extract", z, tmp}, 3, &sk);
    if (rc) { fo_ctx q; memset(&q, 0, sizeof q); fo_remove_tree(&q, tmp, 0); return rc; }   /* niente avanzi */
    char again[330];
    fo_unique_n(dc, uniq, again, sizeof again);
    if (strcmp(again, uniq)) snprintf(fin, sizeof fin, "%s/%s", dc, again);
    if (rename(tmp, fin) != 0) { int e = errno; fo_ctx q; memset(&q, 0, sizeof q); fo_remove_tree(&q, tmp, 0); return fo_fail(c, FO_ERRNO, e, fin); }
    if (c->do_sync) sync();
    if (final) snprintf(final, fn, "%s", fin);
    if (skipped) *skipped = sk;
    (void)links;
    return FO_OK;
}
#endif
