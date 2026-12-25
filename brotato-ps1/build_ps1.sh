#!/bin/bash
# Build completo del port de PS1:
#   1. extrae y prepara los assets base-game desde BrotatoSC (repo del port PS3)
#   2. comprime todo en un archivo LZP (validando el round-trip)
#   3. compila el .exe de PS1 con PSn00bSDK
#
# Requisitos: python3 + Pillow, gcc, cmake >=3.21, PSn00bSDK precompilado.
set -e

SDK="${PSN00BSDK_HOME:-/home/user/tools/psn00bsdk/PSn00bSDK-0.24-Linux}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

if [ ! -f "$SDK/lib/libpsn00b/cmake/sdk.cmake" ]; then
	echo "error: PSn00bSDK no encontrado en $SDK (var PSN00BSDK_HOME)"
	exit 1
fi

export PATH="$SDK/bin:$PATH"
export PSN00BSDK_LIBS="$SDK/lib/libpsn00b"

echo "== [1/3] Preparando assets (BrotatoSC -> .bin) =="
rm -f build/assets_raw/*.bin && python3 tools/prepare_assets.py

echo "== [2/3] Comprimiendo a LZP (base + armas, max255 c/u) =="
mkdir -p build
cc -O2 -Wall -o build/pack_assets tools/pack_assets.c \
	tools/lzp/compress.c tools/lzp/crc.c tools/lzp/lzp.c tools/lzp/bit.c \
	-Itools/lzp
./build/pack_assets build/assets_raw build/assets.lzp verify --skip wp,wi,ci,ws,pt,enemy
./build/pack_assets build/assets_raw build/weapons.lzp verify --only wp,wi
./build/pack_assets build/assets_raw build/extra.lzp verify --only ws,pt,enemy
./build/pack_assets build/assets_raw build/chars.lzp verify --only ci
python3 tools/pack_music.py

echo "== [3/3] Compilando brotato_ps1.exe =="
cmake -S . -B build/ps1 -G "Unix Makefiles" \
	-DCMAKE_BUILD_TYPE=Release \
	-DASSETS_LZP="$SCRIPT_DIR/build/assets.lzp" \
	-DWEAPONS_LZP="$SCRIPT_DIR/build/weapons.lzp" \
	-DEXTRA_LZP="$SCRIPT_DIR/build/extra.lzp" \
	-DCHARS_LZP="$SCRIPT_DIR/build/chars.lzp" \
	-DMUSIC_PACK="$SCRIPT_DIR/build/music_pack.bin" \
	-DARENA_BIN="$SCRIPT_DIR/build/assets_raw/arena.bin" \
	-DCMAKE_TOOLCHAIN_FILE="$PSN00BSDK_LIBS/cmake/sdk.cmake" \
	-DPSN00BSDK_TARGET=mipsel-none-elf
cmake --build build/ps1 -j"$(nproc)"

echo ""
echo "Listo: build/ps1/brotato_ps1.exe"
ls -la build/ps1/brotato_ps1.exe
