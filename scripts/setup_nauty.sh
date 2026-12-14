#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NAUTY_VER="2_8_9"
SRC_BASE="$HOME/nauty_src"
NAUTY_DIR="$SRC_BASE/nauty${NAUTY_VER}"
BIN_DIR="$PROJECT_DIR/bin/nauty"

mkdir -p "$SRC_BASE" "$BIN_DIR"

if [ ! -d "$NAUTY_DIR" ]; then
    cd "$SRC_BASE"
    if [ ! -f "nauty${NAUTY_VER}.tar.gz" ]; then
        echo "[*] Pobieranie nauty${NAUTY_VER}.tar.gz..."
        curl -fsSLO "https://pallini.di.uniroma1.it/nauty${NAUTY_VER}.tar.gz" \
            || curl -fsSLO "https://users.cecs.anu.edu.au/~bdm/nauty/nauty${NAUTY_VER}.tar.gz"
    fi
    tar -xzf "nauty${NAUTY_VER}.tar.gz"
fi

cd "$NAUTY_DIR"
if [ ! -f "nauty.h" ]; then
    echo "[*] Konfiguracja nauty..."
    ./configure >/dev/null
fi

CFLAGS="-O3 -mpopcnt -march=native"
W1="-DMAXN=WORDSIZE -DWORDSIZE=32"

echo "[*] Kompilacja obiektów nauty..."
for f in nauty nautil nausparse naugraph schreier naurng gtnauty nautinv gtools traces naututil gutil1 gutil2 nautycliquer nauchromatic nauconnect; do
    gcc -c $CFLAGS "${f}.c" -o "${f}.o"
done

for f in gtools nauty nautil naugraph; do
    gcc -c $CFLAGS $W1 "${f}.c" -o "${f}W1.o"
done
cp gtoolsW1.o gtoolsW.o

NAUTYO="nauty.o nautil.o nausparse.o naugraph.o schreier.o naurng.o"
GTOOLSO="$NAUTYO gtnauty.o nautinv.o gtools.o"

echo "[*] Linkowanie narzędzi nauty do $BIN_DIR..."
gcc $CFLAGS $W1 -o "$BIN_DIR/geng" geng.c gtoolsW.o nautyW1.o nautilW1.o naugraphW1.o schreier.o naurng.o
gcc $CFLAGS -o "$BIN_DIR/shortg" shortg.c $GTOOLSO naututil.o traces.o
gcc $CFLAGS -o "$BIN_DIR/labelg" labelg.c naututil.o traces.o $GTOOLSO
gcc $CFLAGS -o "$BIN_DIR/pickg" testg.c gtools.o gtnauty.o gutil1.o gutil2.o nautinv.o nautycliquer.o nauchromatic.o nauconnect.o $NAUTYO
gcc $CFLAGS -o "$BIN_DIR/countg" testg.c gutil1.o gutil2.o nautycliquer.o nauchromatic.o nauconnect.o $GTOOLSO
gcc $CFLAGS -o "$BIN_DIR/listg" listg.c gtools.o nautil.o
gcc $CFLAGS -o "$BIN_DIR/showg" showg.c
gcc $CFLAGS -o "$BIN_DIR/copyg" copyg.c gtools.o
gcc $CFLAGS -o "$BIN_DIR/complg" complg.c $GTOOLSO

echo "[OK] Narzędzia nauty gotowe w $BIN_DIR"
ls -1 "$BIN_DIR"
