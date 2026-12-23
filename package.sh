#!/usr/bin/env bash
# Monta dist/CubeWorldExpanded a partir de uma pasta de build: package.sh <pasta-do-build>
set -euo pipefail
cd "$(dirname "$0")"
BUILD="${1:-build}"
OUT=dist/CubeWorldExpanded
rm -rf "$OUT"
mkdir -p "$OUT/files" "$OUT/assets"
cp "$BUILD/dinput8.dll" "$OUT/files/"
cp "$BUILD/cwe-install.exe" "$OUT/"
cp assets/cwe.ini "$OUT/files/cwe.ini"
cp assets/background.jpg "$OUT/files/"
cp -r assets/lang "$OUT/assets/"
cp -r assets/overrides "$OUT/assets/"
cp docs/LEIA-ME.txt "$OUT/LEIA-ME.txt"
echo "Pacote pronto em $OUT"
