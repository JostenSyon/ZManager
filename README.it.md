<p align="center"><img src="zmanager/icon.png" width="128" alt="ZManager"></p>

# ZManager

**File manager di base per ZyperOS.** Aspetto nativo, 640x480.

*English: [README.md](README.md)*

> Testato solo su ZyperOS (R36S e cloni).

<p align="center">
<img src="screenshots/01-home.png" width="320">
<img src="screenshots/02-home-dark.png" width="320">
<img src="screenshots/03-home-italian.png" width="320">
<img src="screenshots/04-cartone-theme.png" width="320">
<img src="screenshots/05-folder.png" width="320">
<img src="screenshots/06-actions-menu.png" width="320">
<img src="screenshots/07-delete-confirm.png" width="320">
<img src="screenshots/08-copy-progress.png" width="320">
<img src="screenshots/09-new-folder.png" width="320">
<img src="screenshots/10-text-viewer.png" width="320">
<img src="screenshots/11-trash.png" width="320">
<img src="screenshots/12-trash-actions.png" width="320">
<img src="screenshots/13-shortcuts.png" width="320">
<img src="screenshots/14-zip-progress.png" width="320">
<img src="screenshots/15-zip-browse.png" width="320">
<img src="screenshots/16-zip-extract.png" width="320">
<img src="screenshots/17-boot-read-only.png" width="320">
<img src="screenshots/18-boot-unlock.png" width="320">
<img src="screenshots/19-settings.png" width="320">
<img src="screenshots/20-about.png" width="320">
</p>

## Tasti

| Tasto | Azione |
|---|---|
| Croce su/giù | muove il cursore; sinistra/destra e L1/R1 = una pagina |
| A | apre la cartella; su un file apre le azioni |
| B | sale di una cartella; con una selezione la toglie; in cima va tenuto premuto per uscire |
| X | azioni: Copia, Taglia, Incolla, Elimina, Crea archivio ZIP, Nuova cartella, Rinomina, Seleziona tutto (sulla Scheda SD 2: Espelli) |
| Y | seleziona / deseleziona (selezione multipla) |
| Start | impostazioni: tema (Auto, Chiaro, Scuro, Cartone), lingua, file nascosti, Cestino, Informazioni |

Tastiera per i nomi: A scrive, B cancella, X maiuscole/accenti, Y spazio, Start conferma (o i pulsanti Annulla e OK).

## Funzioni

- **Prima schermata:** Scheda SD 1, Scheda SD 2 (se montata), Partizione di boot (sola lettura) e le tue scorciatoie. X sulla Scheda SD 2 la espelle (sync e smontaggio); se qualcosa la sta ancora usando non succede niente e te lo dice.
- **Cestino** (acceso di serie, si spegne nelle Impostazioni): Elimina sposta in `.Trash` della *stessa* scheda (istantaneo), con data e percorso d'origine. Dalla prima schermata, "Cestino" ripristina (ricrea la cartella se manca, aggiunge "(1)" se il nome è occupato), elimina definitivamente o svuota. All'avvio si tolgono gli elementi più vecchi di 30 giorni (interruttore a parte nelle Impostazioni). Boot, `ZyperOS` e `.userdata` non usano il Cestino.
- **Scorciatoie:** X su una cartella > "Aggiungi alla Home" / "Rimuovi dalla Home". Fino a 16, salvate in `files.cfg`. Roms e Saves ci sono di serie. Una cartella sparita resta in lista, spenta.
- **ZIP:** X > "Crea archivio ZIP" (non sovrascrive mai: "nome (1).zip"; si annulla con B, non resta nessun file a metà). A su un `.zip` lo sfoglia in sola lettura; X > "Estrai qui" lo scompatta in una cartella. Due barre di avanzamento: file corrente e totale.
- **Lettori:** testo (.txt .log .md .json .sh .cfg .conf .csv e simili, primi 512 KB) e immagini.
- **Temi:** Auto (segue il sistema), Chiaro, Scuro e Cartone (la tavolozza dello store). Inglese e italiano.

## Sicurezza

- Si scrive solo dentro `/mnt/SDCARD` (e la Scheda SD 2). Tutto il resto è in sola lettura.
- La cartella principale della scheda, `ZyperOS/` e `.userdata/` si possono guardare e copiare, ma non tagliare, eliminare, rinominare né usare come destinazione. Se un solo elemento della richiesta è protetto, l'intera richiesta è rifiutata e non si tocca niente.
- I link simbolici non si seguono mai. Una cartella non si incolla dentro se stessa.
- La copia passa da un file temporaneo rinominato alla fine: un errore o un annullamento non rovina né l'originale né il file che c'era.
- Prima di sostituire o eliminare c'è una conferma con Annulla già selezionato; B non conferma mai. Lo spazio libero si controlla prima di copiare.
- Gli archivi ZIP con percorsi assoluti, `..` o `\` sono rifiutati per intero prima di scrivere (zip slip). I link dentro lo zip non si creano mai, nessun file esistente viene sovrascritto, al massimo 100000 voci.
- **Partizione di boot:** sola lettura. Per sbloccare la scrittura tieni L2+R2+Y per 3,5 s e conferma l'avviso (parte su Annulla). Resta scrivibile 3 minuti (indicatore rosso "BOOT m:ss"), poi torna in sola lettura, anche uscendo dall'app. Solo Copia, Incolla/Sostituisci, Rinomina ed Elimina di un elemento. Prima di sovrascrivere o eliminare, l'originale va in `/mnt/SDCARD/.userdata/r36s/files-boot-backup/<data-ora>/`.

## Installazione

Sulla console l'app sta in `Roms/Ports/zmanager/` con il launcher `ZManager.sh` in `Roms/Ports/`. La lingua Auto segue quella di ZyperOS.

## Compilare

```
# Mac (per le prove)
gcc -std=gnu11 -O1 -Wall -Wextra -Iui $(pkg-config --cflags sdl2 SDL2_ttf SDL2_image) -o build/files-ui-mac ui/files_ui.c $(pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lm

# Console (aarch64, SDL2 + SDL2_ttf + SDL2_image)
gcc -std=gnu11 -O2 -Iui -Iui/compat -I/usr/include/SDL2 -o files-ui ui/files_ui.c -lSDL2 -l:libSDL2_ttf-2.0.so.0 -l:libSDL2_image-2.0.so.0 -lm -lpthread
```

Test (solo su cartelle temporanee): `tests/run_tests.sh`. Screenshot: `tests/preview.sh` (serve `FILES_FONTS`, vedi lo script).

Licenza MIT.
