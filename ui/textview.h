/* Files: lettura di un file di testo per il visualizzatore (solo lettura, nessuna SDL, provato in tests/test_fileops.c).
 * Si leggono al massimo TV_MAX byte; il testo si ripulisce: a capo CR/LF -> LF, tab -> 4 spazi, controlli -> spazio,
 * byte UTF-8 non validi -> '?'. Un file con NUL o troppi caratteri strani e' binario e non si apre. */
#ifndef TEXTVIEW_H
#define TEXTVIEW_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define TV_MAX (512 * 1024)

/* estensioni che si aprono direttamente nel visualizzatore */
static int tv_text_ext(const char *name) {
    static const char *E[] = {"txt", "log", "md", "json", "sh", "cfg", "conf", "csv", "ini", "xml", "yml", "yaml", "lst", "nfo", "gptk", "py", "c", "h", "js", "html", "css", "srt", NULL};
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name || !dot[1]) return 0;
    for (int i = 0; E[i]; i++) if (!strcasecmp(dot + 1, E[i])) return 1;
    return 0;
}
static int tv_has_ext(const char *name) { const char *dot = strrchr(name, '.'); return dot && dot != name && dot[1]; }

/* lunghezza di un carattere UTF-8 valido che comincia in s (0 se non e' valido) */
static int tv_u8len(const unsigned char *s, size_t left) {
    if (s[0] < 0x80) return 1;
    int n = (s[0] & 0xE0) == 0xC0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : (s[0] & 0xF8) == 0xF0 ? 4 : 0;
    if (!n || (size_t)n > left || (n == 2 && s[0] < 0xC2)) return 0;
    for (int i = 1; i < n; i++) if ((s[i] & 0xC0) != 0x80) return 0;
    return n;
}

/* 0 = ok (*out ripulito e terminato da 0, *len byte, *trunc = 1 se il file e' piu' lungo), -1 errore di lettura (errno), -2 binario */
static int tv_load(const char *path, char **out, size_t *len, int *trunc) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    unsigned char *raw = malloc(TV_MAX + 8);
    if (!raw) { fclose(f); return -1; }
    size_t n = fread(raw, 1, TV_MAX + 1, f);
    int err = ferror(f);
    fclose(f);
    if (err) { free(raw); return -1; }
    *trunc = n > TV_MAX;
    if (n > TV_MAX) n = TV_MAX;
    size_t probe = n < 4096 ? n : 4096, bad = 0;
    for (size_t i = 0; i < probe; i++) {
        unsigned char c = raw[i];
        if (c == 0) { free(raw); return -2; }
        if (c < 0x20 && c != '\n' && c != '\r' && c != '\t' && c != '\f') bad++;
    }
    for (size_t i = 0; i < probe;) { int k = tv_u8len(raw + i, probe - i); if (!k && !(probe == 4096 && i + 4 > probe)) { bad++; i++; } else i += k ? (size_t)k : 1; }
    if (bad > 8 && bad * 20 > probe) { free(raw); return -2; }   /* piu' del 5% di caratteri strani (nei file non minuscoli) */
    char *o = malloc(n * 4 + 8);
    if (!o) { free(raw); return -1; }
    size_t w = 0;
    for (size_t i = 0; i < n;) {
        unsigned char c = raw[i];
        if (c == '\r') { i++; if (i < n && raw[i] == '\n') continue; o[w++] = '\n'; continue; }
        if (c == '\n') { o[w++] = '\n'; i++; continue; }
        if (c == '\t') { memcpy(o + w, "    ", 4); w += 4; i++; continue; }
        if (c < 0x20 || c == 0x7f) { o[w++] = ' '; i++; continue; }
        int k = tv_u8len(raw + i, n - i);
        if (!k) { if (*trunc && n - i < 4) break; o[w++] = '?'; i++; continue; }   /* carattere tagliato dal limite: si scarta */
        memcpy(o + w, raw + i, (size_t)k); w += (size_t)k; i += (size_t)k;
    }
    o[w] = 0;
    free(raw);
    *out = o; *len = w;
    return 0;
}

/* un file senza estensione (o con estensione sconosciuta) e' testo? guarda i primi 4 KB */
static int tv_sniff(const char *path) {
    char *b; size_t l; int t;
    int rc = tv_load(path, &b, &l, &t);
    if (rc == 0) free(b);
    return rc == 0;
}
#endif
