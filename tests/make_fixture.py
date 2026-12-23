#!/usr/bin/env python3
"""Crea una "scheda SD" finta per le anteprime di Files: python3 make_fixture.py <cartella-nuova>.
Non tocca nient'altro: scrive solo dentro la cartella data, che deve essere nuova (o vuota)."""
import os, sys, time

root = sys.argv[1]
extra = sys.argv[2:4]   # facoltativi: una seconda scheda (SD 2) e una finta partizione di boot
for d in [root] + extra:
    if os.path.exists(d) and os.listdir(d):
        sys.exit("la cartella %s non e' vuota" % d)
now = time.time()
DAY = 86400


def put(rel, size=0, age_days=1, text=None):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f:
        if text is not None:
            f.write(text.encode())
        elif size:
            blk = bytes((i * 7) % 251 for i in range(1024))
            for _ in range(size // 1024):
                f.write(blk)
            f.write(blk[: size % 1024])
    t = now - age_days * DAY
    os.utime(p, (t, t))


dir_ages = {}


def mk(rel, age_days=1):
    os.makedirs(os.path.join(root, rel), exist_ok=True)
    dir_ages[rel] = age_days


for d, a in (("Roms", 3), ("Music", 40), ("Photos", 12), ("Backups", 200), ("Docs", 2), ("ZyperOS", 90), (".userdata", 90), ("Saves", 5), ("Themes", 60)):
    mk(d, a)
put("ZyperOS/boot.cfg", 2048, 90)
put(".userdata/zyperos.db", 40960, 1)
put("Roms/gba/Advance Wars.gba", 4 * 1024 * 1024, 20)
put("Roms/gba/Metroid Fusion.gba", 8 * 1024 * 1024, 20)
put("Docs/Letter to Anna.txt", 3200, 2)
put("Docs/Résumé 2026.pdf", 182 * 1024, 2)
put("Docs/Città e Più.txt", 900, 4)
import zipfile
def mkzip(rel, entries):   # archivi di prova: uno normale e uno pericoloso
    with zipfile.ZipFile(os.path.join(root, rel), "w", zipfile.ZIP_DEFLATED) as z:
        for n, t in entries: z.writestr(n, t)
mkzip("Backups/Photos 2025.zip", [("Photos 2025/", ""), ("Photos 2025/summer/", ""), ("Photos 2025/summer/beach.jpg", "x" * 3000), ("Photos 2025/summer/sunset.jpg", "y" * 5000), ("Photos 2025/notes.txt", "ciao\n"), ("readme.txt", "hello\n")])
mkzip("Backups/evil.zip", [("../escape.txt", "no"), ("ok.txt", "ok")])
put("Saves/game-save.bin", 24 * 1024 * 1024, 5)
put("Saves/slot 1.sav", 32 * 1024, 5)
put("Photos/Foto vacanze estate 2026 con la famiglia al mare.jpg", 2 * 1024 * 1024, 12)
put("Music/track 01.mp3", 5 * 1024 * 1024, 40)
put("README.txt", 1500, 10, "Files fixture\n")
put("notes.txt", 700, 0.1)
put("changelog.md", 5200, 30)
put("wallpaper.png", 340 * 1024, 100)
put("backup-2025.zip", 61 * 1024 * 1024 // 32, 400)
put("._junk", 10, 1)          # file di Mac: Files non li mostra
put(".hidden-config", 20, 1)  # nascosto finche' non si attiva "Hidden Files"

for rel, age in dir_ages.items():   # per ultime: creare file dentro una cartella ne cambia la data
    t = now - age * DAY
    os.utime(os.path.join(root, rel), (t, t))

# testi per il visualizzatore
lines = []
for i in range(1, 61):
    lines.append("Line %d: Toolbox report - CPU 1.2 GHz, temperature 54 C, battery 87%%" % i if i % 7 else "Riga %d:\tcittà, perché, più, già: accenti e tab dentro il testo" % i)
lines.insert(3, "Una riga molto lunga che deve andare a capo a parola senza tagliare nessuna parola e senza perdere il resto del testo, anche con più di una riga a video: " * 2)
lines.insert(5, "    rientro di quattro spazi: resta com'è")
put("Docs/config.txt", 0, 1, "# la mia config\n")
put("Docs/Toolbox report.txt", 0, 1, "\n".join(lines) + "\n")
put("Docs/huge.log", 0, 3, "".join("2026-12-21 10:%02d:%02d [info] evento numero %d con un po' di testo per fare peso\n" % (i // 60 % 60, i % 60, i) for i in range(9000)))
# cestino: tre elementi (uno gia' vecchio di 27 giorni) con origine e data
rr = os.path.realpath(root)
for name, orig, age, size, folder in (("holiday-01.jpg", "Photos/holiday-01.jpg", 2, 1800 * 1024, False), ("Old notes", "Docs/Old notes", 12, 0, True), ("backup-saves.zip", "Backups/backup-saves.zip", 27, 5 * 1024 * 1024, False)):
    fp = os.path.join(root, ".Trash/files", name); os.makedirs(os.path.dirname(fp), exist_ok=True); os.makedirs(os.path.join(root, ".Trash/info"), exist_ok=True)
    if folder:
        os.makedirs(fp); open(os.path.join(fp, "a.txt"), "w").write("a")
    else:
        open(fp, "wb").write(b"x" * size)
    t = now - age * DAY
    open(os.path.join(root, ".Trash/info", name + ".trashinfo"), "w").write("[Trash Info]\nPath=%s/%s\nDeletionDate=%s\n" % (rr, orig, time.strftime("%Y-%m-%dT%H:%M:%S", time.localtime(t))))
if extra:
    sd2 = extra[0]
    for rel, size in (("Roms/snes/Super Mario World.sfc", 1024 * 1024), ("Roms/psx/Crash Bandicoot.bin", 6 * 1024 * 1024), ("Movies/film.mp4", 3 * 1024 * 1024), ("readme.txt", 300)):
        p = os.path.join(sd2, rel); os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, "wb").write(bytes((i * 5) % 251 for i in range(1024)) * (size // 1024) + b"x" * (size % 1024))
if len(extra) > 1:
    for rel, txt in (("config.txt", "# boot config\ndtoverlay=r36s\n"), ("cmdline.txt", "root=/dev/mmcblk0p2 ro\n"), ("overlays/panel.dtbo", "dtb"), ("kernel/Image", "k" * 4000)):
        p = os.path.join(extra[1], rel); os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, "w").write(txt)
