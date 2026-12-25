/*
 * host_main: harness de PC para probar el juego sin consola.
 *
 * Uso: brotato_host <escenario>
 *
 * Escenarios (con presses de botones programados y capturas de pantalla):
 *   menu      - menú principal
 *   options   - pantalla de opciones
 *   game      - en plena oleada1 (con enemigos)
 *   pause     - pausa durante la oleada
 *   levelup   - pantalla de subida de nivel
 *   shop      - shop entre oleadas (con oro)
 *   end       - pantalla de victoria
 *   endlose   - pantalla de derrota
 *
 * Las capturas salen como PPM en out/<escenario>_<frame>.ppm.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "gfx.h"
#include "assets.h"
#include "stats.h"
#include "data_gen.h"
#include <math.h>

void hostSetPad(const PadHeld *pad);

enum {
	BTN_CROSS = 1 << 0,
	BTN_CIRCLE = 1 << 1,
	BTN_START = 1 << 2,
	BTN_UP = 1 << 3,
	BTN_DOWN = 1 << 4,
	BTN_LEFT = 1 << 5,
	BTN_RIGHT = 1 << 6
};

struct Press {
	int frame;
	unsigned mask;
	int length;
	int stickX, stickY; /* ejes del stick izquierdo (-127..127) */
};

struct Capture {
	int frame;
};

struct DebugOp {
	int frame;
	int screen, won, gold;
};

struct Scenario {
	const char *name;
	Press presses[12];
	int pressCount;
	Capture captures[8];
	int captureCount;
	DebugOp debug;
};

static const Scenario SCENARIOS[] = {
	{ "menu",     { { -1, 0, 0 } }, 0, { { 30 } }, 1, { -1, 0, 0, 0 } },
	{ "select",   { { 10, BTN_CROSS, 4 } }, 1, { { 40 } }, 1, { -1, 0, 0, 0 } },
	{ "cont",     { { 10, BTN_CROSS, 4 } }, 1, { { 60 } }, 1, { -1, 0, 0, 0 } },
	{ "wpselect", { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 } }, 2, { { 40 } }, 1, { -1, 0, 0, 0 } },
	{ "petsel",   { { 10, BTN_CROSS, 4 }, { 16, BTN_RIGHT, 1 }, { 18, BTN_RIGHT, 1 }, { 20, BTN_RIGHT, 1 }, { 22, BTN_RIGHT, 1 }, { 24, BTN_RIGHT, 1 }, { 26, BTN_RIGHT, 1 }, { 28, BTN_CROSS, 4 } }, 8, { { 45 } }, 1, { -1, 0, 0, 0 } },
	{ "zone2",    { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 26, BTN_RIGHT, 1 }, { 28, BTN_CROSS, 4 } }, 5, { { 200 } }, 1, { -1, 0, 0, 0 } },
	{ "beastgame",{ { 10, BTN_CROSS, 4 }, { 16, BTN_RIGHT, 1 }, { 18, BTN_RIGHT, 1 }, { 20, BTN_RIGHT, 1 }, { 22, BTN_RIGHT, 1 }, { 24, BTN_RIGHT, 1 }, { 26, BTN_RIGHT, 1 }, { 28, BTN_CROSS, 4 }, { 33, BTN_CROSS, 4 } }, 9, { { 220 } }, 1, { -1, 0, 0, 0 } },
	{ "border",   { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 }, { 32, BTN_RIGHT, 900 } }, 5, { { 890 } }, 1, { -1, 0, 0, 0 } },
	{ "options",  { { 10, BTN_DOWN, 4 }, { 16, BTN_CROSS, 4 } }, 2, { { 60 } }, 1, { -1, 0, 0, 0 } },
	{ "game",     { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 } }, 4, { { 250 }, { 450 } }, 2, { -1, 0, 0, 0 } },
	{ "pause",    { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 }, { 300, BTN_START, 4 } }, 5, { { 330 } }, 1, { -1, 0, 0, 0 } },
	{ "levelup",  { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 } }, 4, { { 90 } }, 1, { 60, SCREEN_LEVELUP, 0, -1 } },
	{ "shop",     { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 } }, 4, { { 1300 } }, 1, { 1250, SCREEN_SHOP, 0, 45 } },
	{ "shop2",    { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 }, { 1260, BTN_CROSS, 4 }, { 1270, BTN_DOWN, 4 }, { 1280, BTN_DOWN, 4 }, { 1290, BTN_CROSS, 4 } }, 8, { { 1310 }, { 1450 } }, 2, { 1250, SCREEN_SHOP, 0, 45 } },
	{ "end",      { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 } }, 4, { { 90 } }, 1, { 60, SCREEN_END, 1, -1 } },
	{ "endlose",  { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 } }, 4, { { 170 }, { 340 } }, 2, { 60, SCREEN_END, 0, -1 } },
	{ "splash1",  { { -1, 0, 0 } }, 0, { { 90 } }, 1, { 60, SCREEN_SPLASH1, 0, -1 } },
	{ "splash2",  { { -1, 0, 0 } }, 0, { { 90 } }, 1, { 60, SCREEN_SPLASH2, 0, -1 } },
	{ "hud",      { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 } }, 4, { { 34 } }, 1, { -1, 0, 0, 0 } },
	{ "stickmenu", { { 10, 0, 30, 0, 127 } }, 1, { { 45 } }, 1, { -1, 0, 0, 0 } },
	{ "stick",    { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 }, { 34, 0, 150, 110, 60 } }, 5, { { 240 } }, 1, { -1, 0, 0, 0 } },
	{ "fx3b5",    { { 10, BTN_CROSS, 4 }, { 16, BTN_CROSS, 4 }, { 22, BTN_CROSS, 4 }, { 28, BTN_CROSS, 4 } }, 4, { { 300 }, { 620 } }, 2, { -1, 0, 0, 0 } },
	{ "credits",  { { 10, BTN_DOWN, 4 }, { 16, BTN_DOWN, 4 }, { 22, BTN_CROSS, 4 } }, 3, { { 40 } }, 1, { -1, 0, 0, 0 } },
};

