/*
 * game: lógica y dibujo del juego (port del slice de PS3 a PS1).
 *
 * Espacio de coordenadas: la lógica conserva el espacio original del port
 * PS3 (1280x720); gfx.cpp lo mapea a la pantalla de320x240.
 */
#pragma once

#include "platform.h"

enum ScreenState {
	SCREEN_MENU,
	SCREEN_OPTIONS,
	SCREEN_PLAY,
	SCREEN_LEVELUP,
	SCREEN_PAUSE,
	SCREEN_SHOP,
	SCREEN_END,
	SCREEN_SELECT,
	SCREEN_SELECT_WEAPON,
	SCREEN_SELECT_PET,
	SCREEN_SELECT_ZONE,
	SCREEN_SPLASH1,
	SCREEN_SPLASH2,
	SCREEN_CREDITS
};

void gameInit(void);
void gameUpdate(float dt, const PadHeld *pad);
void gameRender(void);
int gameWantsExit(void);

#ifdef GAME_DEBUG
/* Solo para el harness de PC: fuerza un estado para capturar pantallas. */
void gameDebug(int screen, int won, int gold);
int gameScreenState(void);
int gameKills(void);
int gameLevel(void);
void gameDebugFx(void); /* carga de prueba de la Fase 3b-5 (host) */
void gameDebugRun(const char *charKey, const char *weaponKey, int tier);
void gameDebugAddWeapon(const char *key, int tier); /* solo host: equips/fusiona */
int gameDebugWeaponCount(void);
int gameDebugWeaponTier(int slot);
void gameDebugGiveItem(const char *id);
void gameDebugBuyOffer(int i);
void gameDebugShopLock(int i);
int gameDebugShopOffer(int i);
int gameDebugShopOfferWeapon(int i);
int gameDebugShopPrice(int i);
void gameDebugReroll(void);
void gameDebugSetHp(float v);
int gameDebugEliteCount(void);
int gameDebugEliteAt(int i, int *wave, int *type, int *enemyId);
float gameDebugSpawnTestEnemy(int enemyId, int kind, float *dmgOut);
int gameDebugWave(void);
void gameDebugSetZone(int z);
int gameDebugHoles(void);
void gameDebugDropBox(int tier);
int gameDebugItemCount(const char *id);
void gameDebugStealOffer(int i);
int gameDebugStealsLeft(void);
int gameDebugPendingElites(void);
int gameDebugEliteKills(void);
int gameDebugEnemyKindCount(int kind);
int gameDebugStructureCount(void);
int gameDebugStructurePos(int i, float *x, float *y);
void gameDebugRespawnStructures(void);
void gameDebugPlayerHit(void);
void gameDebugEndWave(void);
int gameDebugGold(void);
int gameDebugClassBonus(const char *stat);
float gameDebugHp(void);
float gameDebugMaxHp(void);
#endif
