#!/bin/bash
# Compila ed esegue i test delle operazioni sui file (solo cartelle temporanee).
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/files-test-bin"
gcc -std=gnu11 -Wall -Wextra -g -fsanitize=address,undefined -o "$OUT" test_fileops.c
export FILES_ZIPHELPER="$(cd .. && pwd)/zmanager/zip_helper.py"   # l'aiutante ZIP (python3 + zipfile)
"$OUT"
