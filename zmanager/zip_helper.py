#!/usr/bin/env python3
"""Aiutante ZIP di Files: elenca, comprime ed estrae con le regole di sicurezza in un posto solo. Lo lancia files-ui senza shell
(argomenti passati uno per uno). Solo libreria standard. Mai si seguono i link; mai si scrive fuori dalla cartella data.
  zip_helper.py list ZIP                      -> record separati da NUL: dir, link, non sicuro, dimensione, data, nome  (poi "\\n")
  zip_helper.py compress OUT BASE NOME...     -> comprime i NOME (relativi a BASE) in OUT
  zip_helper.py extract ZIP CARTELLA          -> estrae in CARTELLA (che deve esistere ed essere vuota)
Righe di avanzamento su stdout:  T <voci> <byte>  /  P <n> <byte del file>\\t<nome>  /  B <byte fatti>  /  OK <link saltati>  /  ERR <codice> <testo>.
Codici: unsafe (percorso fuori dalla cartella), toomany, bad (archivio illeggibile), io (errore sui file)."""
import os, stat, sys, time, zipfile

MAX_ENTRIES = 100000
BAD_CHARS = '<>:"|?*\\'


def safe_parts(name):
    """I pezzi del percorso di una voce, oppure None se e' pericolosa (assoluta, con "..", con "\\" o ":" di unita', troppo lunga)."""
    if not name or len(name) > 1000 or "\0" in name or "\\" in name or name.startswith("/"):
        return None
    parts = [p for p in name.split("/") if p not in ("", ".")]
    if any(p == ".." for p in parts) or not parts:
        return None
    if len(parts[0]) == 2 and parts[0][1] == ":":
        return None
    return parts


def clean(part):
    """Il nome di un pezzo senza i caratteri che la scheda (exFAT) non accetta; mai vuoto."""
    out = "".join("_" if (c in BAD_CHARS or ord(c) < 32) else c for c in part).rstrip(". ")
    return out or "_"


def is_link(zi):
    return zi.create_system == 3 and stat.S_ISLNK(zi.external_attr >> 16)


def out(line):
    sys.stdout.write(line + "\n")
    sys.stdout.flush()


_last = [0.0]


def progress(done, force=False):
    """Riga "B <byte fatti>", al massimo 10 volte al secondo."""
    t = time.monotonic()
    if force or t - _last[0] >= 0.1:
        _last[0] = t
        out("B %d" % done)


def die(code, text):
    out("ERR %s %s" % (code, text.replace("\n", " ")))
    sys.exit(1)


def open_zip(path):
    try:
        z = zipfile.ZipFile(path, "r")
    except Exception as e:
        die("bad", str(e))
    if len(z.infolist()) > MAX_ENTRIES:
        die("toomany", str(len(z.infolist())))
    return z


def cmd_list(path):
    z = open_zip(path)
    w = sys.stdout.buffer
    for zi in z.infolist():
        d = zi.filename.endswith("/")
        try:
            t = int(time.mktime(zi.date_time + (0, 0, -1)))
        except Exception:
            t = 0
        rec = [b"1" if d else b"0", b"1" if is_link(zi) else b"0", b"0" if safe_parts(zi.filename) else b"1",
               str(zi.file_size).encode(), str(t).encode(), zi.filename.encode("utf-8", "replace")]
        w.write(b"\0".join(rec) + b"\0")
    w.write(b"\n")
    w.flush()


