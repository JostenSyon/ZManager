#!/usr/bin/env python3
"""Icona di Files (file manager): una cartella semplice stile Finder, pixel art 64x64 ingrandita x4 = 256x256.
Stesso stile e stessa cornice di Toolbox. Solo libreria standard.
Uso: make_icon.py FILE.png [accent] [kraft|grey|accent]
  kraft  = cartella di cartone come la borsa dello store (default)
  grey   = cartella grigia
  accent = cartella nel colore accent (il tema dell'utente)
accent = nome ZyperOS (lime, green, teal, blue, purple, pink, red, orange, yellow, silver), "#rrggbb" oppure "auto"."""
import os, struct, sys, zlib

ACCENTS = {"lime": (190, 242, 60), "green": (94, 224, 138), "teal": (63, 212, 192), "blue": (116, 176, 255),
           "purple": (181, 155, 255), "pink": (255, 148, 200), "red": (255, 122, 112), "orange": (255, 160, 77),
           "yellow": (255, 216, 77), "silver": (211, 213, 207)}


def zyperos_accent():
    try:
        import sqlite3
        db = os.path.join(os.environ.get("USERDATA_PATH", ""), "zyperos.db")
        con = sqlite3.connect("file:%s?mode=ro" % db, uri=True, timeout=1)
        row = con.execute("SELECT value FROM settings WHERE key='look.accent'").fetchone()
        con.close()
        return row[0] if row else "lime"
    except Exception:
        return "lime"


def parse(a):
    if a == "auto":
        a = zyperos_accent()
    a = (a or "lime").strip().lower()
    if a in ACCENTS:
        return ACCENTS[a]
    if a.startswith("#") and len(a) == 7:
        try:
            return tuple(int(a[i:i + 2], 16) for i in (1, 3, 5))
        except ValueError:
            pass
    return ACCENTS["lime"]


TERRACOTTA = (184, 88, 58, 255)   # scritta sul cartone
TXT_DARK = 0.5                    # scritta sulla cartella accent: accent scurito di questa frazione


def render(mode="kraft", accent=(190, 242, 60)):
    """Cartella stile Finder in pixel art, sfondo trasparente: UNA sola sagoma (dorso con la linguetta in alto a sinistra che
    si raccorda al dorso con una spalla inclinata) e il fronte piu' scuro davanti. Griglia 32 (pixel doppi su 64)."""
    W = H = 64
    C = [[None] * W for _ in range(H)]
    def px(x, y, c):
        if 0 <= x < W and 0 <= y < H: C[y][x] = c
    def rect(x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1): px(x, y, c)
    def P(x, y, c): rect(2 * x, 2 * y, 2 * x + 1, 2 * y + 1, c)
    mix = lambda c, t, a: tuple(int(c[i] * (1 - a) + t[i] * a) for i in range(3)) + (255,)
    INK = (62, 46, 34, 255) if mode == "kraft" else (20, 22, 32, 255)
    base = {"accent": tuple(accent[:3]), "grey": (150, 156, 168)}.get(mode, (214, 178, 128))
    B = base + (255,)
    BACK, BD, BL = mix(base, (255, 255, 255), 0.28), mix(base, (0, 0, 0), 0.25), mix(base, (255, 255, 255), 0.45)
    # dorso: righe (y: da x0 a x1); linguetta y5..8 con spalla inclinata, poi il corpo
    back = {5: (3, 13), 6: (2, 14), 7: (2, 15), 8: (2, 17), 9: (2, 28)}
    for y in range(10, 29): back[y] = (2, 29)
    back[29] = (3, 28)
    front = {y: (2, 29) for y in range(13, 29)}
    front[12] = (3, 28); front[29] = (3, 28)
    cells = {}
    for y, (a, b) in back.items():
        for x in range(a, b + 1): cells[(x, y)] = BACK
    for y, (a, b) in front.items():
        for x in range(a, b + 1): cells[(x, y)] = B
    for x in range(3, 29): cells[(x, 12)] = BL          # luce sul bordo alto del fronte
    for x in range(3, 29): cells[(x, 29)] = BD          # ombra sul bordo basso
    for x in range(3, 29): cells[(x, 11)] = BD          # ombra del dorso sotto la linguetta, subito sopra il fronte
    # contorno scuro: ogni cella vuota vicina (anche in diagonale) a una piena
    out = set()
    for (x, y) in cells:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if (x + dx, y + dy) not in cells: out.add((x + dx, y + dy))
    for (x, y) in out: P(x, y, INK)
    for (x, y), c in cells.items(): P(x, y, c)
    # iniziali "ZM" sul fronte (pixel da 3x3): terracotta sul cartone/grigio, accent scurito sulla cartella accent
    TXT = mix(accent[:3], (0, 0, 0), TXT_DARK) if mode == "accent" else TERRACOTTA
    GLY = {"Z": ["###", "..#", ".#.", "#..", "###"], "M": ["#...#", "##.##", "#.#.#", "#...#", "#...#"]}
    x = 15
    for g in "ZM":
        for j, row in enumerate(GLY[g]):
            for i, c in enumerate(row):
                if c == "#":
                    rect(x + 3 * i, 35 + 3 * j, x + 3 * i + 2, 35 + 3 * j + 2, TXT)
        x += 3 * len(GLY[g][0]) + 3
    return C


def png(C, scale=4):
    h, w = len(C) * scale, len(C[0]) * scale
    raw = bytearray()
    for srow in C:
        raw += (b"\x00" + b"".join(bytes(c or (0, 0, 0, 0)) * scale for c in srow)) * scale
    def ch(t, d):
        b = struct.pack(">I", len(d)) + t + d
        return b + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + ch(b"IDAT", zlib.compress(bytes(raw), 6)) + ch(b"IEND", b""))


if __name__ == "__main__":
    if len(sys.argv) < 2: sys.exit(__doc__)
    accent = parse(sys.argv[2] if len(sys.argv) > 2 else "lime")
    mode = sys.argv[3] if len(sys.argv) > 3 else "kraft"
    open(sys.argv[1], "wb").write(png(render(mode, accent), 4))
