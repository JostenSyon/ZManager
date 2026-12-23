<p align="center"><img src="zmanager/icon.png" width="128" alt="ZManager"></p>

# ZManager

**A basic file manager for ZyperOS.** Native look, 640x480.

*Italiano: [README.it.md](README.it.md)*

> Tested only on ZyperOS (R36S and clones).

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

## Buttons

| Button | Action |
|---|---|
| D-pad up/down | move the cursor; left/right and L1/R1 = one page |
| A | open a folder; on a file, open the actions |
| B | go up one folder; with a selection, clear it; at the top, hold to exit |
| X | actions: Copy, Cut, Paste, Delete, Create ZIP Archive, New Folder, Rename, Select All (on SD Card 2: Eject) |
| Y | select / unselect (multiple selection) |
| Start | settings: theme (Auto, Light, Dark, Cartone), language, hidden files, Trash, About |

Name keyboard: A types, B erases, X shift/accents, Y space, Start confirms (or the Cancel and OK buttons).

## Features

- **Home screen:** SD Card 1, SD Card 2 (if mounted), Boot Partition (read only) and your shortcuts. X on SD Card 2 ejects it (sync + unmount); if something is still using it, nothing happens and you are told.
- **Trash** (on by default, can be turned off in Settings): Delete moves items to `.Trash` on the *same* card (instant), with date and original path. From the home screen, "Trash" can restore (the folder is recreated if missing, "(1)" is added if the name is taken), delete forever or empty. Items older than 30 days are removed at start-up (separate switch in Settings). Boot, `ZyperOS` and `.userdata` never use the Trash.
- **Shortcuts:** X on a folder > "Add to Home Screen" / "Remove from Home Screen". Up to 16, saved in `files.cfg`. Roms and Saves are there by default. A missing folder stays in the list, greyed out.
- **ZIP:** X > "Create ZIP Archive" (never overwrites: "name (1).zip"; cancel with B, no half-written file). A on a `.zip` browses it read only; X > "Extract Here" unpacks it into a folder. Two progress bars: current file and total.
- **Viewers:** text (.txt .log .md .json .sh .cfg .conf .csv and similar, first 512 KB) and images.
- **Themes:** Auto (follows the system), Light, Dark and Cartone (the store palette). English and Italian.

## Safety

- Writing is only allowed inside `/mnt/SDCARD` (and SD Card 2). Everything else is read only.
- The card's main folder, `ZyperOS/` and `.userdata/` can be browsed and copied, but not cut, deleted, renamed or used as a destination. If any item of a request is protected, the whole request is refused and nothing is touched.
- Symbolic links are never followed. A folder is never pasted into itself.
- Copies go through a temporary file renamed at the end: an error or a cancel never damages the original or the file that was there.
- Before replacing or deleting there is a confirmation with Cancel already selected; B never confirms. Free space is checked before copying.
- ZIP archives with absolute paths, `..` or `\` are refused as a whole before writing anything (zip slip). Links inside a zip are never created, files are never overwritten, max 100000 entries.
- **Boot partition:** read only. To unlock writing, hold L2+R2+Y for 3.5 s and confirm the warning (it starts on Cancel). It stays writable for 3 minutes (red "BOOT m:ss" indicator), then goes back to read only, also when you leave the app. Only Copy, Paste/Replace, Rename and Delete of one item. Before overwriting or deleting, the original goes to `/mnt/SDCARD/.userdata/r36s/files-boot-backup/<date-time>/`.

## Install

On the console the app lives in `Roms/Ports/zmanager/` with the launcher `ZManager.sh` in `Roms/Ports/`. Language Auto follows the ZyperOS language.

## Build

```
# Mac (for tests)
gcc -std=gnu11 -O1 -Wall -Wextra -Iui $(pkg-config --cflags sdl2 SDL2_ttf SDL2_image) -o build/files-ui-mac ui/files_ui.c $(pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lm

# Console (aarch64, SDL2 + SDL2_ttf + SDL2_image)
gcc -std=gnu11 -O2 -Iui -Iui/compat -I/usr/include/SDL2 -o files-ui ui/files_ui.c -lSDL2 -l:libSDL2_ttf-2.0.so.0 -l:libSDL2_image-2.0.so.0 -lm -lpthread
```

Tests (on temporary folders only): `tests/run_tests.sh`. Screenshots: `tests/preview.sh` (needs `FILES_FONTS`, see the script).

MIT License.