def cmd_extract(path, dest):
    z = open_zip(path)
    infos = z.infolist()
    for zi in infos:
        if safe_parts(zi.filename) is None:
            die("unsafe", zi.filename)
    out("T %d %d" % (len(infos), sum(zi.file_size for zi in infos)))
    skipped = 0
    done = 0
    for n, zi in enumerate(infos, 1):
        parts = [clean(p) for p in safe_parts(zi.filename)]
        target = os.path.join(dest, *parts)
        out("P %d %d\t%s" % (n, 0 if zi.filename.endswith("/") else zi.file_size, parts[-1]))
        if is_link(zi):
            skipped += 1   # i link non si creano mai
            continue
        try:
            if zi.filename.endswith("/"):
                os.makedirs(target, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with z.open(zi) as src, open(target, "xb") as dst:   # "x": mai sopra a una cosa che c'e' gia' (ne' dentro a un link)
                while True:
                    buf = src.read(1 << 20)
                    if not buf:
                        break
                    dst.write(buf)
                    done += len(buf)
                    progress(done)
            progress(done, True)
            try:
                mode = (zi.external_attr >> 16) & 0o777 if zi.create_system == 3 else 0o644
                os.chmod(target, 0o755 if mode & 0o100 else 0o644)
                t = time.mktime(zi.date_time + (0, 0, -1))
                os.utime(target, (t, t))
            except Exception:
                pass
        except FileExistsError:
            die("io", "double " + zi.filename)
        except Exception as e:
            die("io", "%s: %s" % (parts[-1], getattr(e, "strerror", None) or str(e)))
    out("OK %d" % skipped)


def walk(base, name, acc):
    """Voci da comprimere: (nome nell'archivio, percorso, tipo). Mai si entra in un link."""
    p = os.path.join(base, name)
    st = os.lstat(p)
    if stat.S_ISLNK(st.st_mode):
        acc.append((name, p, "l"))
    elif stat.S_ISDIR(st.st_mode):
        acc.append((name, p, "d"))
        for e in sorted(os.listdir(p)):
            walk(base, name + "/" + e, acc)
    elif stat.S_ISREG(st.st_mode):
        acc.append((name, p, "f"))
    # file speciali (socket, fifo, dispositivi): saltati


def cmd_compress(outp, base, names):
    acc = []
    try:
        for nm in names:
            walk(base, nm, acc)
    except Exception as e:
        die("io", str(e))
    if len(acc) > MAX_ENTRIES:
        die("toomany", str(len(acc)))
    total = 0
    for _, p, k in acc:
        if k == "f":
            try:
                total += os.lstat(p).st_size
            except OSError:
                pass
    out("T %d %d" % (len(acc), total))
    try:
        try:
            z = zipfile.ZipFile(outp, "x", zipfile.ZIP_DEFLATED, allowZip64=True, strict_timestamps=False)
        except TypeError:
            z = zipfile.ZipFile(outp, "x", zipfile.ZIP_DEFLATED, allowZip64=True)
        with z:
            done = 0
            for n, (arc, p, k) in enumerate(acc, 1):
                try:
                    fsz = os.lstat(p).st_size if k == "f" else 0
                except OSError:
                    fsz = 0
                out("P %d %d\t%s" % (n, fsz, arc.split("/")[-1]))
                if k == "l":
                    zi = zipfile.ZipInfo(arc)
                    zi.create_system = 3
                    zi.external_attr = (stat.S_IFLNK | 0o777) << 16
                    z.writestr(zi, os.readlink(p))   # il link si salva com'e': non si legge cio' che c'e' dietro
                elif k == "d":
                    z.write(p, arc + "/")
                else:
                    zi = zipfile.ZipInfo.from_file(p, arc)
                    zi.compress_type = zipfile.ZIP_DEFLATED
                    with open(p, "rb") as src, z.open(zi, "w", force_zip64=True) as dst:
                        while True:
                            buf = src.read(1 << 20)
                            if not buf:
                                break
                            dst.write(buf)
                            done += len(buf)
                            progress(done)
                    progress(done, True)
    except Exception as e:
        die("io", "%s" % (getattr(e, "strerror", None) or str(e)))
    out("OK 0")


def main(a):
    try:
        if a[0] == "list" and len(a) == 2:
            cmd_list(a[1])
        elif a[0] == "extract" and len(a) == 3:
            cmd_extract(a[1], a[2])
        elif a[0] == "compress" and len(a) >= 4:
            cmd_compress(a[1], a[2], a[3:])
        else:
            die("bad", "usage")
    except SystemExit:
        raise
    except Exception as e:
        die("io", str(e))


if __name__ == "__main__":
    main(sys.argv[1:])
