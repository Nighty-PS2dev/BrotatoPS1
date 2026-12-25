/*
 * assets: carga/descarga de texturas por escena ("streaming" de texturas).
 *
 * La PS1 tiene solo2 MB de RAM: en lugar de tener todos los gráficos
 * residentes, cada escena (menú / juego / shop) carga solo lo que necesita
 * en un arena de memoria y lo libera al cambiar de escena. Los datos vienen
 * comprimidos en LZP (dentro del .exe) y se descomprimen al entrar.
 *
 * Fase2: además de la escena base, el shop carga los íconos de los items
 * ofertados bajo demanda (4 ranuras) y la escena de juego carga los
 * sprites de TODOS los enemigos de la Crash Zone.
 */
#pragma once

#include "gfx.h"

enum AssetScene {
	SCENE_MENU = 0,
	SCENE_GAME,
	SCENE_SHOP,
	SCENE_SELECT,
	SCENE_WEAPONS,
	SCENE_PET,
	SCENE_SPLASH,
	SCENE_COUNT
};

#define MAX_ENEMY_SPRITES 128 /* el cargador para al llenar el arena (fallback: blob) */

typedef struct GameAssets {
	/* juego */
	TextureAsset potato, legs;
	TextureAsset enemy[MAX_ENEMY_SPRITES]; /* índice = EnemyDef */
	TextureAsset pistol, bullet[2];
	TextureAsset mat[11], matui;
	/* menú */
	TextureAsset titlebg, logo, keycross, keycircle;
	TextureAsset splash1, splash2; /* pantallas de arranque */
	/* shop */
	TextureAsset shopbg;
	TextureAsset arena;   /* suelo Crash Zone (tiles_1.png) */
	TextureAsset icon[4]; /* íconos de la oferta actual */
	/* armas equipadas */
	TextureAsset wspr[6]; /* sprite de mundo (lado max 24px) */
	TextureAsset wicon[6]; /* icono 32x32 para HUD */
	TextureAsset skin;    /* sprite del personaje elegido (su ícono) */
	TextureAsset cicon[80]; /* iconos de personaje (pantalla SELECT) */
	TextureAsset wsicon[128]; /* iconos de arma16x16 (selector de armas) */
	TextureAsset pticon[16];  /* iconos de mascota (Beast Master) */
	TextureAsset pet;        /* mascota activa en partida */
	/* estructuras (Fase 3b-5) */
	TextureAsset tree_str, turret_str, bot_str, wasp_str, mine_str, fruit_tex;
} GameAssets;

extern GameAssets gameAssets;

int assetsInit(void);
int assetsEnterScene(int scene); /* devuelve1 si la escena cambió (recarga hecha) */
/* Carga (o recarga) los íconos de shop (hasta4). ids = nombres COMPLETOS de asset. */
void assetsLoadIcons(const char *const *ids, int count);
/* Carga puntual de un asset en la arena de la escena actual (armas, etc). */
void assetsLoadNamed(const char *name, TextureAsset *tex);
void assetsShutdown(void);
/* Suelo de la escena GAME segun zona (se carga el primero, sin recargar). */
void assetsSetGameArena(const char *key);
void assetsCharPageBegin(void);
void assetsLoadSplash(int which);
void assetsLoadEnemies(void);
/* Diagnostico de cargas (overlay temporal): tamano/usado del arena y
 * ultimo fallo (0=ninguno, 1=no encontrado, 2=arena lleno, 3=incompleta). */
int assetsDiagArenaSize(void);
int assetsDiagArenaUsed(void);
int assetsDiagFailCode(void);
const char *assetsDiagFailName(void);
