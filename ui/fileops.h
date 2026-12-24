/* Files: operazioni sui file (copia, sposta, elimina, nuova cartella, rinomina) con le protezioni.
 * Nessuna SDL qui dentro: lo usano sia l'interfaccia (files_ui.c) sia i test (tests/test_fileops.c).
 *
 * Regole fisse:
 *  - si scrive solo dentro la scheda (SD 1 e SD 2, di solito /mnt/SDCARD e /mnt/SDCARD2); "/" e tutto il resto del sistema sono solo lettura;
 *  - la scheda stessa, ZyperOS/ e .userdata/ (con tutto quello che hanno dentro) non si toccano: ne' tagliare, ne' eliminare,
 *    ne' rinominare, ne' incollarci dentro. Il confronto ignora le maiuscole perche' la scheda e' FAT;
 *  - i link simbolici non si seguono mai: si copiano o si tolgono come link;
 *  - una cartella non si incolla dentro se stessa;
 *  - la copia passa da un file temporaneo e lo rinomina alla fine: un errore non rovina mai l'originale ne' il file che c'era. */
#ifndef FILEOPS_H
#define FILEOPS_H
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

enum {
    FO_OK = 0, FO_P_ROOT, FO_P_OUTSIDE, FO_P_CARD, FO_P_SYSTEM, FO_P_USER,   /* protezioni */
    FO_INSIDE, FO_TYPE, FO_SPACE, FO_NAME, FO_EXISTS, FO_CANCEL, FO_ERRNO, FO_SAME, FO_SPECIAL, FO_TOODEEP, FO_NOTHING, FO_BOOT_RULE, FO_BACKUP,
    FO_P_TRASH, FO_TRASHFAIL, FO_NOORIG,   /* il cestino (.Trash) non si tocca da fuori; non si e' potuto spostare nel cestino; origine sconosciuta */
    FO_ZIP_FAIL, FO_ZIP_UNSAFE, FO_ZIP_BIG, FO_NOZIP   /* zip: non riuscito (errpath = il perche'); archivio pericoloso; troppe voci; aiutante assente */
};

typedef struct fo_ctx fo_ctx;
typedef int (*fo_cb)(fo_ctx *c);   /* chiamata dopo ogni pezzo di lavoro; torna 1 per annullare */
struct fo_ctx {
    long long fdone, ftotal, fstart;        /* il file in corso (solo zip): byte fatti / totali, per la seconda barra */
    long long total, done;          /* byte da copiare / copiati */
    int items_total, items_done;    /* elementi scelti dall'utente */
    int overwrite;                  /* 1: i file che ci sono gia' si sostituiscono (e le cartelle si fondono) */
    int do_sync;                    /* 1: sync() alla fine (sulla scheda) */
    fo_cb cb; void *ud;
    char cur[PATH_MAX];             /* elemento in corso */
    int code, err;                  /* esito: FO_*, errno */
    char errpath[PATH_MAX];         /* elemento che ha dato l'errore */
    long long need, have;           /* per FO_SPACE */
    int skipped;                    /* elementi uguali alla destinazione, lasciati dove sono */
    char stamp[24];                 /* data-ora della copia di sicurezza di questa operazione (partizione di boot) */
};

#define FO_MAXROOTS 4
static char fo_roots[FO_MAXROOTS][PATH_MAX];   /* le aree scrivibili: SD 1, SD 2 */
static int fo_nroots = 0;
static char fo_root[PATH_MAX] = "/mnt/SDCARD";   /* la prima (SD 1) */

static void fo_add_root(const char *root) {
    if (fo_nroots >= FO_MAXROOTS) return;
    char r[PATH_MAX];
    if (realpath(root, r)) snprintf(fo_roots[fo_nroots], PATH_MAX, "%s", r);
    else snprintf(fo_roots[fo_nroots], PATH_MAX, "%s", root);
    size_t n = strlen(fo_roots[fo_nroots]);
    while (n > 1 && fo_roots[fo_nroots][n - 1] == '/') fo_roots[fo_nroots][--n] = 0;
    if (!fo_nroots) snprintf(fo_root, sizeof fo_root, "%s", fo_roots[0]);
    fo_nroots++;
}
static void fo_init(const char *root) { fo_nroots = 0; fo_add_root(root); }

static int fo_under(const char *p, const char *dir) {   /* p e' dir o sta dentro dir */
    size_t n = strlen(dir);
    if (!strcmp(dir, "/")) return 1;
    return !strncmp(p, dir, n) && (p[n] == 0 || p[n] == '/');
}

/* percorso "canonico": la cartella che lo contiene risolta davvero (i link nel percorso non ingannano le protezioni),
 * l'ultimo nome no (un link si cancella come link). 0 = ok, altrimenti -1 con errno */
