# PSn00bSDK - build del port de Brotato para PS1.
# Configurar con el toolchain del SDK (ver build_ps1.sh).

cmake_minimum_required(VERSION 3.21)

project(
	brotato_ps1
	LANGUAGES    C CXX ASM
	VERSION      1.0.0
	DESCRIPTION  "Brotato PS1 - port del slice base-game"
)

if(NOT DEFINED ASSETS_LZP)
	message(FATAL_ERROR "Pasar -DASSETS_LZP=/ruta/a/assets.lzp (ver build_ps1.sh)")
endif()

psn00bsdk_add_executable(brotato_ps1 GPREL
	tools/lzp/lzp.c
	tools/lzp/compress.c
	tools/lzp/bit.c
	tools/lzp/crc.c
	src/gfx.cpp
	src/assets.cpp
	src/game.cpp
	src/data_gen.cpp
	src/stats.cpp
	src/waves.cpp
	src/mymath.cpp
	src/platform_ps1.cpp
)

target_include_directories(brotato_ps1 PRIVATE src)

# Archivos LZP con los gráficos comprimidos, embebidos en el .exe.
# (El formato LZP del SDK admite max255 archivos: base + armas en dos archivos.)
psn00bsdk_target_incbin(brotato_ps1 PRIVATE assets_lzp ${ASSETS_LZP})
if(DEFINED WEAPONS_LZP)
	psn00bsdk_target_incbin(brotato_ps1 PRIVATE weapons_lzp ${WEAPONS_LZP})
	target_compile_definitions(brotato_ps1 PRIVATE HAS_WEAPONS_LZP=1)
endif()
if(DEFINED EXTRA_LZP)
	psn00bsdk_target_incbin(brotato_ps1 PRIVATE extra_lzp ${EXTRA_LZP})
	target_compile_definitions(brotato_ps1 PRIVATE HAS_EXTRA_LZP=1)
endif()
if(DEFINED CHARS_LZP)
	psn00bsdk_target_incbin(brotato_ps1 PRIVATE chars_lzp ${CHARS_LZP})
	target_compile_definitions(brotato_ps1 PRIVATE HAS_CHARS_LZP=1)
endif()
if(DEFINED ARENA_BIN)
	# Textura de suelo (98 KB) en crudo: sin descompresion LZP en MIPS.
	psn00bsdk_target_incbin(brotato_ps1 PRIVATE arena_raw ${ARENA_BIN})
	target_compile_definitions(brotato_ps1 PRIVATE HAS_ARENA_RAW=1)
endif()
if(DEFINED MUSIC_PACK)
	psn00bsdk_target_incbin(brotato_ps1 PRIVATE music_pack ${MUSIC_PACK})
	target_compile_definitions(brotato_ps1 PRIVATE HAS_MUSIC_PACK=1)
endif()

install(FILES ${PROJECT_BINARY_DIR}/brotato_ps1.exe TYPE BIN)
