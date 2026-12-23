# ZManager

File manager di base per R36S con ZyperOS, nello stile nativo (C/SDL2, 640x480, solo tasti).

| Tasto | Azione |
|---|---|
| D-pad su/giù | muove il cursore; sinistra/destra e L1/R1 = una pagina |
| A | apre la cartella; su un file apre le azioni |
| B | su di una cartella; con una selezione la toglie; alla radice esce |
| X | azioni: Copia, Taglia, Incolla, Elimina, Nuova cartella, Rinomina, Seleziona tutto |
| Y | seleziona / deseleziona (selezione multipla) |
| Start | impostazioni: tema (Auto = chiaro o scuro nativo del sistema, Chiaro, Scuro, Cartone = tavolozza dello store), lingua, file nascosti |

Tastiera per i nomi: A scrive, B cancella, X maiuscole/accenti, Y spazio, Start conferma (o i pulsanti Cancel e OK).

## Protezioni (ui/fileops.h)

- Si scrive solo dentro `/mnt/SDCARD`. `/` e tutto quello che sta fuori dalla scheda è in sola lettura.
- La cartella principale della scheda, `ZyperOS/` e `.userdata/` (con tutto il contenuto, senza distinguere le maiuscole come sulla FAT)
  si possono guardare e copiare, ma non tagliare, eliminare, rinominare né usare come destinazione. Se un elemento è protetto la
  richiesta intera viene rifiutata e non si tocca niente.
- I link simbolici non si seguono mai: si copiano o si tolgono come link. Una cartella non si incolla dentro se stessa.
- La copia passa da un file temporaneo e lo rinomina a fine copia: un errore o un annullamento non rovina né l'originale né il file che c'era.
- Prima di sostituire e prima di eliminare c'è una conferma con Annulla già selezionato; B non conferma mai.
- Lo spazio libero si controlla prima di copiare.

## Prove sul Mac

```
tests/run_tests.sh        # operazioni sui file, su cartelle temporanee
tests/preview.sh          # PNG in preview/files/ (serve build/files-ui-mac, vedi la riga di compilazione in preview.sh)
```

Variabili di prova (solo con `FILES_TEST=1`): `FILES_ROOT`, `FILES_START`, `FILES_SHOT`, `FILES_KEYS`, `FILES_SHOT_PCT`, `FILES_THEME`, `FILES_LANG`, `FILES_FONTS`.

## Scheda SD 2, Boot, lettore di testo, uscita

- Radice virtuale: SD 1, SD 2 (se montata), Partizione di boot (sola lettura). B alla radice va tenuto premuto 1,2 s per uscire (`FILES_EXIT_HOLD_MS` in `ui/anim.h`).
- Lettore di testo (menu "Apri"): .txt .log .md .json .sh .cfg .conf .csv e simili, primi 512 KB.
- Boot scrivibile: si sblocca tenendo L2+R2+Y per 3,5 s (barra dopo 450 ms) e confermando l'avviso (parte su Annulla).
  Il tempo (3 minuti) parte dallo sblocco e non si rinnova: uscendo dal boot resta scrivibile (indicatore rosso "BOOT m:ss" nell'intestazione)
  e rientrando c'e' il tempo residuo, senza rifare la pressione. Torna in sola lettura solo alla scadenza (anche fuori dal boot) o
  uscendo dall'app (uscita normale, SIGTERM/SIGINT, errore; in piu' `ZManager.sh` rimonta ro e smonta se serve).
  Solo Copia, Incolla/Sostituisci, Rinomina, Elimina di un elemento. Prima di sovrascrivere o eliminare, l'originale va in
  `/mnt/SDCARD/.userdata/r36s/files-boot-backup/<data-ora>/`; senza spazio non si scrive.

## Cestino, scorciatoie, ZIP

**Cestino** (acceso di serie, si spegne in Start > Impostazioni). Elimina sposta in `.Trash` della *stessa* scheda (SD 1 / SD 2): è un rename, quindi istantaneo. Con data e percorso d'origine in `.Trash/info/*.trashinfo`. Boot, ZyperOS e `.userdata` non lo usano; col cestino spento si elimina davvero. Dalla prima schermata, "Trash": Ripristina (ricrea la cartella se manca, aggiunge "(1)" se il nome è occupato), Elimina definitivamente e Svuota (conferma col cursore su Annulla). All'avvio si cancellano gli elementi più vecchi di 30 giorni: è un interruttore a parte in Impostazioni ("Pulizia dopo 30 giorni", acceso di serie, `trashclean=` in `files.cfg`) e col cestino spento non ha effetto. Mai si seguono i link; il cestino non si elimina né si sposta dentro se stesso.

**Scorciatoie.** Sotto SD1/SD2/Boot/System, gruppo "Shortcuts" (Trash sempre per prima, fissa). X su una cartella > "Add to Home Screen" / "Remove from Home Screen". Si salvano in `files.cfg` (`shortcut=<percorso>`); di serie: Roms e Saves, se esistono. Una cartella sparita resta in lista, spenta ("Missing"), senza errori. Solo cartelle dentro SD1/SD2 (non Boot, non `.Trash`), al massimo 16.

**ZIP** (`ui/ziputil.h` + `zmanager/zip_helper.py`: python3 con `zipfile`, lanciato con fork/execvp senza shell, argomenti uno per uno).
- X > "Crea archivio ZIP": crea `nome.zip` nella stessa cartella (se esiste "nome (1).zip", mai sovrascritto), barra fino al 100%, annullabile con B (non resta nessun file a metà: si scrive su un temporaneo e poi si rinomina). Solo dentro SD1/SD2 scrivibili.
- A su un `.zip`: il contenuto come cartella di sola lettura (sottocartelle comprese). X > "Extract Here": scompatta in una cartella col nome dello zip (stessa regola "(1)").
- Sicurezza: archivi con percorsi assoluti, `..` o `\` sono rifiutati per intero (zip slip) prima di scrivere; i link simbolici dentro lo zip non si creano mai (e comprimendo si salvano come link, senza seguirli); si scrive sempre con "x" (mai sopra a un file esistente); fino a 100000 voci; se lo spazio libero non basta si avvisa e non si estrae niente. Il boot non è mai destinazione.
- Test: `tests/run_tests.sh` (zip veri, archivi pericolosi scritti a mano, annullamento, boot, sola lettura).

## Compilare

```
# Mac (per le prove)
gcc -std=gnu11 -O1 -Wall -Wextra -Iui $(pkg-config --cflags sdl2 SDL2_ttf SDL2_image) -o build/files-ui-mac ui/files_ui.c $(pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lm

# Console (aarch64, SDL2 + SDL2_ttf + SDL2_image)
gcc -std=gnu11 -O2 -Iui -Iui/compat -I/usr/include/SDL2 -o files-ui ui/files_ui.c -lSDL2 -l:libSDL2_ttf-2.0.so.0 -l:libSDL2_image-2.0.so.0 -lm -lpthread
```

Sulla console l'app sta in `Roms/Ports/zmanager/` con il launcher `ZManager.sh`. Solo ZyperOS. Licenza MIT.
