/* Files: blocco e sblocco della scrittura sulla partizione di boot. Nessuna SDL e nessun mount qui dentro: il rimontaggio vero
 * lo fa una funzione data (do_remount), cosi' i test usano un finto mount. Di norma e' in sola lettura; sbloccata torna sola lettura
 * solo alla scadenza del tempo (BL_TIMEOUT_MS dallo sblocco, fisso: le azioni non lo rinnovano e uscire dal boot non lo azzera)
 * o quando si esce dall'app. */
#ifndef BOOTLOCK_H
#define BOOTLOCK_H
#include "fileops.h"

#define BL_TIMEOUT_MS (3 * 60 * 1000)
#define BL_HOLD_MS 3500      /* L1+R1+Y tenuti premuti */
#define BL_BAR_AFTER_MS 450  /* la barra compare dopo */

typedef struct BootLock BootLock;
struct BootLock {
    int rw;                              /* 1 = scrivibile adesso */
    unsigned long deadline;              /* ms: istante di scadenza, fissato dallo sblocco */
    int (*do_remount)(void *ud, int rw); /* 0 se riuscito */
    void *ud;
};
static int bl_unlock(BootLock *b, unsigned long now) {
    if (b->rw) return 0;
    if (b->do_remount && b->do_remount(b->ud, 1) != 0) { fo_boot_rw = 0; return -1; }   /* se non si rimonta, resta in sola lettura */
    b->rw = 1; fo_boot_rw = 1; b->deadline = now + BL_TIMEOUT_MS;
    return 0;
}
static int bl_lock(BootLock *b) {
    int rc = 0;
    fo_boot_rw = 0;                      /* prima si blocca la logica, poi si rimonta */
    if (b->rw) { b->rw = 0; if (b->do_remount) rc = b->do_remount(b->ud, 0); }
    return rc;
}
static int bl_tick(BootLock *b, unsigned long now) {   /* 1 se e' appena scaduto e si e' ribloccato */
    if (b->rw && (long)(now - b->deadline) >= 0) { bl_lock(b); return 1; }
    return 0;
}
static int bl_seconds_left(const BootLock *b, unsigned long now) {
    if (!b->rw) return 0;
    long ms = (long)(b->deadline - now);
    return ms <= 0 ? 0 : (int)((ms + 999) / 1000);
}
#endif