static int fo_canon(const char *path, char *out) {
    char tmp[PATH_MAX];
    if (!path || !*path) { errno = ENOENT; return -1; }
    snprintf(tmp, sizeof tmp, "%s", path);
    size_t n = strlen(tmp);
    while (n > 1 && tmp[n - 1] == '/') tmp[--n] = 0;
    if (!strcmp(tmp, "/")) { strcpy(out, "/"); return 0; }
    char *sl = strrchr(tmp, '/');
    const char *base = sl ? sl + 1 : tmp;
    if (!strcmp(base, ".") || !strcmp(base, "..")) return realpath(tmp, out) ? 0 : -1;
    char dir[PATH_MAX], rd[PATH_MAX];
    if (!sl) snprintf(dir, sizeof dir, ".");
    else if (sl == tmp) snprintf(dir, sizeof dir, "/");
    else { *sl = 0; snprintf(dir, sizeof dir, "%s", tmp); }
    if (!realpath(dir, rd)) return -1;
    if (strlen(rd) + strlen(base) + 2 > PATH_MAX) { errno = ENAMETOOLONG; return -1; }
    snprintf(out, PATH_MAX, "%s%s%s", rd, !strcmp(rd, "/") ? "" : "/", base);
    return 0;
}

static int fo_root_of(const char *c) {   /* indice dell'area scrivibile che contiene c, o -1 */
    for (int i = 0; i < fo_nroots; i++) if (fo_under(c, fo_roots[i])) return i;
    return -1;
}
/* Partizione di boot: sempre in sola lettura, a meno che fo_boot_rw sia 1 (lo mette bootlock.h dopo lo sblocco).
 * Scrivibile: solo copiare, incollare/sostituire, rinominare, eliminare UN elemento; prima di sovrascrivere o eliminare l'originale
 * si copia in fo_backup_base/<data-ora>/ (se non c'e' posto o non riesce, non si scrive niente). */
static char fo_boot_root[PATH_MAX] = "";
static int fo_boot_rw = 0;
static char fo_backup_base[PATH_MAX] = "";   /* lo da files_ui.c: FILES_BACKUP, o USERDATA_PATH/files-boot-backup (la cartella dati della console, la da' ZyperOS); vuoto = niente copia = non si scrive */
static void fo_set_boot(const char *path) {
    char r[PATH_MAX];
    if (!path || !*path) { fo_boot_root[0] = 0; return; }
    snprintf(fo_boot_root, sizeof fo_boot_root, "%s", realpath(path, r) ? r : path);
}
static int fo_in_boot(const char *c) { return fo_boot_root[0] && fo_under(c, fo_boot_root); }
static int fo_is_root(const char *c) {
    for (int i = 0; i < fo_nroots; i++) if (!strcmp(c, fo_roots[i])) return 1;
    return fo_boot_rw && fo_boot_root[0] && !strcmp(c, fo_boot_root);
}

/* 0 se su questo percorso (gia' canonico) si puo' scrivere, altrimenti il perche'.
 * Scrivibile: solo dentro SD 1 e SD 2; tutto il resto (/, la partizione di boot, il sistema) e' sola lettura. */
static int fo_protect(const char *c) {
    if (!strcmp(c, "/")) return FO_P_ROOT;
    if (fo_in_boot(c)) return !fo_boot_rw ? FO_P_OUTSIDE : !strcmp(c, fo_boot_root) ? FO_P_CARD : FO_OK;
    int i = fo_root_of(c);
    if (i < 0) return FO_P_OUTSIDE;
    if (!strcmp(c, fo_roots[i])) return FO_P_CARD;
    const char *rel = c + strlen(fo_roots[i]) + 1;
    size_t n = strcspn(rel, "/");
    if (n == 7 && !strncasecmp(rel, "ZyperOS", 7)) return FO_P_SYSTEM;
    if (n == 9 && !strncasecmp(rel, ".userdata", 9)) return FO_P_USER;
    if (n == 6 && !strncasecmp(rel, ".Trash", 6)) return FO_P_TRASH;
    return FO_OK;
}

/* si puo' creare qualcosa dentro la cartella dir? (la radice della scheda si': e' il suo contenuto che e' libero) */
static int fo_dir_writable(const char *dir) {
    char c[PATH_MAX];
    if (fo_canon(dir, c) != 0) return FO_ERRNO;
    if (fo_is_root(c)) return FO_OK;
    return fo_protect(c);
}

/* 1 se il percorso e' di sola lettura (per l'interfaccia: lucchetto, voci spente) */
static int fo_readonly_dir(const char *dir) { return fo_dir_writable(dir) != FO_OK; }

static int fo_valid_name(const char *n) {
    size_t len = strlen(n);
    if (!len || len > 255) return 0;
    if (!strcmp(n, ".") || !strcmp(n, "..")) return 0;
    for (const unsigned char *p = (const unsigned char *)n; *p; p++)
        if (*p < 0x20 || *p == 0x7f || strchr("/\\:*?\"<>|", *p)) return 0;
    if (n[len - 1] == '.' || n[len - 1] == ' ' || n[0] == ' ') return 0;   /* la FAT non li tiene */
    return 1;
}

static int fo_fail(fo_ctx *c, int code, int err, const char *path) {
    c->code = code; c->err = err;
    snprintf(c->errpath, sizeof c->errpath, "%s", path ? path : "");
    return code;
}
static int fo_tick(fo_ctx *c) {
    if (c->cb && c->cb(c)) { c->code = FO_CANCEL; return 1; }
    return 0;
}

/* ---------- elenchi ---------- */

static const char *fo_base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

