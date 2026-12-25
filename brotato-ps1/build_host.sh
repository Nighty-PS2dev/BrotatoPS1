#!/bin/bash
# Build del harness de PC (para verificar lógica y pantallas sin consola).
set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

mkdir -p build out

g++ -O2 -Wall -DGAME_DEBUG -Isrc -o build/brotato_host \
	src/gfx.cpp src/assets.cpp src/game.cpp src/data_gen.cpp src/stats.cpp \
	src/waves.cpp src/platform_host.cpp src/host_main.cpp \
	-lm

echo "OK: build/brotato_host"
echo "Uso: BROTATO_ASSETS=\$PWD/build/assets_raw ./build/brotato_host <escenario>"
