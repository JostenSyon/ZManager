#!/bin/bash
# Builds dist/zmanager-<version>.zip: the aarch64 program (compiled in Docker, Debian 12 like the console) + launcher + helpers.
# Needs Docker running. Usage: ./build.sh
set -e
cd "$(dirname "$0")"
VER="$(head -1 zmanager/version.txt | tr -d '\r ')"
IMG=zmanager-build
docker build -q -t "$IMG" docker >/dev/null
mkdir -p build dist
docker run --rm -v "$PWD":/src:ro -v "$PWD/build":/out "$IMG" sh -c '
  gcc -std=gnu11 -O2 -Wall -Iui -Iui/compat -I/usr/include/SDL2 -o /out/files-ui ui/files_ui.c \
    -lSDL2 -l:libSDL2_ttf-2.0.so.0 -l:libSDL2_image-2.0.so.0 -lm -lpthread && strip /out/files-ui'
python3 - "$VER" <<'PY'
import sys, zipfile
ver = sys.argv[1]
out = f"dist/zmanager-{ver}.zip"
files = [("ZManager.sh", "ZManager.sh", 0o755), ("build/files-ui", "zmanager/files-ui", 0o755)]
for n in ("icon.png", "version.txt", "zip_helper.py", "zy_look.py", "make_icon.py"):
    files.append((f"zmanager/{n}", f"zmanager/{n}", 0o644))
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for src, dst, mode in files:
        i = zipfile.ZipInfo(dst, date_time=(2026, 1, 1, 0, 0, 0))
        i.external_attr = mode << 16
        i.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(i, open(src, "rb").read())
print(out)
PY
shasum -a 256 "dist/zmanager-$VER.zip"