/* byte e numero di voci sotto path (senza seguire i link) */
static int fo_measure(const char *path, long long *bytes, long long *count, int depth) {
    struct stat st;
    if (lstat(path, &st) != 0) return -1;
    (*count)++;
    if (S_ISREG(st.st_mode)) { *bytes += st.st_size; return 0; }
    if (!S_ISDIR(st.st_mode)) return 0;
    if (depth > 200) { errno = ELOOP; return -1; }
    DIR *d = opendir(path);
    if (!d) return -1;
    struct dirent *e;
    int rc = 0;
    while (rc == 0 && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[PATH_MAX];
        if (snprintf(sub, sizeof sub, "%s/%s", path, e->d_name) >= (int)sizeof sub) { errno = ENAMETOOLONG; rc = -1; break; }
        rc = fo_measure(sub, bytes, count, depth + 1);
    }
    closedir(d);
    return rc;
}


/* copia di sicurezza di un elemento della partizione di boot (prima di sovrascriverlo o eliminarlo) */
static int fo_copy_tree(fo_ctx *c, const char *src, const char *dst, int depth);
static void fo_mkpath(const char *abs) {
    char p[PATH_MAX];
    snprintf(p, sizeof p, "%s", abs);
    for (char *q = p + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(p, 0755); *q = '/'; }
    mkdir(p, 0755);
}
static int fo_boot_backup(fo_ctx *c, const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return 0;   /* non c'e' niente da salvare */
    if (!c->stamp[0]) { time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm); strftime(c->stamp, sizeof c->stamp, "%Y%m%d-%H%M%S", &tm); }
    long long bytes = 0, cnt = 0;
    if (fo_measure(path, &bytes, &cnt, 0) != 0) return fo_fail(c, FO_BACKUP, errno, path);
    if (!fo_backup_base[0]) return fo_fail(c, FO_BACKUP, ENOENT, path);   /* nessuna cartella per la copia: non si scrive niente */
    char dir[PATH_MAX], dst[PATH_MAX];
    if (snprintf(dir, sizeof dir, "%s/%s", fo_backup_base, c->stamp) >= (int)sizeof dir) return fo_fail(c, FO_BACKUP, ENAMETOOLONG, path);
    fo_mkpath(dir);
    struct statvfs sv;
    if (statvfs(dir, &sv) != 0) return fo_fail(c, FO_BACKUP, errno, path);
    long long have = (long long)sv.f_bavail * (long long)sv.f_frsize;
    if (have < bytes + 1048576) { c->need = bytes; c->have = have; return fo_fail(c, FO_BACKUP, ENOSPC, path); }
    const char *rel = path + strlen(fo_boot_root);
    if (snprintf(dst, sizeof dst, "%s%s", dir, rel) >= (int)sizeof dst) return fo_fail(c, FO_BACKUP, ENAMETOOLONG, path);
    char par[PATH_MAX]; snprintf(par, sizeof par, "%s", dst);
    char *sl = strrchr(par, '/'); if (sl) { *sl = 0; fo_mkpath(par); }
    fo_ctx b; memset(&b, 0, sizeof b); b.overwrite = 1;
    if (fo_copy_tree(&b, path, dst, 0) != 0) return fo_fail(c, FO_BACKUP, b.err ? b.err : EIO, path);
    return 0;
}

/* ---------- copia ---------- */

#ifdef __APPLE__
#define st_atim_compat st_atimespec
#define st_mtim_compat st_mtimespec
#else
#define st_atim_compat st_atim
#define st_mtim_compat st_mtim
#endif


static int fo_copy_file(fo_ctx *c, const char *src, const char *dst, const struct stat *sst) {
    int in = open(src, O_RDONLY | O_NOFOLLOW);
    if (in < 0) return fo_fail(c, FO_ERRNO, errno, src);
    char tmp[PATH_MAX], dir[PATH_MAX];
    snprintf(dir, sizeof dir, "%s", dst);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = 0;
    snprintf(tmp, sizeof tmp, "%s/.files-%d-%.100s.tmp", sl ? dir : ".", (int)getpid(), fo_base(dst));
    int out = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (out < 0) { int e = errno; close(in); return fo_fail(c, FO_ERRNO, e, dst); }
    static char buf[128 * 1024];
    int rc = 0;
    for (;;) {
        ssize_t r = read(in, buf, sizeof buf);
        if (r < 0) { if (errno == EINTR) continue; rc = fo_fail(c, FO_ERRNO, errno, src); break; }
        if (r == 0) break;
        for (ssize_t off = 0; off < r;) {
            ssize_t w = write(out, buf + off, (size_t)(r - off));
            if (w < 0) { if (errno == EINTR) continue; rc = fo_fail(c, errno == ENOSPC ? FO_SPACE : FO_ERRNO, errno, dst); break; }
            off += w;
        }
        if (rc) break;
        c->done += r;
        if (fo_tick(c)) { rc = FO_CANCEL; break; }
    }
    if (!rc) {
        struct timespec ts[2] = {sst->st_atim_compat, sst->st_mtim_compat};
        fchmod(out, sst->st_mode & 0777);
        futimens(out, ts);
        if (close(out) != 0) { rc = fo_fail(c, FO_ERRNO, errno, dst); out = -1; }
        else out = -1;
        if (!rc && rename(tmp, dst) != 0) rc = fo_fail(c, FO_ERRNO, errno, dst);
    }
    if (out >= 0) close(out);
    close(in);
    if (rc) unlink(tmp);
    return rc;
}