static void applyPad(PadHeld *pad, unsigned mask, int stickX, int stickY)
{
	memset(pad, 0, sizeof(*pad));
	pad->cross = (mask & BTN_CROSS) ? 1 : 0;
	pad->circle = (mask & BTN_CIRCLE) ? 1 : 0;
	pad->start = (mask & BTN_START) ? 1 : 0;
	pad->up = (mask & BTN_UP) ? 1 : 0;
	pad->down = (mask & BTN_DOWN) ? 1 : 0;
	pad->left = (mask & BTN_LEFT) ? 1 : 0;
	pad->right = (mask & BTN_RIGHT) ? 1 : 0;
	pad->stickX = (int8_t)stickX;
	pad->stickY = (int8_t)stickY;
}

static void dumpPpm(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		fprintf(stderr, "no se pudo escribir %s\n", path);
		return;
	}
	fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
	for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
		uint16_t c = g_fb[i];
		uint8_t rgb[3];
		rgb[0] = (uint8_t)(((c & 31) << 3) | ((c & 31) >> 2));
		rgb[1] = (uint8_t)((((c >> 5) & 31) << 3) | (((c >> 5) & 31) >> 2));
		rgb[2] = (uint8_t)((((c >> 10) & 31) << 3) | (((c >> 10) & 31) >> 2));
		fwrite(rgb, 1, 3, f);
	}
	fclose(f);
	printf("captura: %s\n", path);
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr, "uso: brotato_host <escenario>\n");
		fprintf(stderr, "escenarios: menu options game pause levelup shop end endlose\n");
		return 1;
	}
	const Scenario *sc = NULL;
	for (size_t i = 0; i < sizeof(SCENARIOS) / sizeof(Scenario); i++) {
		if (strcmp(argv[1], SCENARIOS[i].name) == 0) {
			sc = &SCENARIOS[i];
			break;
		}
	}
	if (!sc) {
		/* dyntest: sets de armas + efectos dinamicos (multitasker/king) */
		if (strcmp(argv[1], "dyntest") == 0) {
			platformInit();
			assetsInit();
			gameInit();
			gameDebugRun("multitasker", "pistol", 1);
			printf("[dyn] multi 1pistol: pctdmg=%.0f range=%.0f armor=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_RANGE], g_statAccum[ST_ARMOR]);
			gameDebugAddWeapon("pistol", 1);
			printf("[dyn] multi fusion2: pctdmg=%.0f range=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_RANGE]);
			gameDebugAddWeapon("revolver", 1);
			printf("[dyn] multi +revolver: pctdmg=%.0f range=%.0f armor=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_RANGE], g_statAccum[ST_ARMOR]);
			gameDebugAddWeapon("excalibur", 4);
			printf("[dyn] multi +excalibur4: pctdmg=%.0f range=%.0f armor=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_RANGE], g_statAccum[ST_ARMOR]);
			gameDebugRun("king", "pistol", 1);
			printf("[dyn] king 1pistol: pctdmg=%.0f atkspd=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_ATTACK_SPEED]);
			gameDebugAddWeapon("revolver", 1);
			printf("[dyn] king +revolver: pctdmg=%.0f atkspd=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_ATTACK_SPEED]);
			gameDebugAddWeapon("pistol", 1);
			printf("[dyn] king fusion pistol2: pctdmg=%.0f atkspd=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_ATTACK_SPEED]);
			gameDebugAddWeapon("excalibur", 4);
			printf("[dyn] king +excalibur4: pctdmg=%.0f atkspd=%.0f\n",
			       g_statAccum[ST_PCT_DAMAGE], g_statAccum[ST_ATTACK_SPEED]);
			platformShutdown();
			return 0;
		}
		/* shoptest: destroy_weapons, hp_shop, anvil y lock */
		if (strcmp(argv[1], "shoptest") == 0) {
			platformInit();
			assetsInit();
			gameInit();
			/* arms_dealer: destroy_weapons al entrar a la tienda */
			gameDebugRun("arms_dealer", "pistol", 1);
			printf("[shop] arms slots_antes=%d destroy=%.0f\n",
			       gameDebugWeaponCount(), g_statAccum[ST_DESTROY_WEAPONS]);
			gameDebugEndWave();
			printf("[shop] arms slots_despues=%d screen=%d\n",
			       gameDebugWeaponCount(), gameScreenState());
			/* demon: moneda HP */
			gameDebugRun("demon", "pistol", 1);
			printf("[shop] demon hp_shop=%.0f maxhp=%.0f\n",
			       g_statAccum[ST_HP_SHOP], gameDebugMaxHp());
			gameDebugEndWave();
			gameDebug(SCREEN_SHOP, 0, 9999);
			{
				int oi = -1;
				for (int i = 0; i < 4; ++i)
					if (gameDebugShopOfferWeapon(i) && gameDebugShopPrice(i) > 0) { oi = i; break; }
				if (oi < 0) oi = 0;
				int price = gameDebugShopPrice(oi);
				int priceHp = (price + 19) / 20;
				float before = gameDebugMaxHp();
				int goldBefore = gameDebugGold();
				gameDebugBuyOffer(oi);
				printf("[shop] demon buy arma%d precio=%d (%d HP) maxhp %.0f->%.0f gold %d->%d\n",
				       oi, price, priceHp, before, gameDebugMaxHp(),
				       goldBefore, gameDebugGold());
			}
			/* anvil: sube el arma; sin armas: +2 armor */
			gameDebugRun("multitasker", "pistol", 1);
			gameDebugGiveItem("anvil");
			printf("[shop] anvil tier_antes=%d\n", gameDebugWeaponTier(0));
			gameDebugEndWave();
			printf("[shop] anvil tier_despues=%d\n", gameDebugWeaponTier(0));
			gameDebugRun("beast_master", "pistol", 1);
			{
				float armorBefore = g_statAccum[ST_ARMOR];
				gameDebugGiveItem("anvil");
				gameDebugEndWave();
				printf("[shop] anvil sin armas: armor %.0f->%.0f\n",
				       armorBefore, g_statAccum[ST_ARMOR]);
			}
			/* lock: persiste tras reroll */
			gameDebugRun("multitasker", "pistol", 1);
			gameDebugEndWave();
			gameDebug(SCREEN_SHOP, 0, 9999);
			{
				int o1 = gameDebugShopOffer(1);
				gameDebugShopLock(1);
				gameDebugReroll();
				int o1b = gameDebugShopOffer(1);
				gameDebugReroll();
				int o1c = gameDebugShopOffer(1);
				printf("[shop] lock: oferta1 %d -> %d -> %d (debe ser igual)\n", o1, o1b, o1c);
			}
			platformShutdown();
			return 0;
		}
		/* lot3test: elites/hordas, escala boss/curse, cajas, steals, holes, grupo */
		if (strcmp(argv[1], "lot3test") == 0) {
			platformInit();
			assetsInit();
			gameInit();
			PadHeld pad;
			memset(&pad, 0, sizeof(pad));
			/* Avanza una oleada: fin de oleada -> tienda -> CIRCLE suelta
			 * (flanco) y pulsa -> oleada siguiente. */
			auto advanceOneWave = [&]() {
				gameDebugEndWave();
				pad.circle = 0;
				gameUpdate(1.0f / 60.0f, &pad); gameRender();
				pad.circle = 1;
				for (int f = 0; f < 3; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
				pad.circle = 0;
				gameUpdate(1.0f / 60.0f, &pad); gameRender();
			};
			/* 1) planificación de elites: batch base 10 (1 elite, 11-12) */
			gameDebugRun("well_rounded", "pistol", 1);
			int n = gameDebugEliteCount();
			printf("[lot3] schedule n=%d\n", n);
			for (int i = 0; i < n; ++i) {
				int w = 0, t = 0, eid = -1;
				gameDebugEliteAt(i, &w, &t, &eid);
				printf("[lot3]  sched wave=%d type=%d enemy=%d\n", w, t, eid);
			}
			gameDebugRun("jack", "pistol", 1);
			int hordes = 0;
			for (int i = 0; i < gameDebugEliteCount(); ++i) {
				int t = 0;
				gameDebugEliteAt(i, NULL, &t, NULL);
				if (t == 2) ++hordes;
			}
			printf("[lot3] jack hordas=%d (esperado 0)\n", hordes);
			/* veteran (more_horde): hordas extra en 9/10 y 11..19 */
			gameDebugRun("veteran", "pistol", 1);
			hordes = 0;
			for (int i = 0; i < gameDebugEliteCount(); ++i) {
				int tt = 0, ww = 0;
				gameDebugEliteAt(i, &ww, &tt, NULL);
				if (tt == 2) { ++hordes; printf("[lot3]  veteran horde wave=%d\n", ww); }
			}
			printf("[lot3] veteran hordas=%d more_horde=%.0f\n", hordes, g_statAccum[ST_MORE_HORDE]);
			/* 2) escala de boss (boss.gd) en oleadas 1 y 10 */
			gameDebugRun("well_rounded", "pistol", 1);
			float dmgN = 0.0f, dmgB = 0.0f;
			float hpN = gameDebugSpawnTestEnemy(kGenFindEnemy("baby_alien"), 0, &dmgN);
			float hpB = gameDebugSpawnTestEnemy(kGenFindEnemy("baby_alien"), 2, &dmgB);
			printf("[lot3] boss w%d: hp %.2f->%.2f (x0.5) dmg %.2f->%.2f\n", gameDebugWave(), hpN, hpB, dmgN, dmgB);
			while (gameDebugWave() < 10) advanceOneWave();
			hpN = gameDebugSpawnTestEnemy(kGenFindEnemy("baby_alien"), 0, &dmgN);
			hpB = gameDebugSpawnTestEnemy(kGenFindEnemy("baby_alien"), 2, &dmgB);
			printf("[lot3] boss w%d: hp %.2f->%.2f (x0.75) dmg %.2f->%.2f (x0.75)\n", gameDebugWave(), hpN, hpB, dmgN, dmgB);
			/* curse + endless: a oleada 25 la curse amplifica el factor endless */
			gameDebugRun("well_rounded", "pistol", 1);
			float hpSin = 0.0f, hpCon = 0.0f;
			while (gameDebugWave() < 25) advanceOneWave();
			hpSin = gameDebugSpawnTestEnemy(kGenFindEnemy("baby_alien"), 0, NULL);
			gameDebugGiveItem("krakens_eye"); /* curse +15 */
			hpCon = gameDebugSpawnTestEnemy(kGenFindEnemy("baby_alien"), 0, NULL);
			printf("[lot3] endless w%d: hp sin curse=%.2f con curse15=%.2f (esperado mayor) curse=%.0f\n",
			       gameDebugWave(), hpSin, hpCon, g_statAccum[ST_CURSE]);
			/* 2b) la elite programada aparece en su oleada (jack: siempre ELITE) */
			gameDebugRun("jack", "pistol", 1);
			int eliteWave = -1;
			for (int i = 0; i < gameDebugEliteCount(); ++i) {
				int tw = 0, tt = 0;
				gameDebugEliteAt(i, &tw, &tt, NULL);
				if (tt == 1) eliteWave = tw;
			}
			while (gameDebugWave() < eliteWave) advanceOneWave();
			for (int f = 0; f < 150; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			printf("[lot3] elite en oleada %d: kind1=%d (esperado >=1)\n", eliteWave, gameDebugEnemyKindCount(1));
			/* 3) caja de botín: recogerla otorga un item */
			gameDebugRun("well_rounded", "pistol", 1);
			int tot0 = 0;
			for (int i = 0; i < kGenItemCount; ++i) tot0 += gameDebugItemCount(kGenItems[i].id);
			gameDebugDropBox(2);
			for (int f = 0; f < 180; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			int tot1 = 0;
			for (int i = 0; i < kGenItemCount; ++i) tot1 += gameDebugItemCount(kGenItems[i].id);
			printf("[lot3] caja: items %d -> %d (esperado +1)\n", tot0, tot1);
			/* survivor: las cajas dan armas */
			gameDebugRun("survivor", "pistol", 1);
			int w0 = gameDebugWeaponCount();
			gameDebugDropBox(4);
			for (int f = 0; f < 180; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			printf("[lot3] caja survivor: armas %d -> %d (esperado +1) crate_weapon=%.0f\n",
			       w0, gameDebugWeaponCount(), g_statAccum[ST_CRATE_GIVE_WEAPON]);
			/* 4) steals (gangster): compra gratis en la tienda */
			gameDebugRun("gangster", "pistol", 1);
			printf("[lot3] gangster steals=%.0f stronger=%.0f\n",
			       g_statAccum[ST_ITEM_STEALS], g_statAccum[ST_STRONGER_ELITES_ON_KILL]);
			gameDebugEndWave();
			int gold0 = gameDebugGold();
			int st0 = gameDebugStealsLeft();
			int totS0 = gameDebugWeaponCount();
			for (int i = 0; i < kGenItemCount; ++i) totS0 += gameDebugItemCount(kGenItems[i].id);
			gameDebugStealOffer(0);
			int totS1 = gameDebugWeaponCount();
			for (int i = 0; i < kGenItemCount; ++i) totS1 += gameDebugItemCount(kGenItems[i].id);
			printf("[lot3] steal: steals %d->%d oro %d->%d objetos %d->%d (esperado +1) pendingElites=%d\n",
			       st0, gameDebugStealsLeft(), gold0, gameDebugGold(), totS0, totS1, gameDebugPendingElites());
			/* 5) agujeros: jungla, oleada 5 con spawn_holes */
			gameDebugRun("well_rounded", "pistol", 1);
			gameDebugSetZone(2);
			int holesWave = -1;
			while (gameDebugWave() < 20 && holesWave < 0) {
				advanceOneWave();
				if (gameDebugHoles() > 0) holesWave = gameDebugWave();
			}
			printf("[lot3] holes jungla: %d en oleada %d (esperado 10)\n", gameDebugHoles(), holesWave);
			/* 6) group_structures (engineer): estructuras agrupadas */
			gameDebugRun("engineer", "pistol", 1);
			gameDebugGiveItem("garden");
			gameDebugGiveItem("garden");
			gameDebugGiveItem("garden");
			gameDebugRespawnStructures();
			float maxd = 0.0f;
			int sc = gameDebugStructureCount();
			for (int i = 0; i < sc; ++i) {
				float xi = 0, yi = 0;
				gameDebugStructurePos(i, &xi, &yi);
				for (int j = i + 1; j < sc; ++j) {
					float xj = 0, yj = 0;
					gameDebugStructurePos(j, &xj, &yj);
					float dx = xi - xj, dy = yi - yj;
					float d = dx * dx + dy * dy;
					if (d > maxd) maxd = d;
				}
			}
			printf("[lot3] engineer: group=%.0f estructuras=%d maxDist=%.0f (esperado <=1200)\n",
			       g_statAccum[ST_GROUP_STRUCTURES], sc, maxd > 0 ? sqrtf(maxd) : 0.0f);
			platformShutdown();
			return 0;
		}
		/* temptest: temp stats (movimiento, intervalo, %oro, bajo HP, on-hit) */
		if (strcmp(argv[1], "temptest") == 0) {
			platformInit();
			assetsInit();
			gameInit();
			PadHeld pad;
			memset(&pad, 0, sizeof(pad));
			gameDebugRun("multitasker", "pistol", 1);
			gameDebugGiveItem("barricade");
			for (int f = 0; f < 30; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			printf("[temp] barricade idle armor=%.0f (esperado 8)\n", g_statAccum[ST_ARMOR]);
			pad.up = 1;
			for (int f = 0; f < 30; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			printf("[temp] barricade moving armor=%.0f (esperado 0)\n", g_statAccum[ST_ARMOR]);
			pad.up = 0;
			for (int f = 0; f < 30; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			printf("[temp] barricade idle2 armor=%.0f (esperado 8)\n", g_statAccum[ST_ARMOR]);
			gameDebugRun("multitasker", "pistol", 1);
			gameDebugGiveItem("medikit");
			gameDebugSetHp(999.0f);
			float r0 = g_statAccum[ST_HP_REGEN];
			for (int f = 0; f < 240; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			printf("[temp] medikit 4s regen=%.0f (base %.0f)\n", g_statAccum[ST_HP_REGEN], r0);
			for (int f = 0; f < 120; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
			printf("[temp] medikit 6s regen=%.0f (esperado base+2)\n", g_statAccum[ST_HP_REGEN]);
			gameDebugRun("streamer", "pistol", 1);
			{
				int g0 = gameDebugGold();
				for (int f = 0; f < 330; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
				printf("[temp] streamer gold %d -> %d en 5.5s quieto (esperado >= +5)\n", g0, gameDebugGold());
			}
			gameDebugRun("golem", "pistol", 1);
			{
				float a0 = g_statAccum[ST_ATTACK_SPEED];
				gameDebugSetHp(5.0f);
				for (int f = 0; f < 30; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
				printf("[temp] golem atkspd %.0f -> %.0f (esperado +40)\n", a0, g_statAccum[ST_ATTACK_SPEED]);
				gameDebugSetHp(999.0f);
				for (int f = 0; f < 30; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
				printf("[temp] golem curado atkspd=%.0f (esperado %.0f)\n", g_statAccum[ST_ATTACK_SPEED], a0);
			}
			gameDebugRun("multitasker", "pistol", 1);
			gameDebugGiveItem("triangle_of_power");
			{
				float p0 = g_statAccum[ST_PCT_DAMAGE];
				gameDebugPlayerHit(); gameDebugPlayerHit(); gameDebugPlayerHit();
				for (int f = 0; f < 15; ++f) { gameUpdate(1.0f / 60.0f, &pad); gameRender(); }
				printf("[temp] triangle pctdmg %.0f -> %.0f (esperado -6)\n", p0, g_statAccum[ST_PCT_DAMAGE]);
			}
			platformShutdown();
			return 0;
		}
		/* passive <personaje> <arma> <tier> <modo> <frames> */
		if (strcmp(argv[1], "passive") == 0 && argc >= 7) {
			const char *mode = argv[5];
			int frames = atoi(argv[6]);
			platformInit();
			assetsInit();
			gameInit();
			gameDebugRun(argv[2], argv[3], atoi(argv[4]));
			PadHeld pad;
			memset(&pad, 0, sizeof(pad));
			for (int f = 0; f < frames; f++) {
				gameUpdate(1.0f / 60.0f, &pad);
				gameRender();
			}
			if (strcmp(mode, "shop") == 0) gameDebug(SCREEN_SHOP, 0, 200);
			else if (strcmp(mode, "levelup") == 0) gameDebug(SCREEN_LEVELUP, 0, -1);
			else if (strcmp(mode, "endwave") == 0) gameDebugEndWave();
			for (int f = 0; f < 5; f++) {
				gameUpdate(1.0f / 60.0f, &pad);
				gameRender();
			}
			char path[256];
			snprintf(path, sizeof(path), "out/passive_%s_%s.ppm", argv[2], mode);
			dumpPpm(path);
			printf("[dbg] char=%s screen=%d gold=%d hp=%.0f/%.0f\n",
			       argv[2], gameScreenState(), gameDebugGold(),
			       gameDebugHp(), gameDebugMaxHp());
			printf("[dbg] classbonus atkspd=%d damage=%d pctdmg=%d crit=%d range=%d\n",
			       gameDebugClassBonus("attack_speed_mod"),
			       gameDebugClassBonus("damage"),
			       gameDebugClassBonus("stat_percent_damage"),
			       gameDebugClassBonus("crit_damage"),
			       gameDebugClassBonus("max_range"));
			printf("[dbg] NO_RANGED=%.0f NO_MELEE=%.0f NO_HEAL=%.0f DIE1=%.0f "
			       "SLOTS=%.0f SLOTUP=%.0f WPRICE=%.0f PACIFIST=%.0f "
			       "ENEMY_HP=%.0f ENEMY_DMG=%.0f MATERIALS=%.0f GOLD1=%.0f\n",
			       g_statAccum[ST_NO_RANGED], g_statAccum[ST_NO_MELEE],
			       g_statAccum[ST_NO_HEAL], g_statAccum[ST_DIE_IN_ONE_HIT],
			       g_statAccum[ST_WEAPON_SLOT], g_statAccum[ST_WEAPON_SLOT_UPGRADES],
			       g_statAccum[ST_WEAPONS_PRICE], g_statAccum[ST_PACIFIST],
			       g_statAccum[ST_ENEMY_HEALTH], g_statAccum[ST_ENEMY_DAMAGE],
			       g_statAccum[ST_MATERIALS], g_statAccum[ST_GOLD_ONCE]);
			platformShutdown();
			return 0;
		}
		fprintf(stderr, "escenario desconocido: %s\n", argv[1]);
		return 1;
	}

	platformInit();
	assetsInit();
	gameInit();

	int maxFrame = 0;
	for (int i = 0; i < sc->captureCount; i++)
		if (sc->captures[i].frame > maxFrame) maxFrame = sc->captures[i].frame;
	if (sc->debug.frame > maxFrame) maxFrame = sc->debug.frame;
	maxFrame += 5;

	int fxDone = 0;
	for (int frame = 0; frame <= maxFrame; frame++) {
		if (sc->debug.frame >= 0 && frame == sc->debug.frame)
			gameDebug(sc->debug.screen, sc->debug.won, sc->debug.gold);
		if (!fxDone && strcmp(sc->name, "fx3b5") == 0 &&
		    gameScreenState() == SCREEN_PLAY) {
			gameDebugFx();
			fxDone = 1;
		}

		unsigned mask = 0;
		int stickX = 0, stickY = 0;
		for (int i = 0; i < sc->pressCount; i++) {
			const Press &p = sc->presses[i];
			if (frame >= p.frame && frame < p.frame + p.length) {
				mask |= p.mask;
				stickX = p.stickX;
				stickY = p.stickY;
			}
		}
		PadHeld pad;
		applyPad(&pad, mask, stickX, stickY);
		hostSetPad(&pad);

		gameUpdate(1.0f / 60.0f, &pad);
		gameRender();

		for (int i = 0; i < sc->captureCount; i++) {
			if (sc->captures[i].frame == frame) {
				char path[256];
				snprintf(path, sizeof(path), "out/%s_%04d.ppm", sc->name, frame);
				printf("[dbg] frame=%d screen=%d kills=%d level=%d\n",
					frame, gameScreenState(), gameKills(), gameLevel());
				dumpPpm(path);
			}
		}
	}

	platformShutdown();
	return 0;
}