static int fo_remove_tree(fo_ctx *c, const char *path, int depth);

static int fo_copy_tree(fo_ctx *c, const char *src, const char *dst, int depth) {
    struct stat st, dt;
    if (lstat(src, &st) != 0) return fo_fail(c, FO_ERRNO, errno, src);
    snprintf(c->cur, sizeof c->cur, "%s", fo_base(src));
    if (fo_tick(c)) return FO_CANCEL;
    int have = lstat(dst, &dt) == 0;
    if (S_ISDIR(st.st_mode)) {
        if (depth > 200) return fo_fail(c, FO_TOODEEP, 0, src);
        if (have && !S_ISDIR(dt.st_mode)) return fo_fail(c, FO_TYPE, 0, dst);
        if (!have && mkdir(dst, (st.st_mode & 0777) | 0700) != 0) return fo_fail(c, FO_ERRNO, errno, dst);
        DIR *d = opendir(src);
        if (!d) return fo_fail(c, FO_ERRNO, errno, src);
        struct dirent *e;
        int rc = 0;
        while (!rc && (e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char s2[PATH_MAX], d2[PATH_MAX];
            if (snprintf(s2, sizeof s2, "%s/%s", src, e->d_name) >= (int)sizeof s2 || snprintf(d2, sizeof d2, "%s/%s", dst, e->d_name) >= (int)sizeof d2)
                rc = fo_fail(c, FO_ERRNO, ENAMETOOLONG, src);
            else rc = fo_copy_tree(c, s2, d2, depth + 1);
        }
        closedir(d);
        return rc;
    }
    if (have) {
        if (!c->overwrite) return fo_fail(c, FO_EXISTS, 0, dst);
        if (S_ISDIR(dt.st_mode)) return fo_fail(c, FO_TYPE, 0, dst);
        if (fo_boot_rw && fo_in_boot(dst) && fo_boot_backup(c, dst)) return c->code;   /* l'originale si salva prima */
    }
    if (S_ISLNK(st.st_mode)) {
        char tgt[PATH_MAX];
        ssize_t n = readlink(src, tgt, sizeof tgt - 1);
        if (n < 0) return fo_fail(c, FO_ERRNO, errno, src);
        tgt[n] = 0;
        if (have && unlink(dst) != 0) return fo_fail(c, FO_ERRNO, errno, dst);
        if (symlink(tgt, dst) != 0) return fo_fail(c, FO_ERRNO, errno, dst);
        return 0;
    }
    if (!S_ISREG(st.st_mode)) return fo_fail(c, FO_SPECIAL, 0, src);   /* pipe, socket, dispositivi: mai */
    return fo_copy_file(c, src, dst, &st);
}

static int fo_remove_tree(fo_ctx *c, const char *path, int depth) {
    struct stat st;
    if (lstat(path, &st) != 0) return fo_fail(c, FO_ERRNO, errno, path);
    snprintf(c->cur, sizeof c->cur, "%s", fo_base(path));
    if (S_ISDIR(st.st_mode)) {
        if (depth > 200) return fo_fail(c, FO_TOODEEP, 0, path);
        DIR *d = opendir(path);
        if (!d) return fo_fail(c, FO_ERRNO, errno, path);
        struct dirent *e;
        int rc = 0;
        while (!rc && (e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char sub[PATH_MAX];
            if (snprintf(sub, sizeof sub, "%s/%s", path, e->d_name) >= (int)sizeof sub) rc = fo_fail(c, FO_ERRNO, ENAMETOOLONG, path);
            else rc = fo_remove_tree(c, sub, depth + 1);
        }
        closedir(d);
        if (rc) return rc;
        if (rmdir(path) != 0) return fo_fail(c, FO_ERRNO, errno, path);
    } else if (unlink(path) != 0) return fo_fail(c, FO_ERRNO, errno, path);
    c->done++;
    if (fo_tick(c)) return FO_CANCEL;
    return 0;
}

/* ---------- operazioni di alto livello ---------- */

/* nome libero in dir: "nome copia.ext", "nome copia 2.ext", ... */
static void fo_unique(const char *dir, const char *name, char *out, size_t n) {
    char stem[300], ext[300] = "", p[PATH_MAX];
    snprintf(stem, sizeof stem, "%s", name);
    char *dot = strrchr(stem, '.');
    if (dot && dot != stem) { snprintf(ext, sizeof ext, "%s", dot); *dot = 0; }
    struct stat st;
    for (int i = 1; i < 1000; i++) {
        if (i == 1) snprintf(out, n, "%.200s copy%.40s", stem, ext);
        else snprintf(out, n, "%.200s copy %d%.40s", stem, i, ext);
        snprintf(p, sizeof p, "%s/%s", dir, out);
        if (lstat(p, &st) != 0) return;
    }
}

typedef struct { char src[PATH_MAX], dst[PATH_MAX]; int exists; } fo_item;

/* prepara incolla: controlla tutto e riempie dst. cut = 1 sposta. Torna FO_OK o l'errore (c->code). conflicts = quanti ci sono gia'. */
static int fo_prepare(fo_ctx *c, const char *const *srcs, int n, const char *destdir, int cut, fo_item *items, int *conflicts) {
    char dd[PATH_MAX];
    *conflicts = 0;
    c->code = 0; c->err = 0; c->errpath[0] = 0; c->skipped = 0;
    if (fo_canon(destdir, dd) != 0) return fo_fail(c, FO_ERRNO, errno, destdir);
    int w = fo_is_root(dd) ? FO_OK : fo_protect(dd);
    if (w) return fo_fail(c, w, 0, destdir);
    for (int i = 0; i < n; i++) {
        char sc[PATH_MAX];
        if (fo_canon(srcs[i], sc) != 0) return fo_fail(c, FO_ERRNO, errno, srcs[i]);
        struct stat st, dt;
        if (lstat(sc, &st) != 0) return fo_fail(c, FO_ERRNO, errno, sc);
        if (cut && (w = fo_protect(sc))) return fo_fail(c, w, 0, sc);
        if (cut && fo_in_boot(sc)) return fo_fail(c, FO_BOOT_RULE, 0, sc);   /* nel boot non si taglia */
        if (S_ISDIR(st.st_mode) && fo_under(dd, sc)) return fo_fail(c, FO_INSIDE, 0, sc);   /* cartella dentro se stessa */
        const char *nm = fo_base(sc);
        char parent[PATH_MAX];
        snprintf(parent, sizeof parent, "%s", sc);
        char *sl = strrchr(parent, '/');
        if (sl == parent) parent[1] = 0; else if (sl) *sl = 0;
        int same_dir = !strcmp(parent, dd);
        if (same_dir && cut) { items[i].src[0] = 0; c->skipped++; continue; }   /* gia' li' */
        char name[300];
        if (same_dir) fo_unique(dd, nm, name, sizeof name); else snprintf(name, sizeof name, "%s", nm);
        snprintf(items[i].src, sizeof items[i].src, "%s", sc);
        if (snprintf(items[i].dst, sizeof items[i].dst, "%s%s%s", dd, !strcmp(dd, "/") ? "" : "/", name) >= (int)sizeof items[i].dst) return fo_fail(c, FO_ERRNO, ENAMETOOLONG, sc);
        if (fo_protect(items[i].dst)) return fo_fail(c, fo_protect(items[i].dst), 0, items[i].dst);
        items[i].exists = lstat(items[i].dst, &dt) == 0;
        if (items[i].exists) {
            if (S_ISDIR(st.st_mode) != S_ISDIR(dt.st_mode)) return fo_fail(c, FO_TYPE, 0, items[i].dst);   /* cartella su file o file su cartella */
            (*conflicts)++;
        }
    }
    return FO_OK;
}

/* copia/sposta gli elementi preparati con fo_prepare */
static int fo_run_paste(fo_ctx *c, fo_item *items, int n, const char *destdir, int cut) {
    long long bytes = 0, cnt = 0;
    int todo = 0;
    for (int i = 0; i < n; i++) {
        if (!items[i].src[0]) continue;
        todo++;
        if (fo_measure(items[i].src, &bytes, &cnt, 0) != 0) return fo_fail(c, FO_ERRNO, errno, items[i].src);
        if (items[i].exists && !c->overwrite) return fo_fail(c, FO_EXISTS, 0, items[i].dst);
    }
    c->total = bytes; c->done = 0; c->items_total = todo; c->items_done = 0;
    if (!todo) return fo_fail(c, FO_NOTHING, 0, "");
    struct statvfs sv;
    if (statvfs(destdir, &sv) == 0 && bytes > 0) {
        long long have = (long long)sv.f_bavail * (long long)sv.f_frsize;
        int cross = 0;
        struct stat a, b;
        if (cut && stat(destdir, &a) == 0 && stat(items[0].src, &b) == 0) cross = a.st_dev != b.st_dev;
        if ((!cut || cross) && have < bytes + 65536) { c->need = bytes; c->have = have; return fo_fail(c, FO_SPACE, ENOSPC, destdir); }
    }
    for (int i = 0; i < n; i++) {
        if (!items[i].src[0]) continue;
        long long b1 = 0, c1 = 0;
        fo_measure(items[i].src, &b1, &c1, 0);
        snprintf(c->cur, sizeof c->cur, "%s", fo_base(items[i].src));
        if (fo_tick(c)) return FO_CANCEL;
        int rc = 0;
        if (cut && !items[i].exists) {
            if (rename(items[i].src, items[i].dst) == 0) c->done += b1;
            else if (errno != EXDEV) return fo_fail(c, FO_ERRNO, errno, items[i].src);
            else rc = 1;
        } else rc = 1;
        if (rc) {   /* copia e, solo se e' andata bene tutta, si toglie l'originale */
            if (fo_copy_tree(c, items[i].src, items[i].dst, 0)) return c->code;
            if (cut) {
                fo_ctx r = *c; r.cb = NULL;
                if (fo_remove_tree(&r, items[i].src, 0)) { c->code = r.code; c->err = r.err; snprintf(c->errpath, sizeof c->errpath, "%s", r.errpath); return c->code; }
            }
        }
        c->items_done++;
        if (fo_tick(c)) return FO_CANCEL;
    }
    if (c->do_sync) sync();
    c->done = c->total;
    c->code = FO_OK;
    return FO_OK;
}

/* elimina: prima si controllano tutti (se uno e' protetto non si tocca niente). c->need = byte liberati */
/* ---------- cestino ----------
 * Eliminare sposta in <scheda>/.Trash/files/ (rename istantaneo, sulla stessa scheda) e scrive <scheda>/.Trash/info/<nome>.trashinfo
 * con Path= (l'origine) e DeletionDate=. Il boot, ZyperOS e .userdata non usano il cestino. Mai si seguono i link. */
static int fo_trash_on = 1;
#define FO_TRASH_DAYS 30

/* nome libero in dir: "nome (1).ext", "nome (2).ext", ... (il primo e' il nome stesso se e' libero) */
static void fo_unique_n(const char *dir, const char *name, char *out, size_t n) {
    char stem[300], ext[300] = "", p[PATH_MAX];
    snprintf(stem, sizeof stem, "%s", name);
    char *dot = strrchr(stem, '.');
    if (dot && dot != stem) { snprintf(ext, sizeof ext, "%s", dot); *dot = 0; }
    struct stat st;
    snprintf(out, n, "%s", name);
    for (int i = 1; i < 10000; i++) {
        snprintf(p, sizeof p, "%s/%s", dir, out);
        if (lstat(p, &st) != 0) return;
        snprintf(out, n, "%.200s (%d)%.40s", stem, i, ext);
    }
}
static int fo_mkdirs(const char *abs) {   /* crea tutti i pezzi (un pezzo che c'e' gia' va bene) */
    char t[PATH_MAX];
    snprintf(t, sizeof t, "%s", abs);
    for (char *p = t + 1; *p; p++)
        if (*p == '/') { *p = 0; if (mkdir(t, 0755) != 0 && errno != EEXIST) return -1; *p = '/'; }
    if (mkdir(t, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}
static int fo_trash_dir(int ri, char *files, char *info, size_t n) {   /* le due cartelle del cestino della scheda ri (si creano) */
    char base[PATH_MAX];
    snprintf(base, sizeof base, "%s/.Trash", fo_roots[ri]);
    snprintf(files, n, "%s/files", base); snprintf(info, n, "%s/info", base);
    if (fo_mkdirs(files) != 0 || fo_mkdirs(info) != 0) return -1;
    return 0;
}
static int fo_trash_put(fo_ctx *c, const char *abs) {   /* abs: percorso canonico dentro SD 1/SD 2, gia' controllato */
    int ri = fo_root_of(abs);
    char fd[PATH_MAX], id[PATH_MAX], nm[300], dst[PATH_MAX], ip[PATH_MAX + 32];
    if (ri < 0) return fo_fail(c, FO_P_OUTSIDE, 0, abs);
    if (fo_trash_dir(ri, fd, id, sizeof fd) != 0) return fo_fail(c, FO_TRASHFAIL, errno, abs);
    snprintf(c->cur, sizeof c->cur, "%s", fo_base(abs));
    fo_unique_n(fd, fo_base(abs), nm, sizeof nm);
    for (int i = 0; i < 10000; i++) {   /* anche il nome dell'info deve essere libero */
        snprintf(ip, sizeof ip, "%s/%s.trashinfo", id, nm);
        struct stat st;
        if (lstat(ip, &st) != 0) break;
        char t2[300]; snprintf(t2, sizeof t2, "%.200s (t%d)", fo_base(abs), i + 1); snprintf(nm, sizeof nm, "%s", t2);
        snprintf(dst, sizeof dst, "%s/%s", fd, nm);
        if (lstat(dst, &st) != 0) { snprintf(ip, sizeof ip, "%s/%s.trashinfo", id, nm); if (lstat(ip, &st) != 0) break; }
    }
    snprintf(dst, sizeof dst, "%s/%s", fd, nm);
    FILE *f = fopen(ip, "wx");
    if (!f) return fo_fail(c, FO_TRASHFAIL, errno, abs);
    time_t now = time(NULL); struct tm tmv; localtime_r(&now, &tmv);
    char ds[40]; strftime(ds, sizeof ds, "%Y-%m-%dT%H:%M:%S", &tmv);
    int ok = fprintf(f, "[Trash Info]\nPath=%s\nDeletionDate=%s\n", abs, ds) > 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok) { unlink(ip); return fo_fail(c, FO_TRASHFAIL, EIO, abs); }
    if (rename(abs, dst) != 0) { int e = errno; unlink(ip); return fo_fail(c, FO_TRASHFAIL, e, abs); }
    return 0;
}

typedef struct { char file[PATH_MAX], info[PATH_MAX], orig[PATH_MAX], name[256]; time_t when; int root; int is_dir; long long size; } fo_trash_item;

static int fo_trash_cmp(const void *a, const void *b) {   /* piu' recenti prima */
    const fo_trash_item *x = a, *y = b;
    return x->when < y->when ? 1 : x->when > y->when ? -1 : strcmp(x->name, y->name);
}
static time_t fo_parse_date(const char *s) {
    struct tm t; memset(&t, 0, sizeof t);
    int Y, M, D, h, m, sec;
    if (sscanf(s, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) != 6) return 0;
    t.tm_year = Y - 1900; t.tm_mon = M - 1; t.tm_mday = D; t.tm_hour = h; t.tm_min = m; t.tm_sec = sec; t.tm_isdst = -1;
    return mktime(&t);
}
/* gli elementi di tutti i cestini; *out va liberato con free. Torna quanti. */
static int fo_trash_list(fo_trash_item **out) {
    int cap = 16, n = 0;
    fo_trash_item *v = malloc((size_t)cap * sizeof *v);
    *out = v;
    if (!v) return 0;
    for (int ri = 0; ri < fo_nroots; ri++) {
        char fd[PATH_MAX];
        snprintf(fd, sizeof fd, "%s/.Trash/files", fo_roots[ri]);
        DIR *d = opendir(fd);
        if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            if (n == cap) { cap *= 2; fo_trash_item *nv = realloc(v, (size_t)cap * sizeof *v); if (!nv) break; v = nv; *out = v; }
            fo_trash_item *t = &v[n];
            memset(t, 0, sizeof *t);
            t->root = ri;
            snprintf(t->file, sizeof t->file, "%s/%s", fd, e->d_name);
            snprintf(t->info, sizeof t->info, "%s/.Trash/info/%s.trashinfo", fo_roots[ri], e->d_name);
            snprintf(t->name, sizeof t->name, "%s", e->d_name);
            struct stat st;
            if (lstat(t->file, &st) != 0) continue;
            t->is_dir = S_ISDIR(st.st_mode); t->size = S_ISREG(st.st_mode) ? st.st_size : 0; t->when = st.st_mtime;
            FILE *f = fopen(t->info, "r");
            if (f) {
                char ln[PATH_MAX + 16];
                time_t w = 0;
                while (fgets(ln, sizeof ln, f)) {
                    ln[strcspn(ln, "\r\n")] = 0;
                    if (!strncmp(ln, "Path=", 5)) snprintf(t->orig, sizeof t->orig, "%s", ln + 5);
                    else if (!strncmp(ln, "DeletionDate=", 13)) w = fo_parse_date(ln + 13);
                }
                fclose(f);
                if (w) t->when = w;
                if (t->orig[0]) snprintf(t->name, sizeof t->name, "%s", fo_base(t->orig));
            }
            n++;
        }
        closedir(d);
    }
    if (n > 1) qsort(v, (size_t)n, sizeof *v, fo_trash_cmp);
    return n;
}
/* elimina per sempre n elementi del cestino (con la barra di avanzamento) */
static int fo_trash_purge(fo_ctx *c, const fo_trash_item *it, int n) {
    long long bytes = 0, cnt = 0;
    c->code = 0; c->err = 0; c->errpath[0] = 0;
    for (int i = 0; i < n; i++) fo_measure(it[i].file, &bytes, &cnt, 0);
    c->total = cnt + n; c->done = 0; c->items_total = n; c->items_done = 0;
    for (int i = 0; i < n; i++) {
        int rc = fo_remove_tree(c, it[i].file, 0);
        if (rc) return c->code;
        unlink(it[i].info);
        c->items_done++; c->done++;
    }
    if (c->do_sync) sync();
    c->done = c->total; c->code = FO_OK;
    return FO_OK;
}
/* rimette un elemento dov'era: ricrea le cartelle che mancano; se il nome e' occupato aggiunge "(1)". out = dove e' finito */
static int fo_trash_restore(fo_ctx *c, const fo_trash_item *t, char *out, size_t on) {
    c->code = 0; c->err = 0; c->errpath[0] = 0;
    if (!t->orig[0] || t->orig[0] != '/') return fo_fail(c, FO_NOORIG, 0, t->file);
    int w = fo_protect(t->orig);
    if (w) return fo_fail(c, w, 0, t->orig);   /* l'origine e' ora protetta o fuori dalle schede */
    if (fo_root_of(t->orig) != t->root) return fo_fail(c, FO_P_OUTSIDE, 0, t->orig);
    char dir[PATH_MAX];
    snprintf(dir, sizeof dir, "%s", t->orig);
    char *sl = strrchr(dir, '/');
    if (!sl || sl == dir) return fo_fail(c, FO_NOORIG, 0, t->orig);
    *sl = 0;
    if (fo_mkdirs(dir) != 0) return fo_fail(c, FO_ERRNO, errno, dir);
    char cd[PATH_MAX];   /* dopo averle ricreate: la cartella vera deve stare ancora nella scheda e non essere protetta */
    if (fo_canon(dir, cd) != 0) return fo_fail(c, FO_ERRNO, errno, dir);
    if (fo_root_of(cd) != t->root || (!fo_is_root(cd) && fo_protect(cd))) return fo_fail(c, FO_P_OUTSIDE, 0, dir);
    char nm[300], dst[PATH_MAX];
    fo_unique_n(cd, fo_base(t->orig), nm, sizeof nm);
    snprintf(dst, sizeof dst, "%s/%s", cd, nm);
    if (rename(t->file, dst) != 0) return fo_fail(c, FO_ERRNO, errno, t->file);
    unlink(t->info);
    if (out) snprintf(out, on, "%s", dst);
    return FO_OK;
}
/* all'avvio: via per sempre quello che e' nel cestino da piu' di days giorni (una data nel futuro, orologio sbagliato: si lascia) */
static int fo_trash_autoclean(time_t now, int days) {
    fo_trash_item *v; int n = fo_trash_list(&v), gone = 0;
    for (int i = 0; i < n; i++) {
        if (v[i].when > now || now - v[i].when < (time_t)days * 86400) continue;
        fo_ctx c; memset(&c, 0, sizeof c);
        if (fo_trash_purge(&c, &v[i], 1) == FO_OK) gone++;
    }
    free(v);
    return gone;
}

static int fo_delete(fo_ctx *c, const char *const *paths, int n) {
    long long bytes = 0, cnt = 0;
    c->code = 0; c->err = 0; c->errpath[0] = 0;
    char (*cp)[PATH_MAX] = malloc((size_t)(n > 0 ? n : 1) * PATH_MAX);
    if (!cp) return fo_fail(c, FO_ERRNO, ENOMEM, "");
    int rc = 0;
    for (int i = 0; i < n && !rc; i++) {   /* nel boot si elimina un elemento alla volta */
        char t[PATH_MAX];
        if (fo_canon(paths[i], t) == 0 && fo_in_boot(t) && n > 1) rc = fo_fail(c, FO_BOOT_RULE, 0, t);
    }
    for (int i = 0; i < n && !rc; i++) {
        struct stat st;
        int w;
        if (fo_canon(paths[i], cp[i]) != 0) rc = fo_fail(c, FO_ERRNO, errno, paths[i]);
        else if ((w = fo_protect(cp[i]))) rc = fo_fail(c, w, 0, cp[i]);
        else if (lstat(cp[i], &st) != 0) rc = fo_fail(c, FO_ERRNO, errno, cp[i]);
        else if (fo_measure(cp[i], &bytes, &cnt, 0) != 0) rc = fo_fail(c, FO_ERRNO, errno, cp[i]);
    }
    if (!rc) {
        c->total = cnt; c->done = 0; c->items_total = n; c->items_done = 0; c->need = bytes;
        for (int i = 0; i < n && !rc; i++) {
            if (fo_in_boot(cp[i]) && fo_boot_backup(c, cp[i])) { rc = c->code; break; }   /* prima la copia di sicurezza */
            if (fo_trash_on && !fo_in_boot(cp[i])) { rc = fo_trash_put(c, cp[i]); if (!rc) c->done++; }   /* cestino: rename istantaneo */
            else rc = fo_remove_tree(c, cp[i], 0);
            if (!rc) c->items_done++;
        }
        if (!rc) { if (c->do_sync) sync(); c->done = c->total; c->code = FO_OK; }
    }
    free(cp);
    return rc ? c->code : FO_OK;
}

static int fo_mkdir(fo_ctx *c, const char *dir, const char *name) {
    c->code = 0; c->err = 0; c->errpath[0] = 0;
    if (!fo_valid_name(name)) return fo_fail(c, FO_NAME, 0, name);
    { char t[PATH_MAX]; if (fo_canon(dir, t) == 0 && fo_in_boot(t) && fo_boot_rw) return fo_fail(c, FO_BOOT_RULE, 0, dir); }
    int w = fo_dir_writable(dir);
    if (w) return fo_fail(c, w, 0, dir);
    char p[PATH_MAX];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    struct stat st;
    if (lstat(p, &st) == 0) return fo_fail(c, FO_EXISTS, 0, p);
    { char t[PATH_MAX]; if (fo_canon(p, t) == 0 && !fo_is_root(t) && (w = fo_protect(t))) return fo_fail(c, w, 0, p); }
    if (mkdir(p, 0755) != 0) return fo_fail(c, FO_ERRNO, errno, p);
    return FO_OK;
}

static int fo_rename(fo_ctx *c, const char *path, const char *newname) {
    c->code = 0; c->err = 0; c->errpath[0] = 0;
    char cp[PATH_MAX];
    if (fo_canon(path, cp) != 0) return fo_fail(c, FO_ERRNO, errno, path);
    int w = fo_protect(cp);
    if (w) return fo_fail(c, w, 0, cp);
    if (!fo_valid_name(newname)) return fo_fail(c, FO_NAME, 0, newname);
    char np[PATH_MAX];
    snprintf(np, sizeof np, "%s", cp);
    char *sl = strrchr(np, '/');
    snprintf(sl + 1, sizeof np - (size_t)(sl + 1 - np), "%s", newname);
    if ((w = fo_protect(np))) return fo_fail(c, w, 0, np);   /* neanche si puo' dare il nome di una cartella protetta */
    if (!strcmp(np, cp)) return FO_OK;
    struct stat a, b;
    if (lstat(np, &b) == 0) {   /* "a" -> "A" sulla FAT e' lo stesso file: si puo'; un altro file no */
        if (lstat(cp, &a) != 0 || a.st_ino != b.st_ino || a.st_dev != b.st_dev || strcasecmp(np, cp)) return fo_fail(c, FO_EXISTS, 0, np);
    }
    if (rename(cp, np) != 0) return fo_fail(c, FO_ERRNO, errno, cp);
    return FO_OK;
}

/* Prove: FILES_ROOT / FILES_ROOT2 / FILES_BOOT valgono SOLO con FILES_TEST impostata; senza, un launcher che li esporta per errore
   non spegne SD 2, Boot e Sistema. Ritorna il valore della variabile se in prova, altrimenti NULL. */
static inline const char *fo_test_env(const char *test, const char *val) {
    return (test && *test && val && *val) ? val : NULL;
}
#endif
