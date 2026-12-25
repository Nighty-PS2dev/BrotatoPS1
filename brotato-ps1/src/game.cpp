#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "data_gen.h"
#include "gfx.h"
#include "stats.h"
#include "waves.h"

/* Recortes para PS1: límites de entidades mucho menores que en PS3
 * (100 enemigos /80 balas) para caber en33 MHz y2 MB de RAM. */
#define MAX_ENEMIES 40
#define MAX_BULLETS 32
#define MAX_PICKUPS 40

enum { TEX_NONE = 0 };

struct Enemy {
	int active;
	int kind; /* 0 normal, 1 elite, 2 jefe (lote 3) */
	int enemyId; /* índice en kGenEnemies */
	float x, y, hp, maxHp, speed, damage, goldValue;
	int armor;
	float radius, size;
	int shooting;
	float shootCd, shootT;
	/* Fase 3b-5: quemado y destello de impacto */
	float burnDps, burnTime, flashT;
};

struct Bullet {
	int active;
	int hits;     /* piercing: golpes restantes (mín1) */
	int lastHit;  /* enemigo ya golpeado: evita doble hit al atravesar */
	float x, y, vx, vy, damage;
	/* Fase 3b-5 */
	float burnDps, burnDur;
	int burnChance, isCrit, elem, bounce, hitCount;
	float explodeR; /* radio de explosion al impactar (0 = ninguna) */
	int lifesteal;  /* % lifesteal extra del arma (class bonus) */
};

struct EnemyBullet {
	int active;
	float x, y, vx, vy, damage;
};

struct Pickup {
	int active;
	int type; /* 0 = material/oro, 1 = fruta (cura) */
	float x, y;
	int value;
};

static int running = 1;
static Enemy enemies[MAX_ENEMIES];
static Bullet bullets[MAX_BULLETS];
static Pickup pickups[MAX_PICKUPS];

/* Fase 3b-5: explosiones, charcos de fuego y estructuras */
#define MAX_EXPLOSION_FX 16
#define MAX_PUDDLES 12
#define MAX_STRUCTURES 16
struct ExplosionFx { int active; float x, y, radius, t; };
struct Puddle { int active; float x, y, radius, t, dps; };
enum StructureType {
	STR_TURRET, STR_TREE_TURRET, STR_BOT, STR_WASP, STR_TREE,
	STR_MINE, STR_TURRET_FLAME, STR_TURRET_HEAL, STR_TURRET_LASER, STR_TURRET_ROCKET
};
struct Structure {
	int active;
	int type;
	float x, y, cooldown, fruitT, hp, angle;
};
static ExplosionFx explosionFx[MAX_EXPLOSION_FX];
static Puddle puddles[MAX_PUDDLES];
static Structure structures[MAX_STRUCTURES];
static float slowT = 0.0f;        /* time_shift_on_hit */
static float healBuffT = 0.0f;    /* fruta con curacion en el tiempo */
static float healBuffDps = 0.0f;
static float auraT = 0.0f;        /* knockback_aura */
static float bellCd = 0.0f;       /* explode_when_below_hp */
static float mineTimer = 0.0f;    /* spawn periodico de landmines */
static int g_explosionDepth = 0;
static ScreenState screen = SCREEN_MENU;
static int menuSelection = 0;
static int splashT = 0;   /* frames en la splash actual (150 por splash) */
static int endT = 0;      /* frames en la pantalla de fin */
static int optMusic = 1;  /* AJUSTES: musica on/off */
static int optShake = 1;  /* AJUSTES: screen shake on/off */
static int optSel = 0;    /* fila elegida en AJUSTES */
static int shakeT = 0;    /* frames de shake restantes */
static int upgradeSelection = 0;
static int previousCross = 0;
static int previousCircle = 0;
static int previousStart = 0;
static int previousSelect = 0;
static int previousTriangle = 0;
static int g_debugHud = 0; /* diagnostico de texturas: oculto, se alterna con triangulo */
static int previousUp = 0;
static int previousDown = 0;
static int previousLeft = 0;
static int previousRight = 0;
static int shopSelection = 0;
static int shopBought[4];
static int shopLocked[4]; /* ofertas bloqueadas: persisten entre tiendas */

/* ---- Lote 3: elites/hordas, cajas, steals y agujeros ---- */
#define MAX_ELITE_SCHED 32
struct EliteSched { int wave, type, enemyId; }; /* type: 1=ELITE, 2=HORDE */
static EliteSched g_eliteSched[MAX_ELITE_SCHED];
static int g_eliteSchedCount = 0;
static int g_eliteBatches[64];
static int g_eliteBatchCount = 0;
static int g_elitesKilled = 0, g_bossesKilled = 0;
static int g_itemsSpawnedThisWave = 0;
static int g_pendingElitesNext = 0; /* elites por robo atrapado */
static int g_meleeWeaponIdx = -1;   /* arma del swing en curso (shovel) */
static int g_shopStealsLeft = 0;
static int g_waveIsHorde = 0, g_waveIsElite = 0;
#define MAX_PENDING_SPAWNS 24
struct PendingSpawn { float t; int enemyId, kind, count; };
static PendingSpawn g_pending[MAX_PENDING_SPAWNS];
static int g_pendingCount = 0;
#define MAX_HOLES 10
struct Hole { float x, y, r; };
static Hole g_holes[MAX_HOLES];
static int g_holeCount = 0;
static float playerX = 640.0f;
static float playerY = 400.0f;
static float camXf = 160.0f, camYf = 82.0f; /* cámara suave (px de pantalla) */
static float playerHp = 10.0f;
static float playerMaxHp = 10.0f;
static float playerSpeed = 300.0f;
static float playerDamage = 12.0f;
static float playerDamageMultiplier = 1.0f;
static float playerAttackSpeed = 1.0f;
static float playerArmor = 0.0f;
static float playerInvincibility = 0.0f;
static int   wSlotWeapon[6]; /* índice en kGenWeapons */
static int   wSlotCount = 1;
static float wSlotTimer[6];
static float wSlotSwing[6];   /* animación de golpe melee (s) */
static float aimX = 1.0f, aimY = 0.0f;
static int   selCharacter = 0; /* índice en kGenCharacters */
static int   selWeapon = -1;   /* arma inicial elegida (-1 = del personaje) */
static int   weaponCursor = 0; /* cursor del selector de armas (índice tier1) */
static int   petCursor = 0;
static int   petActive = 0;
static int   g_beastMaster = 0;
static int   g_navalBonus = 0;     /* sailor: +% daño naval vs jefes (aprox. malditos) */
static int   g_eowEnemyHealth = 0; /* captain: +% salud enemiga por oleada */
static int   g_eowEnemyDamage = 0; /* captain: +% daño enemigo por oleada */
static int   g_levelUpgradeMod = 0; /* captain: +% a las mejoras de nivel */
static float g_pendingLifesteal = 0.0f; /* lifesteal del arma al golpear (melee/proyectil) */
static int   g_babySlotPending = 0; /* oferta de ranura de arma del baby */
static int   g_waveMap[64];        /* time_shifter: oleada 1..20 -> datos de oleada */
static int   selZone = 0;          /*0 crash |1 abyss |2 jungle */
static float petX = 600.0f, petY = 430.0f;
static int   g_tier1[128], g_tier1Count = 0; /* armas tier1 para el selector */
static float playerMoveTime = 0.0f;
static float playerIdleTime = 0.0f;
static int playerMoving = 0;
static int wasPlayerMoving = 0;
static float runTime = 20.0f;
static float waveElapsed = 0.0f;
static float currentXp = 0.0f;
static int level = 0;
static int waveNumber = 1;
static int gold = 0;
/* Shop Fase2:4 ofertas reales, reroll y posesión de items. */
static int shopOffers[4] = { -1, -1, -1, -1 };
static int shopPrice[4];
static int shopRerollCount = 0;
static int shopIconsDirty = 0;
static unsigned char ownedItems[256];
/* Level-up real:4 mejoras ofrecidas + texto ya formateado. */
static int upgradeOffers[4];
static char upgradeOfferText[4][48];
static EnemyBullet ebullets[10];
static float regenTimer = 0.0f;
static int killCount = 0;
static int won = 0;
static int saveGame(void);
static int saveExists(void);
static int loadGame(void);
static uint32_t frameCounter = 0;
static PadHeld curPad;

static inline int minInt(int a, int b) { return a < b ? a : b; }
static inline int maxInt(int a, int b) { return a > b ? a : b; }

static void shopGenerateOffers(void);
static void shopEntryEffects(void);
static void generateLevelUpOffers(void);
static float weaponCooldown(const WeaponDef *w);

/* ------------------------------------------------------------------ */
/* Lógica (idéntica al port PS3 salvo límites y entrada sin stick)     */
/* ------------------------------------------------------------------ */

static int nextLevelXp(void)
{
	int levelIndex = level + 4;
	int base = levelIndex * levelIndex;
	float mod = 1.0f + g_statAccum[ST_NEXT_LEVEL_XP_NEEDED] / 100.0f;
	if (mod < 0.1f) mod = 0.1f;
	int v = (int)((float)base * mod);
	return v < 1 ? 1 : v;
}

static float waveDurationFor(int wave)
{
	/* Duraciones reales de BrotatoSC (zones/zone_1_crash/00N/wave_N.tres). */
	if (wave < 1) wave = 1;
	if (wave > kGenWaveCount) wave = kGenWaveCount;
	int wOff = kGenZoneWaveOff[selZone];
	int wEnd = kGenZoneWaveOff[selZone + 1];
	if (wave < 1) wave = 1;
	if (wOff + wave - 1 >= wEnd) wave = wEnd - wOff;
	return (float)kGenWaves[wOff + wave - 1].duration;
}

static int maxSlotsNow(void)
{
	int sl = 6 + (int)g_statAccum[ST_WEAPON_SLOT];
	if (sl < 1) sl = 1;
	if (sl > 6) sl = 6; /* arrays PS1 de 6 ranuras */
	return sl;
}

static int canHealNow(void) { return g_statAccum[ST_NO_HEAL] <= 0.0f; }

/* Bonus de clase del personaje para un arma concreta (suma si el arma
 * pertenece al set y el stat coincide; ver weapon_service.gd:173). */
static float classBonus(const WeaponDef *w, const char *statName)
{
	float total = 0.0f;
	for (int i = 0; i < kGenCharClassBonusCount; ++i) {
		const CharClassBonusDef &b = kGenCharClassBonuses[i];
		if (b.chr != selCharacter) continue;
		if (!(w->sets & b.setBit)) continue;
		if (strcmp(b.stat, statName) == 0) total += (float)b.value;
	}
	return total;
}

static int charAllowsWeaponType(const WeaponDef *w)
{
	if (w->type == 0 && g_statAccum[ST_NO_MELEE] > 0.0f) return 0;
	if (w->type != 0 && g_statAccum[ST_NO_RANGED] > 0.0f) return 0;
	return 1;
}

static int ownedCountByType(int type)
{
	int n = 0;
	for (int sl = 0; sl < wSlotCount; ++sl)
		if (kGenWeapons[wSlotWeapon[sl]].type == type) ++n;
	return n;
}

static int charAllowsShopWeapon(const WeaponDef *w)
{
	if (!charAllowsWeaponType(w)) return 0;
	int maxT = (int)g_statAccum[ST_MAX_WEAPON_TIER];
	if (maxT > 0 && w->tier > maxT) return 0;
	if (w->tier < (int)g_statAccum[ST_MIN_WEAPON_TIER]) return 0;
	int cap = (int)(w->type == 0 ? g_statAccum[ST_MAX_MELEE_WEAPONS]
	                             : g_statAccum[ST_MAX_RANGED_WEAPONS]);
	if (cap > 0 && ownedCountByType(w->type) >= cap) return 0;
	if (g_statAccum[ST_NO_DUPLICATE_WEAPONS] > 0.0f)
		for (int sl = 0; sl < wSlotCount; ++sl)
			if (strcmp(kGenWeapons[wSlotWeapon[sl]].key, w->key) == 0) return 0;
	return 1;
}

/* time_shifter: mapa de oleadas (4 intercambios, distancia <=3) como
 * zone_service.init_time_shifter_wave_mapping (oleadas 2..18 de 20). */
static void buildWaveMap(void)
{
	for (int i = 0; i < 64; ++i) g_waveMap[i] = i;
	if (g_statAccum[ST_MIXING_UP_WAVE] <= 0.0f) return;
	int avail[24], na = 0;
	for (int w = 2; w <= 18; ++w) avail[na++] = w;
	int swaps = 0, guard = 0;
	while (swaps < 4 && na >= 2 && guard++ < 100) {
		int ia = rand() % na;
		int a = avail[ia];
		avail[ia] = avail[--na];
		int cand[24], nc = 0;
		for (int i = 0; i < na; ++i)
			if (abs(avail[i] - a) <= 3) cand[nc++] = avail[i];
		if (!nc) { avail[na++] = a; continue; }
		int b = cand[rand() % nc];
		for (int i = 0; i < na; ++i)
			if (avail[i] == b) { avail[i] = avail[--na]; break; }
		g_waveMap[a] = b;
		g_waveMap[b] = a;
		++swaps;
	}
}

static int mappedWaveData(int wave)
{
	if (wave < 1) wave = 1;
	int mz = (wave - 1) % 20 + 1; /* la run mezcla dentro de cada ciclo de 20 */
	return wave + (g_waveMap[mz] - mz);
}

/* Sets de armas + efectos dinamicos por arma (unique/additional/tier
 * IV/I): se recomputan desde el inventario actual y se aplican como delta
 * sobre lo ya aplicado, para cuadrar con el modelo incremental de stats.
 * Se llama al principio de statsRefresh (idempotente si nada cambio). */
static float g_appliedSet[ST_COUNT];

static void countLoadout(int *uniq, int *total, int *t4, int *t1)
{
	int u = 0, t = 0, a = 0, b = 0;
	for (int sl = 0; sl < wSlotCount; ++sl) {
		const WeaponDef &w = kGenWeapons[wSlotWeapon[sl]];
		++t;
		if (w.tier >= 4) ++a;
		if (w.tier <= 1) ++b;
		int seen = 0;
		for (int o = 0; o < sl; ++o)
			if (strcmp(kGenWeapons[wSlotWeapon[o]].key, w.key) == 0) { seen = 1; break; }
		if (!seen) ++u;
	}
	*uniq = u; *total = t; *t4 = a; *t1 = b;
}

/* Bucket de pares dyn procedentes de ARMAS equipadas (ej. excalibur IV),
 * ya multiplicados por el factor de ganancia del stat. */
static void weaponDynBucket(float *wb)
{
	memset(wb, 0, sizeof(float) * 4 * ST_COUNT);
	for (int i = 0; i < kGenWeaponDynCount; ++i) {
		const WeaponDynDef &d = kGenWeaponDyn[i];
		if (d.weapon < 0 || d.kind < 0 || d.kind > 3) continue;
		int occ = 0;
		for (int sl = 0; sl < wSlotCount; ++sl)
			if (wSlotWeapon[sl] == d.weapon) ++occ;
		if (!occ) continue;
		int id = statsKeyToId(d.stat);
		if (id < 0) continue;
		wb[d.kind * ST_COUNT + id] += (float)d.value * (float)occ * statsGainFactor(id);
	}
}

/* Objetivo de stats por sets: cuenta armas por set (run_data.update_sets);
 * nivel = min(count-2, niveles-1); all_weapons_count_for_sets usa el total
 * de armas y weapon_set_bonus suma a todos los conteos. */
static void computeSetTarget(float *target)
{
	memset(target, 0, sizeof(float) * ST_COUNT);
	int setCnt[32];
	memset(setCnt, 0, sizeof(setCnt));
	for (int sl = 0; sl < wSlotCount; ++sl) {
		int mask = kGenWeapons[wSlotWeapon[sl]].sets;
		for (int b = 0; b < kGenSetCount && b < 32; ++b)
			if (mask & (1 << b)) ++setCnt[b];
	}
	int allCount = g_statAccum[ST_ALL_WEAPONS_COUNT_FOR_SETS] != 0.0f;
	float sbF = g_statAccum[ST_WEAPON_SET_BONUS];
	int sb = (int)(sbF + (sbF >= 0.0f ? 0.5f : -0.5f));
	for (int b = 0; b < kGenSetCount && b < 32; ++b) {
		if (!setCnt[b]) continue;
		int c = (allCount ? wSlotCount : setCnt[b]) + sb;
		if (c < 2) continue;
		int maxLvl = -1;
		for (int i = 0; i < kGenSetBonusCount; ++i)
			if (kGenSetBonuses[i].setIdx == b && kGenSetBonuses[i].pieces - 2 > maxLvl)
				maxLvl = kGenSetBonuses[i].pieces - 2;
		if (maxLvl < 0) continue;
		int lvl = c - 2;
		if (lvl > maxLvl) lvl = maxLvl;
		for (int i = 0; i < kGenSetBonusCount; ++i) {
			const SetBonusDef &sd = kGenSetBonuses[i];
			if (sd.setIdx != b || sd.pieces != lvl + 2) continue;
			for (int e = 0; e < sd.effCount; ++e) {
				const EffectDef &ef = kGenEffects[sd.effOff + e];
				int id = statsKeyToId(ef.key);
				if (id >= 0 && ef.storage == 0)
					target[id] += (float)ef.value * statsGainFactor(id);
			}
			break;
		}
	}
}

static void recomputeSetsAndDyn(void)
{
	int uniq, total, t4, t1;
	countLoadout(&uniq, &total, &t4, &t1);
	float wb[4 * ST_COUNT];
	weaponDynBucket(wb);
	statsApplyDynCounts(uniq, total, t4, t1, wb);
	float target[ST_COUNT];
	computeSetTarget(target);
	for (int i = 0; i < ST_COUNT; ++i) {
		g_statAccum[i] += target[i] - g_appliedSet[i];
		g_appliedSet[i] = target[i];
	}
}

/* Tras cargar partida: buckets ya reconstruidos; fijar aplicados = objetivo
 * actual SIN tocar el acumulado (la partida ya lo trae horneado). */
static void initSetsDynApplied(void)
{
	int uniq, total, t4, t1;
	countLoadout(&uniq, &total, &t4, &t1);
	float wb[4 * ST_COUNT];
	weaponDynBucket(wb);
	statsDynInitApplied(uniq, total, t4, t1, wb);
	computeSetTarget(g_appliedSet);
}

static void statsRefresh(void)
{
	recomputeSetsAndDyn();
	statsRecalc();
	float oldMax = playerMaxHp;
	playerMaxHp = g_derived.maxHp;
	/* Subir la vida máxima cura la diferencia (la barra nunca se achica),
	 * salvo personajes con no_heal (ghost) pasados ya el inicio de la run. */
	if (playerMaxHp > oldMax && (canHealNow() || waveNumber <= 1))
		playerHp += playerMaxHp - oldMax;
	if (playerHp > playerMaxHp) playerHp = playerMaxHp;
	playerSpeed = g_derived.speed;
	playerArmor = (float)g_derived.armor;
}

static int itemOwnedCount(const char *id)
{
	for (int i = 0; i < kGenItemCount; ++i)
		if (strcmp(kGenItems[i].id, id) == 0) return ownedItems[i];
	return 0;
}

static void spawnStructureAt(int type, float x, float y)
{
	for (int i = 0; i < MAX_STRUCTURES; ++i) {
		if (structures[i].active) continue;
		Structure &s = structures[i];
		memset(&s, 0, sizeof(s));
		s.active = 1; s.type = type; s.x = x; s.y = y;
		s.cooldown = 0.4f;
		s.fruitT = 5.0f;
		s.hp = (type == STR_TREE)
			? (g_statAccum[ST_ONE_SHOT_TREES] > 0.0f ? 1.0f : 6.0f) : 999.0f;
		return;
	}
}

/* Estructuras de la oleada: torretas, bot, avispa, arboles y minas
 * segun los items/stats del jugador (Pocket Factory, Garden, etc.). */
static void spawnStructures(void)
{
	memset(structures, 0, sizeof(structures));
	memset(explosionFx, 0, sizeof(explosionFx));
	memset(puddles, 0, sizeof(puddles));
	slowT = 0.0f; healBuffT = 0.0f; healBuffDps = 0.0f;
	auraT = 0.0f; bellCd = 0.0f; mineTimer = 6.0f;
	int turretCap = g_statAccum[ST_MAX_TURRET_COUNT] > 0.0f
		? (int)g_statAccum[ST_MAX_TURRET_COUNT] : 99;
	int placedTurrets = 0;
	/* group_structures (engineer): centro común y radio
	 * min(600, 400 + n_estructuras*10) (entity_spawner.gd). */
	float grpX = 640.0f, grpY = 400.0f, grpR = 0.0f;
	if (g_statAccum[ST_GROUP_STRUCTURES] != 0.0f) {
		int total = (int)g_statAccum[ST_TREE_TURRETS] +
		            (int)g_statAccum[ST_STRUCTURE_COUNT] + (int)g_statAccum[ST_ITEM_TURRET] +
		            (int)g_statAccum[ST_ITEM_BUILDER_TURRET] + (int)g_statAccum[ST_TREES] +
		            (int)g_statAccum[ST_TREES_START_WAVE] + (int)g_statAccum[ST_ITEM_GARDEN] +
		            itemOwnedCount("turret") + itemOwnedCount("garden");
		grpR = 400.0f + (float)total * 10.0f;
		if (grpR > 600.0f) grpR = 600.0f;
		grpX = 640.0f + (float)(rand() % 853) - 426.0f;
		grpY = 390.0f + (float)(rand() % 171) - 85.0f;
	}
	auto placeNear = [&](int type, int count, int isTurret) {
		for (int n = 0; n < count; ++n) {
			if (isTurret && placedTurrets >= turretCap) break;
			float x, y;
			if (grpR > 0.0f) {
				float dx, dy;
				do {
					dx = (float)(rand() % 2001) / 1000.0f * grpR - grpR;
					dy = (float)(rand() % 2001) / 1000.0f * grpR - grpR;
				} while (dx * dx + dy * dy > grpR * grpR);
				x = grpX + dx;
				y = grpY + dy;
			} else {
				x = playerX + (float)(rand() % 401) - 200.0f;
				y = playerY + (float)(rand() % 301) - 150.0f;
			}
			if (x < 40.0f) x = 40.0f;
			if (x > 1240.0f) x = 1240.0f;
			if (y < 100.0f) y = 100.0f;
			if (y > 680.0f) y = 680.0f;
			spawnStructureAt(type, x, y);
			if (isTurret) ++placedTurrets;
		}
	};
	placeNear(STR_TREE_TURRET, (int)g_statAccum[ST_TREE_TURRETS], 1);
	placeNear(STR_TURRET,
		(int)g_statAccum[ST_STRUCTURE_COUNT] + (int)g_statAccum[ST_ITEM_TURRET] +
		(int)g_statAccum[ST_ITEM_BUILDER_TURRET] + itemOwnedCount("turret"), 1);
	placeNear(STR_TURRET_FLAME, itemOwnedCount("turret_flame"), 1);
	placeNear(STR_TURRET_LASER, itemOwnedCount("turret_laser"), 1);
	placeNear(STR_TURRET_ROCKET, itemOwnedCount("turret_rocket"), 1);
	placeNear(STR_TURRET_HEAL, itemOwnedCount("turret_healing"), 1);
	placeNear(STR_WASP, itemOwnedCount("clockwork_wasp"), 0);
	placeNear(STR_BOT, (int)g_statAccum[ST_WANDERING_BOT], 0);
	placeNear(STR_TREE,
		(int)g_statAccum[ST_TREES] + (int)g_statAccum[ST_TREES_START_WAVE] +
		(int)g_statAccum[ST_ITEM_GARDEN] + itemOwnedCount("garden"), 0);
	int mines = itemOwnedCount("landmines") * 2;
	if (mines > 8) mines = 8;
	placeNear(STR_MINE, mines, 0);
}


/* ---- Lote 3: planificación de elites/hordas (init_elites_spawn) ---- */
static int schedHasWave(int wave)
{
	for (int i = 0; i < g_eliteSchedCount; ++i)
		if (g_eliteSched[i].wave == wave) return 1;
	return 0;
}

static void addSched(int wave, int type, int enemyId)
{
	if (g_eliteSchedCount >= MAX_ELITE_SCHED) return;
	g_eliteSched[g_eliteSchedCount].wave = wave;
	g_eliteSched[g_eliteSchedCount].type = type;
	g_eliteSched[g_eliteSchedCount].enemyId = enemyId;
	++g_eliteSchedCount;
}

/* Oleadas libres (sin elite ya puesta ni múltiplos de 10) en [from,to]. */
static int freeWavesList(int from, int to, int *out, int maxOut)
{
	int n = 0;
	for (int w = from; w <= to && n < maxOut; ++w) {
		if (w % 10 == 0) continue;
		if (schedHasWave(w)) continue;
		out[n++] = w;
	}
	return n;
}

static void addHordeWavesSched(int from, int to, int count)
{
	int freeW[32];
	int n = freeWavesList(from, to, freeW, 32);
	for (int i = 0; i < count && n > 0; ++i) {
		int k = rand() % n;
		addSched(freeW[k], 2, -1);
		freeW[k] = freeW[n - 1];
		--n;
	}
}

/* Batch de elites con base_wave (run_data.init_elites_spawn). PS1 no
 * tiene niveles Danger: se fija dificultad 2 (1 elite por batch). */
static void genEliteBatch(int baseWave)
{
	for (int i = 0; i < g_eliteBatchCount; ++i)
		if (g_eliteBatches[i] == baseWave) return;
	if (g_eliteBatchCount < 64) g_eliteBatches[g_eliteBatchCount++] = baseWave;

	int nb = 1;
	int pool[16];
	int poolN = 0;
	int eoff = kGenZoneEliteOff[selZone], eend = kGenZoneEliteOff[selZone + 1];
	for (int i = eoff; i < eend && poolN < 16; ++i) pool[poolN++] = kGenZoneElites[i];

	float hordeChance = 0.4f;
	const char *ck = (selCharacter < kGenCharacterCount) ? kGenCharacters[selCharacter].key : "";
	if (strcmp(ck, "jack") == 0 || strcmp(ck, "gangster") == 0) hordeChance = 0.0f;
	else if (strcmp(ck, "ogre") == 0) hordeChance = 1.0f; /* PS1: 1 jugador */

	const int ranges[3][2] = { {0, 0}, {0, 0}, {0, 0} };
	(void)ranges;
	for (int i = 0; i < nb; ++i) {
		int type;
		if (i > 1) type = 1;
		else type = ((rand() / (float)RAND_MAX) < hordeChance) ? 2 : 1;
		int from = baseWave + 1 + i * 3;
		int to = from + 1;
		int freeW[8];
		int n = freeWavesList(from, to, freeW, 8);
		if (n == 0) continue;
		int wave = freeW[rand() % n];
		int enemyId = -1;
		if (type == 1 && poolN > 0) {
			int k = rand() % poolN;
			enemyId = pool[k];
			pool[k] = pool[poolN - 1];
			--poolN;
		}
		addSched(wave, type, enemyId);
	}

	if (g_statAccum[ST_MORE_HORDE] != 0.0f) {
		if (baseWave == 10) addHordeWavesSched(9, 10, 1);
		addHordeWavesSched(baseWave + 1, baseWave + 9, 2);
	}
}

static int randomPoolElite(void)
{
	int eoff = kGenZoneEliteOff[selZone], eend = kGenZoneEliteOff[selZone + 1];
	if (eend <= eoff) return wavesRandomWaveEnemy();
	return kGenZoneElites[eoff + rand() % (eend - eoff)];
}

static int endlessExtraElites(int wave)
{
	return wave > 20 ? (wave - 20 + 9) / 10 : 0; /* ceil((w-20)/10) */
}

static void pendingAdd(float t, int enemyId, int kind, int count)
{
	if (g_pendingCount >= MAX_PENDING_SPAWNS || count <= 0) return;
	g_pending[g_pendingCount].t = t;
	g_pending[g_pendingCount].enemyId = enemyId;
	g_pending[g_pendingCount].kind = kind;
	g_pending[g_pendingCount].count = count;
	++g_pendingCount;
}

/* ¿La oleada mapeada tiene grupos de jefe? (para elites extra endless) */
static int waveHasBossGroup(int wave)
{
	int zw = mappedWaveData(wave);
	const WaveDef &wd = kGenWaves[kGenZoneWaveOff[selZone] + zw - 1];
	for (int i = 0; i < wd.groupCount; ++i) {
		int gi = kGenWaveGroups[wd.groupOff + i];
		if (gi >= 0 && gi < kGenGroupCount && (kGenGroups[gi].flags & 8)) return 1;
	}
	return 0;
}

/* Programa los spawns extra de la oleada: elite programada, grupos de
 * horda de la zona, elites endless y elites por robos atrapados. */
static void scheduleWaveExtras(int wave, int schedType, int schedEnemy)
{
	if (schedType == 1) {
		int id = schedEnemy >= 0 ? schedEnemy : randomPoolElite();
		pendingAdd(1.0f, id, 1, 1 + endlessExtraElites(wave));
	}
	if (schedType == 2) {
		int hoff = kGenZoneHordeOff[selZone], hend = kGenZoneHordeOff[selZone + 1];
		for (int i = hoff; i < hend; ++i) {
			const WGroupDef &g = kGenGroups[kGenZoneHordeGroups[i]];
			if (wave < g.minWave || wave > g.maxWave) continue;
			float t = g.spawnTiming, iv = g.interval;
			int reps = 0;
			while (t < 90.0f && reps < g.repeating && reps < 12) {
				for (int u = 0; u < g.unitCount; ++u) {
					const WUnitDef &unit = kGenUnits[g.unitOff + u];
					int id = kGenFindEnemy(unit.enemy);
					if (id < 0) continue;
					int cnt = unit.minN + (unit.maxN > unit.minN ? rand() % (unit.maxN - unit.minN + 1) : 0);
					pendingAdd(t, id, (g.flags & 8) ? 2 : 0, cnt);
				}
				++reps;
				iv -= g.reduce;
				if (iv < g.minInterval) iv = g.minInterval;
				t += iv;
			}
		}
	}
	if (wave > 20 && waveHasBossGroup(wave))
		pendingAdd(1.0f, randomPoolElite(), 1, endlessExtraElites(wave));
	if (g_pendingElitesNext > 0) {
		pendingAdd(1.0f, randomPoolElite(), 1, g_pendingElitesNext);
		g_pendingElitesNext = 0;
	}
}

/* Agujeros de terreno (spawn_holes): 10, sin solaparse (gpe_spawner). */
static void initHoles(void)
{
	g_holeCount = 0;
	if (!wavesSpawnHoles()) return;
	for (int tries = 0; tries < 300 && g_holeCount < MAX_HOLES; ++tries) {
		float x = 60.0f + (float)(rand() % 1161);
		float y = 120.0f + (float)(rand() % 541);
		float r = 85.0f;
		int ok = 1;
		for (int i = 0; i < g_holeCount; ++i) {
			float dx = x - g_holes[i].x, dy = y - g_holes[i].y;
			float md = r + g_holes[i].r;
			if (dx * dx + dy * dy < md * md) { ok = 0; break; }
		}
		if (!ok) continue;
		g_holes[g_holeCount].x = x;
		g_holes[g_holeCount].y = y;
		g_holes[g_holeCount].r = r;
		++g_holeCount;
	}
}

/* Empuja una posición fuera de los agujeros (colisión circular). */
static void applyHoles(float &x, float &y, float r)
{
	for (int i = 0; i < g_holeCount; ++i) {
		float dx = x - g_holes[i].x, dy = y - g_holes[i].y;
		float md = r + g_holes[i].r;
		float d2 = dx * dx + dy * dy;
		if (d2 >= md * md || d2 < 0.01f) continue;
		float d = sqrtf(d2);
		x = g_holes[i].x + dx / d * md;
		y = g_holes[i].y + dy / d * md;
	}
}

static void startWave(int wave)
{
	/* Lote 3: ¿oleada de elite/horda programada? */
	int schedType = 0, schedEnemy = -1;
	for (int i = 0; i < g_eliteSchedCount; ++i)
		if (g_eliteSched[i].wave == wave) {
			schedType = g_eliteSched[i].type;
			schedEnemy = g_eliteSched[i].enemyId;
			break;
		}
	assetsSetGameArena(selZone == 1 ? "arena2" : selZone == 2 ? "arena3" : "arena");
	g_waveIsElite = schedType == 1 ? 1 : 0;
	g_waveIsHorde = schedType == 2 ? 1 : 0;
	wavesSetPreventFlags(g_waveIsHorde, g_waveIsElite);
	g_itemsSpawnedThisWave = 0;
	waveNumber = wave;
	runTime = waveDurationFor(mappedWaveData(wave));
	waveElapsed = 0.0f;
	statsTempStartWave();
	memset(enemies, 0, sizeof(enemies));
	memset(bullets, 0, sizeof(bullets));
	memset(ebullets, 0, sizeof(ebullets));
	memset(pickups, 0, sizeof(pickups));
	wavesInit(mappedWaveData(wave), selZone);
	initHoles();
	scheduleWaveExtras(wave, schedType, schedEnemy);
	playerX = 640.0f;
	playerY = 405.0f;
	camXf = playerX * 0.5f - 160.0f;
	camYf = playerY * 0.5f - 120.0f;
	/* margen de32 para que en los bordes se vea el negro fuera del mundo */
	if (camXf < -32.0f) camXf = -32.0f;
	if (camXf > 352.0f) camXf = 352.0f;
	if (camYf < -32.0f) camYf = -32.0f;
	if (camYf > 152.0f) camYf = 152.0f;
	g_camX = (int)camXf;
	g_camY = (int)camYf;
	/* arranque escalonado de cada arma (como Brotato) */
	for (int s = 0; s < wSlotCount; ++s) {
		wSlotSwing[s] = 0.0f;
		wSlotTimer[s] = (wSlotCount > 1 && s > 0)
			? ((float)s / (float)wSlotCount) * weaponCooldown(&kGenWeapons[wSlotWeapon[s]])
			: 0.0f;
	}
	playerInvincibility = 0.0f;
	/* efectos de items al empezar oleada */
	{
		float hpStart = g_statAccum[ST_HP_START_WAVE] + g_statAccum[ST_HP_START_NEXT_WAVE];
		if (hpStart > 0.0f && canHealNow()) {
			playerHp += hpStart;
			if (playerHp > playerMaxHp) playerHp = playerMaxHp;
		}
		if (g_statAccum[ST_GOLD_START_WAVE] != 0.0f && gold > 0)
			gold += (int)((float)gold * g_statAccum[ST_GOLD_START_WAVE] / 100.0f);
		if (wave > 1)
			g_statAccum[ST_HARVESTING] += g_statAccum[ST_HARVESTING_GROWTH];
	}
	statsRefresh();
	regenTimer = g_derived.hpRegenTimer;
	spawnStructures();
	screen = SCREEN_PLAY;
	platformLog("TRACE startWave ok wave=%d\n", wave);
}

static void endWave(void)
{
	/* Pasivas de fin de oleada ANTES de limpiar enemigos:
	 * pacifist (oro+XP por enemigo vivo) y captain (+% enemigo/oleada). */
	{
		int alive = 0;
		for (int i = 0; i < MAX_ENEMIES; ++i) if (enemies[i].active) ++alive;
		if (g_statAccum[ST_PACIFIST] > 0.0f) {
			int bonus = (int)((float)alive * g_statAccum[ST_PACIFIST] / 100.0f + 0.5f);
			gold += bonus;
			currentXp += (float)bonus;
		}
		g_statAccum[ST_ENEMY_HEALTH] += (float)g_eowEnemyHealth;
		g_statAccum[ST_ENEMY_DAMAGE] += (float)g_eowEnemyDamage;
	}
	/* Brotato original: la vida se reinicia a tope al terminar la oleada
	 * ("going back to full health at the end of each wave"), salvo veteran
	 * (no_cure_between_wave) y los personajes con no_heal (ghost). */
	if (canHealNow() && g_statAccum[ST_NO_CURE_BETWEEN_WAVE] <= 0.0f)
		playerHp = playerMaxHp;
	/* Harvesting: materiales extra al final de la oleada */
	{
		int harv = (int)g_statAccum[ST_HARVESTING];
		if (harv > 0) gold += harv;
	}
	/* demon: convierte el 50% del oro en +HP máx (1 por cada `materials`) */
	if (g_statAccum[ST_MATERIALS] > 0.0f) {
		int chunk = (int)g_statAccum[ST_MATERIALS];
		int chunks = chunk > 0 ? (gold / 2) / chunk : 0;
		if (chunks > 0) {
			gold -= chunks * chunk;
			statsApplyEffect("stat_max_hp", chunks, 0);
			statsRefresh();
		}
	}
	for (int i = 0; i < MAX_PICKUPS; ++i) {
		if (pickups[i].active && pickups[i].type == 0) gold += pickups[i].value;
	}
	memset(enemies, 0, sizeof(enemies));
	memset(bullets, 0, sizeof(bullets));
	memset(ebullets, 0, sizeof(ebullets));
	memset(pickups, 0, sizeof(pickups));
	statsApplyEndOfWave();
	statsTempEndWave();
	statsRefresh();
	if (waveNumber > 0 && (waveNumber % 10) == 0)
		genEliteBatch(waveNumber + 10); /* main.gd: init_elites_spawn(w+10) */
	if (waveNumber >= kGenWaveCount) {
		won = 1;
		endT = 0;
		screen = SCREEN_END;
	} else {
		shopSelection = 0;
		shopRerollCount = 0;
		memset(shopBought, 0, sizeof(shopBought));
		shopEntryEffects();
		g_shopStealsLeft = (int)g_statAccum[ST_ITEM_STEALS];
		shopGenerateOffers();
		screen = SCREEN_SHOP;
		saveGame(); /* progreso al final de la oleada */
	}
}

static void resetRun(void)
{
	platformLog("TRACE resetRun\n");
	playerHp = 10.0f; playerMaxHp = 10.0f;
	playerSpeed = 300.0f; playerDamage = 12.0f;
	playerDamageMultiplier = 1.0f; playerAttackSpeed = 1.0f; playerArmor = 0.0f;
	playerMoveTime = playerIdleTime = 0.0f;
	playerMoving = wasPlayerMoving = 0;
	currentXp = 0.0f; gold = 0; level = 0; killCount = 0; won = 0;
	upgradeSelection = 0;
	memset(ownedItems, 0, sizeof(ownedItems));
	memset(g_appliedSet, 0, sizeof(g_appliedSet));
	memset(shopLocked, 0, sizeof(shopLocked));
	memset(g_eliteSched, 0, sizeof(g_eliteSched));
	g_eliteSchedCount = 0;
	memset(g_eliteBatches, 0, sizeof(g_eliteBatches));
	g_eliteBatchCount = 0;
	g_elitesKilled = 0; g_bossesKilled = 0;
	g_pendingElitesNext = 0;
	g_pendingCount = 0;
	g_holeCount = 0;
	g_itemsSpawnedThisWave = 0;
	g_shopStealsLeft = 0;
	statsSetCharacter(selCharacter < kGenCharacterCount ? selCharacter : 0);
	statsReset();
	/* personaje elegido: efectos simples (stats) + item inicial */
	if (selCharacter >= kGenCharacterCount) selCharacter = 0;
	{
		const CharacterDef &ch = kGenCharacters[selCharacter];
		/* Pasivas: modificaciones de ganancia de stats (custom_args del
		 * original, antes de aplicar ningún efecto del personaje). */
		for (int i = 0; i < kGenCharGainCount; ++i) {
			const CharGainDef &g = kGenCharGains[i];
			if (g.chr == selCharacter) statsAddGainMod(g.stat, g.pct);
		}
		g_navalBonus = 0; g_eowEnemyHealth = 0; g_eowEnemyDamage = 0;
		g_levelUpgradeMod = 0; g_babySlotPending = 0;
		for (int i = 0; i < ch.effCount; ++i) {
			const EffectDef &ef = kGenEffects[ch.effOff + i];
			/* captain: salud/daño enemigos crecen al final de cada oleada
			 * (custom_key stats_end_of_wave) en vez de aplicarse ya. */
			if (strcmp(ch.key, "captain") == 0 &&
			    (strcmp(ef.key, "enemy_health") == 0 ||
			     strcmp(ef.key, "enemy_damage") == 0)) {
				if (ef.key[6] == 'h') g_eowEnemyHealth += ef.value;
				else g_eowEnemyDamage += ef.value;
				continue;
			}
			if (strcmp(ef.key, "weapon_class_naval") == 0)
				g_navalBonus += ef.value;
			if (strcmp(ef.key, "level_upgrades_modifications") == 0)
				g_levelUpgradeMod += ef.value;
			statsApplyEffectDef(&ef);
		}
		if (ch.startItem >= 0) {
			ownedItems[ch.startItem]++;
			const ItemDef &it = kGenItems[ch.startItem];
			for (int i = 0; i < it.effCount; ++i) {
				const EffectDef &ef = kGenEffects[it.effOff + i];
				statsApplyEffectDef(&ef);
			}
		} else {
			/* Item inicial vía efecto item_* del personaje (el original lo
			 * concede como item_inicial; p. ej. pacifist, fisherman).
			 * Se excluyen item_turret/item_garden: ya cuentan como
			 * estructuras por acumulador (doble conteo). */
			for (int i = 0; i < ch.effCount; ++i) {
				const EffectDef &ef = kGenEffects[ch.effOff + i];
				if (ef.value <= 0 || strncmp(ef.key, "item_", 5) != 0) continue;
				const char *iid = ef.key + 5;
				if (strcmp(iid, "turret") == 0 || strcmp(iid, "garden") == 0) continue;
				for (int ii = 0; ii < kGenItemCount; ++ii) {
					if (strcmp(kGenItems[ii].id, iid) != 0) continue;
					ownedItems[ii]++;
					const ItemDef &it = kGenItems[ii];
					for (int e = 0; e < it.effCount; ++e) {
						const EffectDef &ee = kGenEffects[it.effOff + e];
						statsApplyEffectDef(&ee);
					}
					break;
				}
			}
		}
		buildWaveMap();
		if (g_statAccum[ST_GOLD_ONCE] > 0.0f)
			gold += (int)g_statAccum[ST_GOLD_ONCE]; /* hiker: oro inicial */
		/* Beast Master: sin armas, con mascota. El resto: arma elegida
		 * en el selector (o la del personaje por defecto). */
		g_beastMaster = (strcmp(ch.key, "beast_master") == 0);
		petActive = g_beastMaster;
		if (g_beastMaster) {
			wSlotCount = 0;
		} else {
			wSlotCount = 1;
			wSlotWeapon[0] = selWeapon >= 0 ? selWeapon
				: (ch.startWeapon >= 0 ? ch.startWeapon : kGenFindWeapon("pistol", 1));
			if (wSlotWeapon[0] < 0) wSlotWeapon[0] = 0;
			/* diver: empieza con el arpón de tier II (efecto del personaje) */
			for (int i = 0; i < ch.effCount; ++i) {
				const EffectDef &ef = kGenEffects[ch.effOff + i];
				if (strcmp(ef.key, "weapon_harpoon_gun_2") == 0) {
					int hw = kGenFindWeapon("harpoon_gun", 2);
					if (hw >= 0) wSlotWeapon[0] = hw;
				}
			}
		}
	}
	for (int i = 0; i < 6; ++i) { wSlotTimer[i] = 0.0f; wSlotSwing[i] = 0.0f; }
	aimX = 1.0f; aimY = 0.0f;
	genEliteBatch(10); /* tras aplicar efectos del personaje (more_horde) */
	startWave(1);
}

/* Spawn con los stats REALES del enemigo (data_gen) + escalado por oleada:
 *   hp    = health + health_increase_each_wave × (oleada-1)
 *   dmg   = damage + damage_increase_each_wave × (oleada-1)
 *   armor = round(armor + armor_increase_each_wave × (oleada-1))
 * Posición: borde aleatorio a ≥300 unidades del jugador
 * (entity_spawner.get_spawn_pos_away_from_players, min baja5 hasta25). */
static int spawnEnemy(int enemyId, int kind)
{
	if (enemyId < 0 || enemyId >= kGenEnemyCount) return 0;
	for (int i = 0; i < MAX_ENEMIES; ++i) {
		if (enemies[i].active) continue;
		const EnemyDef &d = kGenEnemies[enemyId];
		Enemy &e = enemies[i];
		e.active = 1;
		e.enemyId = enemyId;
		int w = waveNumber;
		float baseHp = (float)d.health + d.healthInc * (float)(w - 1);
		e.hp = e.maxHp = baseHp;
		float spd = (float)d.speed;
		if (d.speedRand > 0)
			spd += (float)(rand() % (d.speedRand * 2 + 1)) - (float)d.speedRand;
		e.speed = spd * (2.0f / 3.0f);
		float baseDmg = (float)d.damage + d.damageInc * (float)(w - 1);
		e.damage = baseDmg;
		float arm = (float)d.armor + d.armorInc * (float)(w - 1);
		e.armor = (int)(arm + (arm >= 0.0f ? 0.5f : -0.5f));
		e.goldValue = (float)d.value * (1.0f + g_statAccum[ST_GOLD_DROPS] / 100.0f);
		e.burnDps = 0.0f; e.burnTime = 0.0f; e.flashT = 0.0f;
		/* Lote 3: factores de entity_service (efectos × endless con curse)
		 * y escala de boss/elite (boss.gd, orden: stronger -> oleada).
		 * PS1: sin peligro/coop/accesibilidad (factor 1); la curse solo
		 * amplifica el factor endless, como en el original. */
		e.kind = kind;
		{
			float curse = g_statAccum[ST_CURSE];
			float curseHpF = curse > 0.0f ? sqrtf(curse) / 10.0f : 0.0f;
			float curseDmgF = curse > 0.0f ? sqrtf(curse) / 25.0f : 0.0f;
			int ew = w > 20 ? w - 20 : 0;
			float emult = 2.0f + (w > 35 ? (float)(w - 35) * 0.2f : 0.0f);
			float efx = ((float)(ew * (ew + 1)) / 2.0f) / 100.0f * emult;
			float endlessHp = 1.0f + efx * 2.25f * (1.0f + curseHpF);
			if (endlessHp < 0.01f) endlessHp = 0.01f;
			float endlessDmg = 1.0f + efx * (1.0f + curseDmgF);
			if (endlessDmg < 0.01f) endlessDmg = 0.01f;
			float effHp = 1.0f + g_statAccum[ST_ENEMY_HEALTH] / 100.0f;
			if (effHp < 0.01f) effHp = 0.01f;
			float effDmg = 1.0f + g_statAccum[ST_ENEMY_DAMAGE] / 100.0f;
			if (effDmg < 0.01f) effDmg = 0.01f;
			float pctHp = 0.0f, pctDmg = 0.0f, hpScale = 1.0f;
			if (kind != 0) {
				float stronger = g_statAccum[ST_STRONGER_ELITES_ON_KILL];
				int kills = g_elitesKilled + g_bossesKilled;
				if (stronger > 0.0f) {
					pctHp = stronger * (float)kills;
					pctDmg = stronger * (float)kills / 2.0f;
				}
				if (w <= 8) hpScale = 0.5f;
				else if (w <= 12) { hpScale = 0.75f; pctDmg = -25.0f; }
				/* w==20 ×0.9 exige dificultad <=0: PS1 juega a Danger 2 */
			}
			e.hp = baseHp * effHp * endlessHp * (1.0f + pctHp / 100.0f) * hpScale;
			if (e.hp < 1.0f) e.hp = 1.0f;
			e.maxHp = e.hp;
			e.damage = baseDmg * effDmg * endlessDmg * (1.0f + pctDmg / 100.0f);
		}
		e.speed *= 1.0f + g_statAccum[ST_ENEMY_SPEED] / 100.0f;
		e.radius = d.radius;
		e.size = d.radius * 0.6f;
		e.shooting = d.shooting;
		e.shootCd = d.attackCd / 60.0f;
		if (e.shootCd < 0.5f) e.shootCd = 0.5f;
		e.shootT = e.shootCd * (0.4f + rand() / (float)RAND_MAX);

		float minDist = 420.0f; /* fuera de pantalla con zoom (media diagonal =400) */
		for (int tries = 0; tries < 80; ++tries) {
			int side = rand() % 4;
			if (side == 0) { e.x = 24.0f; e.y = 110.0f + (float)(rand() % 580); }
			else if (side == 1) { e.x = 1256.0f; e.y = 110.0f + (float)(rand() % 580); }
			else if (side == 2) { e.x = 60.0f + (float)(rand() % 1160); e.y = 105.0f; }
			else { e.x = 60.0f + (float)(rand() % 1160); e.y = 690.0f; }
			float dx = e.x - playerX, dy = e.y - playerY;
			if (dx * dx + dy * dy >= minDist * minDist) break;
			minDist -= 5.0f;
			if (minDist < 25.0f) { minDist = 25.0f; break; }
		}
		return 1;
	}
	return 0;
}

/* Adelantos de los sistemas de la Fase 3b-5. */
static void hurtEnemy(int j, int rawDmg, int isCrit, int elem,
                      float burnDps, float burnDur, int burnChance);
static void killEnemy(int j, int wasCrit, int wasBurning);

static void spawnPuddle(float x, float y, float radius, float dur, float dps)
{
	for (int i = 0; i < MAX_PUDDLES; ++i) {
		if (puddles[i].active) continue;
		puddles[i].active = 1;
		puddles[i].x = x; puddles[i].y = y;
		puddles[i].radius = radius; puddles[i].t = dur; puddles[i].dps = dps;
		return;
	}
}

static void spawnFruitAt(float x, float y)
{
	for (int k = 0; k < MAX_PICKUPS; ++k) {
		if (pickups[k].active) continue;
		pickups[k].active = 1; pickups[k].type = 1;
		pickups[k].x = x; pickups[k].y = y; pickups[k].value = 0;
		return;
	}
}

/* Caja de botín (item_box): tipo 2, value = tier (2 UNCOMMON, 4 LEGENDARY). */
static void spawnBoxAt(float x, float y, int tier)
{
	for (int k = 0; k < MAX_PICKUPS; ++k) {
		if (pickups[k].active) continue;
		pickups[k].active = 1; pickups[k].type = 2;
		pickups[k].x = x; pickups[k].y = y; pickups[k].value = tier;
		++g_itemsSpawnedThisWave;
		return;
	}
}

/* Explosion: efecto visual + daño en area (guarda anti-recursion). */
static void explodeAt(float x, float y, float radius, float dmg)
{
	for (int i = 0; i < MAX_EXPLOSION_FX; ++i) {
		if (explosionFx[i].active) continue;
		explosionFx[i].active = 1;
		explosionFx[i].x = x; explosionFx[i].y = y;
		explosionFx[i].radius = radius; explosionFx[i].t = 0.0f;
		break;
	}
	if (optShake && shakeT < 5) {
		float dx = x - playerX, dy = y - playerY;
		if (dx * dx + dy * dy < 220.0f * 220.0f) shakeT = 5;
	}
	if (g_explosionDepth >= 2) return;
	++g_explosionDepth;
	for (int j = 0; j < MAX_ENEMIES; ++j) {
		Enemy &e = enemies[j];
		if (!e.active) continue;
		float dx = e.x - x, dy = e.y - y;
		float rr = radius + e.radius;
		float d2 = dx * dx + dy * dy;
		if (d2 > rr * rr) continue;
		hurtEnemy(j, (int)(dmg + 0.5f), 0, 0, 0.0f, 0.0f, 0);
		if (e.active) {
			float d = sqrtf(d2);
			if (d > 0.1f) { e.x += dx / d * 14.0f; e.y += dy / d * 14.0f; }
		}
	}
	--g_explosionDepth;
}

/* Muerte de un enemigo: botin, curaciones por kill y explosiones. */
/* handle_stat_damages (main.gd): daño a un enemigo aleatorio = % de un
 * stat, con roll de chance por par. kind: 0 al morir un enemigo (cyberball),
 * 1 al recoger oro (baby elephant/lucky), 2 al curar (lich). */
static float statValOf(int id)
{
	float v = g_statAccum[id];
	if (id == ST_MAX_HP) v += 10.0f; /* el original incluye el maximo base */
	return v;
}

static void triggerStatDamages(int kind)
{
	int n = statsStatDmgCount(kind);
	if (!n) return;
	int total = 0;
	float pctBonus = 1.0f + g_statAccum[ST_PCT_DAMAGE] / 100.0f;
	for (int i = 0; i < n; ++i) {
		int sid, val, ch;
		statsStatDmgPair(kind, i, &sid, &val, &ch);
		if (sid < 0 || ch <= 0 || (rand() % 100) >= ch) continue;
		float base = val / 100.0f * statValOf(sid);
		if (base < 1.0f) base = 1.0f;
		base = (float)(int)base; /* floor (base >= 0) */
		total += (int)(base * pctBonus + 0.5f);
	}
	if (total <= 0) return;
	int aliveN = 0;
	for (int j = 0; j < MAX_ENEMIES; ++j) if (enemies[j].active) ++aliveN;
	if (!aliveN) return;
	int pick = rand() % aliveN;
	for (int j = 0; j < MAX_ENEMIES; ++j) {
		if (!enemies[j].active) continue;
		if (pick-- == 0) { hurtEnemy(j, total, 0, 0, 0.0f, 0.0f, 0); break; }
	}
}

/* Esquiva exitosa: temp_stats_on_dodge, heal_on_dodge (adrenaline) y
 * dmg_on_dodge (riposte: % del stat contra el atacante). */
static void onPlayerDodge(int attackerIdx)
{
	statsTempOnDodge();
	int heal = statsRollHealOnDodge();
	if (heal > 0 && canHealNow()) {
		playerHp += (float)heal;
		if (playerHp > playerMaxHp) playerHp = playerMaxHp;
		triggerStatDamages(2);
	}
	if (attackerIdx < 0) return;
	int n = statsRiposteCount();
	for (int i = 0; i < n; ++i) {
		int sid, val, ch;
		statsRipostePair(i, &sid, &val, &ch);
		if (sid < 0 || ch <= 0 || (rand() % 100) >= ch) continue;
		float base = val / 100.0f * statValOf(sid);
		if (base < 1.0f) base = 1.0f;
		int dmg = (int)(base * g_derived.dmgMult + 0.5f);
		if (dmg < 1) dmg = 1;
		hurtEnemy(attackerIdx, dmg, 0, 0, 0.0f, 0.0f, 0);
	}
}

static void killEnemy(int j, int wasCrit, int wasBurning)
{
	Enemy &e = enemies[j];
	if (!e.active) return;
	float ex = e.x, ey = e.y, maxHp = e.maxHp, burnDpsE = e.burnDps;
	e.active = 0; ++killCount;
	triggerStatDamages(0);
	for (int k = 0; k < MAX_PICKUPS; ++k) {
		if (pickups[k].active) continue;
		pickups[k].active = 1; pickups[k].type = 0;
		pickups[k].x = ex; pickups[k].y = ey;
		pickups[k].value = (int)(e.goldValue *
		    (1.0f + g_statAccum[ST_INCREASE_MATERIAL_VALUE] / 100.0f));
		break;
	}
	/* Lote 3: drops (main.spawn_consumables + item_service).
	 * Pala: kill melee con shovel -> caja UNCOMMON (dig 50%, todas las tiers).
	 * Si no: tirada de consumible (base_drop × suerte) -> fruta, o caja si
	 * pasa la tirada de item (item_drop × suerte / (1+cajas) × crate_chance).
	 * Último recurso: enemy_fruit_drops (fruta COMMON). */
	{
		const EnemyDef &ed = kGenEnemies[e.enemyId];
		float luckF = 1.0f + g_statAccum[ST_LUCK] / 100.0f;
		int dug = 0;
		if (!ed.alwaysDrop && g_meleeWeaponIdx >= 0 &&
		    strcmp(kGenWeapons[g_meleeWeaponIdx].key, "shovel") == 0 &&
		    (rand() % 100) < 50) dug = 1;
		if (dug) {
			spawnBoxAt(ex + 10.0f, ey + 6.0f, 2);
		} else {
			float consCh = ed.alwaysDrop ? 1.0f : ed.baseDrop * luckF;
			if (consCh > 1.0f) consCh = 1.0f;
			if ((rand() / (float)RAND_MAX) < consCh) {
				float itemCh = (ed.itemDrop * luckF) / (1.0f + (float)g_itemsSpawnedThisWave) *
				               (1.0f + g_statAccum[ST_CRATE_CHANCE] / 100.0f);
				if ((rand() / (float)RAND_MAX) < itemCh)
					spawnBoxAt(ex + 10.0f, ey + 6.0f, (e.kind == 2 && waveNumber <= 20) ? 4 : 2);
				else
					spawnFruitAt(ex + 10.0f, ey + 6.0f);
			} else if ((rand() / (float)RAND_MAX) < g_statAccum[ST_ENEMY_FRUIT_DROPS] / 100.0f) {
				spawnFruitAt(ex + 10.0f, ey + 6.0f);
			}
		}
	}
	if (e.kind == 1) ++g_elitesKilled;
	else if (e.kind == 2) ++g_bossesKilled;
	/* curaciones y gold por kill / crit-kill */
	if (wasCrit) {
		if (g_statAccum[ST_GOLD_ON_CRIT_KILL] > 0.0f &&
		    (rand() % 100) < (int)g_statAccum[ST_GOLD_ON_CRIT_KILL])
			gold += 1;
		if (g_statAccum[ST_HEAL_ON_CRIT_KILL] > 0.0f &&
		    (rand() % 100) < (int)g_statAccum[ST_HEAL_ON_CRIT_KILL] &&
		    canHealNow() && playerHp < playerMaxHp) {
			playerHp += 1.0f;
			if (playerHp > playerMaxHp) playerHp = playerMaxHp;
			triggerStatDamages(2);
		}
	}
	if (g_statAccum[ST_HEAL_ON_KILL] > 0.0f &&
	    (rand() % 100) < (int)g_statAccum[ST_HEAL_ON_KILL] &&
	    canHealNow() && playerHp < playerMaxHp) {
		playerHp += 1.0f;
		if (playerHp > playerMaxHp) playerHp = playerMaxHp;
		triggerStatDamages(2);
	}
	/* explosiones al morir (Rip and Tear / Fire Explosion) */
	if (g_statAccum[ST_EXPLODE_ON_DEATH] > 0.0f && g_explosionDepth < 2)
		explodeAt(ex, ey, 60.0f + g_statAccum[ST_EXPLOSION_SIZE],
		          maxHp * 0.25f + g_statAccum[ST_EXPLOSION_DAMAGE]);
	if (wasBurning && g_statAccum[ST_FIRE_EXPLOSION] > 0.0f &&
	    g_explosionDepth < 2)
		explodeAt(ex, ey, 50.0f + g_statAccum[ST_EXPLOSION_SIZE],
		          maxHp * 0.20f + g_statAccum[ST_EXPLOSION_DAMAGE]);
	/* charco de fuego al morir quemado */
	if (wasBurning && g_statAccum[ST_FIRE_PUDDLE] > 0.0f)
		spawnPuddle(ex, ey, 50.0f, 3.0f, burnDpsE > 3.0f ? burnDpsE : 3.0f);
	/* el quemado se propaga (Snake) */
	if (wasBurning && g_statAccum[ST_BURNING_SPREAD] > 0.0f && burnDpsE > 0.0f) {
		for (int k = 0; k < MAX_ENEMIES; ++k) {
			if (!enemies[k].active || k == j) continue;
			float dx = enemies[k].x - ex, dy = enemies[k].y - ey;
			if (dx * dx + dy * dy > 70.0f * 70.0f) continue;
			if (burnDpsE > enemies[k].burnDps) enemies[k].burnDps = burnDpsE;
			if (enemies[k].burnTime < 2.0f) enemies[k].burnTime = 2.0f;
		}
	}
}

/* Daño a un enemigo: modificadores → armadura → vida → quemado →
 * lifesteal → kill → explosion al golpear (Kraken's Eye). */
static void hurtEnemy(int j, int rawDmg, int isCrit, int elem,
                      float burnDps, float burnDur, int burnChance)
{
	Enemy &e = enemies[j];
	if (!e.active) return;
	int wasBurning = e.burnTime > 0.0f ? 1 : 0;
	float raw = (float)rawDmg;
	if (g_statAccum[ST_BONUS_DMG_ABOVE_HP] > 0.0f && e.maxHp > 0.0f &&
	    e.hp > 0.75f * e.maxHp)
		raw *= 1.0f + g_statAccum[ST_BONUS_DMG_ABOVE_HP] / 100.0f;
	if (g_statAccum[ST_DAMAGE_VS_BOSSES] > 0.0f && e.maxHp >= 250.0f)
		raw *= 1.0f + g_statAccum[ST_DAMAGE_VS_BOSSES] / 100.0f;
	if (wasBurning && !elem &&
	    g_statAccum[ST_BONUS_NON_ELEM_VS_BURNING] > 0.0f)
		raw *= 1.0f + g_statAccum[ST_BONUS_NON_ELEM_VS_BURNING] / 100.0f;
	int dmg = (int)raw - e.armor;
	if (dmg < 1) dmg = 1;
	e.hp -= (float)dmg;
	e.flashT = 0.09f;
	if (burnDps > 0.0f && burnChance > 0 && (rand() % 100) < burnChance) {
		if (burnDps > e.burnDps) e.burnDps = burnDps;
		e.burnTime = burnDur;
	}
	{
		float lsChance = g_statAccum[ST_LIFESTEAL] + g_pendingLifesteal;
		if (lsChance > 0.0f && canHealNow() &&
		    (rand() % 100) < (int)lsChance && playerHp < playerMaxHp) {
			playerHp += 1.0f;
			triggerStatDamages(2);
		}
	}
	/* golpear a un quemado acelera tus armas (Eyes Surgery) */
	if (wasBurning && g_statAccum[ST_BURNING_COOLDOWN_REDUCTION] != 0.0f) {
		float f = 1.0f - g_statAccum[ST_BURNING_COOLDOWN_REDUCTION] / 100.0f;
		if (f < 0.0f) f = 0.0f;
		if (f > 3.0f) f = 3.0f;
		for (int s2 = 0; s2 < wSlotCount; ++s2) wSlotTimer[s2] *= f;
	}
	if (g_statAccum[ST_TIME_SHIFT_ON_HIT] > 0.0f) slowT = 1.0f;
	float ex = e.x, ey = e.y;
	if (e.hp <= 0.0f) killEnemy(j, isCrit, wasBurning);
	/* ogre: sobre-matar con daño >= maxHp x (explode_on_overkill%) explota */
	if (e.hp <= 0.0f && g_statAccum[ST_EXPLODE_ON_OVERKILL] > 0.0f &&
	    g_explosionDepth < 2 &&
	    raw >= e.maxHp * g_statAccum[ST_EXPLODE_ON_OVERKILL] / 100.0f)
		explodeAt(ex, ey, 60.0f + g_statAccum[ST_EXPLOSION_SIZE], raw);
	if (g_statAccum[ST_EXPLODE_ON_HIT] > 0.0f && g_explosionDepth == 0)
		explodeAt(ex, ey, 60.0f + g_statAccum[ST_EXPLOSION_SIZE],
		          (float)rawDmg * 0.5f + g_statAccum[ST_EXPLOSION_DAMAGE]);
}

/* Cooldown real de un arma = max(2/60, (cooldown/60) con attack-speed). */
static float weaponCooldown(const WeaponDef *w)
{
	float aspd = g_statAccum[ST_ATTACK_SPEED] / 100.0f +
		classBonus(w, "attack_speed_mod") / 100.0f;
	float cd = (float)w->cooldown / 60.0f;
	if (aspd < 0.0f) cd = cd * (1.0f - aspd); /* negativa: más lento */
	else             cd = cd / (1.0f + aspd);  /* positiva: más rápido */
	if (cd < 2.0f / 60.0f) cd = 2.0f / 60.0f;
	return cd;
}

/* Armas que queman (burning_data del original; chance 100% en todas). */
struct BurnInfo { const char *key; int tier; float dps; float dur; };
static const BurnInfo kBurnWeapons[] = {
	{ "flaming_knuckles", 2, 10, 5 }, { "flaming_knuckles", 3, 15, 6 },
	{ "flaming_knuckles", 4, 18, 7 },
	{ "torch", 1, 3, 3 }, { "torch", 2, 5, 5 }, { "torch", 3, 8, 6 }, { "torch", 4, 12, 9 },
	{ "wand", 1, 3, 3 }, { "wand", 2, 5, 5 }, { "wand", 3, 8, 6 }, { "wand", 4, 12, 9 },
	{ "fireball", 2, 3, 5 }, { "fireball", 3, 4, 6 }, { "fireball", 4, 5, 8 },
	{ "flamethrower", 2, 1, 3 }, { "flamethrower", 3, 3, 5 }, { "flamethrower", 4, 5, 8 },
	{ "molotov", 1, 3, 4 }, { "molotov", 2, 5, 5 }, { "molotov", 3, 8, 6 }, { "molotov", 4, 12, 9 },
	{ "particle_accelerator", 3, 8, 8 }, { "particle_accelerator", 4, 10, 10 },
};
static const BurnInfo *burnInfoFor(const WeaponDef *w)
{
	int n = (int)(sizeof(kBurnWeapons) / sizeof(kBurnWeapons[0]));
	for (int i = 0; i < n; ++i)
		if (w->tier == kBurnWeapons[i].tier && strcmp(w->key, kBurnWeapons[i].key) == 0)
			return &kBurnWeapons[i];
	return NULL;
}
/* radio de explosion al impactar (0 = el proyectil no explotaba) */
static float explosionRadiusFor(const WeaponDef *w)
{
	if (strcmp(w->key, "molotov") == 0) return 45.0f;
	if (strcmp(w->key, "rocket_launcher") == 0 ||
	    strcmp(w->key, "nuclear_launcher") == 0 ||
	    strcmp(w->key, "grenade_launcher") == 0 ||
	    strcmp(w->key, "cannon") == 0)
		return 60.0f;
	return 0.0f;
}

/* Dispara (o golpea) con el arma del slot. Devuelve >0 si hizo algo. */
static int fireWeapon(int slot)
{
	const WeaponDef *w = &kGenWeapons[wSlotWeapon[slot]];

	/* objetivo: enemigo vivo más cercano dentro del rango */
	int target = -1;
	float rangeF = (float)w->maxRange + g_statAccum[ST_RANGE] +
		classBonus(w, "max_range");
	if (rangeF < 1.0f) rangeF = 1.0f;
	float best = rangeF * rangeF;
	for (int i = 0; i < MAX_ENEMIES; ++i) {
		if (!enemies[i].active) continue;
		float dx = enemies[i].x - playerX;
		float dy = enemies[i].y - playerY;
		float d2 = dx * dx + dy * dy;
		if (d2 <= best) { best = d2; target = i; }
	}
	if (target < 0) return 0;

	float dx = enemies[target].x - playerX;
	float dy = enemies[target].y - playerY;
	float length = sqrtf(dx * dx + dy * dy);
	if (length < 1.0f) length = 1.0f;
	float ux = dx / length, uy = dy / length;
	aimX = ux; aimY = uy;

	/* daño horneado: (base + flat×scaling) con stat del arma + crítico */
	int flat = g_statAccum[w->type == 0 ? ST_MELEE_DAMAGE : ST_RANGED_DAMAGE];
	int baseDmg = w->damage + (int)classBonus(w, "damage");
	int raw = statsApplyDamage(baseDmg, (int)((float)flat * w->scaling));
	{
		float pct = classBonus(w, "stat_percent_damage");
		/* sailor: armas navales x2 contra enemigos "jefe" (aprox. malditos) */
		if (g_navalBonus > 0 && (w->sets & 64) && enemies[target].maxHp >= 250.0f)
			pct += (float)g_navalBonus;
		if (pct != 0.0f) raw = (int)((float)raw * (1.0f + pct / 100.0f) + 0.5f);
		if (raw < 1) raw = 1;
	}
	g_pendingLifesteal = classBonus(w, "lifesteal");
	int cc = (int)(w->critChance * 100.0f) + (int)g_statAccum[ST_CRIT_CHANCE];
	if (cc < 0) cc = 0;
	if (cc > 100) cc = 100;
	float cm = w->critDmg + g_statAccum[ST_CRIT_DAMAGE] / 100.0f + classBonus(w, "crit_damage") / 100.0f;
	if (cm < 1.0f) cm = 1.0f;
	int rolledCrit = ((rand() % 100) < cc) ? 1 : 0;
	int dmgFinal = rolledCrit ? (int)((float)raw * cm + 0.5f) : raw;
	/* Fase 3b-5: quemado de las armas de fuego + bonus de items */
	const BurnInfo *bi = burnInfoFor(w);
	float burnDps = bi ? bi->dps + g_statAccum[ST_ELEMENTAL_DAMAGE] : 0.0f;
	float burnDur = bi ? bi->dur : 0.0f;
	int burnChancePct = bi ? 100 : 0;
	if (g_statAccum[ST_BURN_WEAPON] > 0.0f) {
		burnDps += g_statAccum[ST_BURN_WEAPON];
		if (burnDur < 3.0f) burnDur = 3.0f;
		if (burnChancePct < 50) burnChancePct = 50;
	}
	int elem = bi ? 1 : 0;

	if (w->type == 0) {
		/* MELEE: golpe instantáneo en cono frente al jugador */
		wSlotSwing[slot] = 0.18f;
		g_meleeWeaponIdx = wSlotWeapon[slot];
		int hits = 0;
		float range2 = rangeF * rangeF;
		for (int j = 0; j < MAX_ENEMIES; ++j) {
			if (!enemies[j].active) continue;
			float ex = enemies[j].x - playerX;
			float ey = enemies[j].y - playerY;
			float d2 = ex * ex + ey * ey;
			if (d2 > range2) continue;
			float el = sqrtf(d2);
			if (el < 1.0f) el = 1.0f;
			if ((ex / el) * ux + (ey / el) * uy < 0.35f) continue;
			hurtEnemy(j, dmgFinal, rolledCrit, elem, burnDps, burnDur, burnChancePct);
			if (g_statAccum[ST_KNOCKBACK] > 0.0f && enemies[j].active) {
				enemies[j].x += ux * g_statAccum[ST_KNOCKBACK];
				enemies[j].y += uy * g_statAccum[ST_KNOCKBACK];
			}
			++hits;
		}
		g_meleeWeaponIdx = -1;
		return hits > 0 ? 1 : 0;
	}

	/* RANGED: uno o varios proyectiles (nb_projectiles, spread, piercing) */
	int spawned = 0;
	int nbP = w->nbProj + (int)g_statAccum[ST_PROJECTILES]; /* renegade: +2 */
	for (int p = 0; p < nbP && spawned < MAX_BULLETS; ++p) {
		int bIdx = -1;
		for (int i = 0; i < MAX_BULLETS; ++i)
			if (!bullets[i].active) { bIdx = i; break; }
		if (bIdx < 0) break;
		/* precisión del arma + dispersión (Taylor sin/cos, ángulo chico) */
		float accEff = w->accuracy + g_statAccum[ST_ACCURACY] / 100.0f;
		if (accEff < 0.0f) accEff = 0.0f;
		if (accEff > 1.0f) accEff = 1.0f;
		float j = ((rand() / (float)RAND_MAX) - 0.5f) *
			((1.0f - accEff) * 1.4f + w->spread);
		float cj = 1.0f - j * j * 0.5f;
		float sj = j - j * j * j / 6.0f;
		float ax = ux * cj - uy * sj, ay = ux * sj + uy * cj;
		Bullet &b = bullets[bIdx];
		b.active = 1;
		b.hits = (w->piercing > 0 ? w->piercing : 1) + (int)g_statAccum[ST_PIERCING];
		if (b.hits < 1) b.hits = 1;
		b.lastHit = -1;
		b.x = playerX + ax * 32.0f;
		b.y = playerY + ay * 32.0f;
		b.vx = ax * (float)w->projSpeed;
		b.vy = ay * (float)w->projSpeed;
		b.damage = (float)dmgFinal;
		b.burnDps = burnDps; b.burnDur = burnDur; b.burnChance = burnChancePct;
		b.isCrit = rolledCrit; b.elem = elem;
		b.bounce = (int)g_statAccum[ST_BOUNCE];
		b.lifesteal = (int)g_pendingLifesteal;
		b.hitCount = 0;
		b.explodeR = explosionRadiusFor(w);
		++spawned;
	}
	return spawned;
}

/* Carga (o recarga) los assets de las armas equipadas en la arena GAME. */
static void loadWeaponAssets(void)
{
	for (int s = 0; s < 6; ++s) {
		memset(&gameAssets.wspr[s], 0, sizeof(TextureAsset));
		memset(&gameAssets.wicon[s], 0, sizeof(TextureAsset));
	}
	for (int s = 0; s < wSlotCount && s < 6; ++s) {
		char nm[40];
		const char *key = kGenWeapons[wSlotWeapon[s]].key;
		snprintf(nm, sizeof(nm), "wp_%s", key);
		assetsLoadNamed(nm, &gameAssets.wspr[s]);
		snprintf(nm, sizeof(nm), "wi_%s", key);
		assetsLoadNamed(nm, &gameAssets.wicon[s]);
	}
	/* sprite del personaje elegido (su ícono) */
	memset(&gameAssets.skin, 0, sizeof(TextureAsset));
	if (selCharacter < kGenCharacterCount) {
		char snm[40];
		snprintf(snm, sizeof(snm), "pl_%s", kGenCharacters[selCharacter].key);
		assetsLoadNamed(snm, &gameAssets.skin);
	}
	/* mascota activa */
	memset(&gameAssets.pet, 0, sizeof(TextureAsset));
	if (petActive) {
		char pnm[40];
		snprintf(pnm, sizeof(pnm), "pt_%s", kGenPets[petCursor].key);
		assetsLoadNamed(pnm, &gameAssets.pet);
	}
}

/* Iconos de armas tier1 para el selector (escena SCENE_WEAPONS). */
static void loadSelWeaponIcons(void)
{
	for (int i = 0; i < 128; ++i)
		memset(&gameAssets.wsicon[i], 0, sizeof(TextureAsset));
	g_tier1Count = 0;
	for (int i = 0; i < kGenWeaponCount && g_tier1Count < 128; ++i)
		if (kGenWeapons[i].tier == 1 && charAllowsWeaponType(&kGenWeapons[i]))
			g_tier1[g_tier1Count++] = i;
	if (g_tier1Count == 0) /* salvaguarda */
		for (int i = 0; i < kGenWeaponCount && g_tier1Count < 128; ++i)
			if (kGenWeapons[i].tier == 1)
				g_tier1[g_tier1Count++] = i;
	/* cursor en el arma del personaje elegido */
	weaponCursor = 0;
	if (selCharacter < kGenCharacterCount) {
		int want = kGenCharacters[selCharacter].startWeapon;
		for (int i = 0; i < g_tier1Count; ++i)
			if (g_tier1[i] == want) { weaponCursor = i; break; }
	}
	for (int i = 0; i < g_tier1Count; ++i) {
		char nm[40];
		snprintf(nm, sizeof(nm), "ws_%s", kGenWeapons[g_tier1[i]].key);
		assetsLoadNamed(nm, &gameAssets.wsicon[i]);
	}
}

/* Iconos de mascotas (escena SCENE_PET). */
static void loadPetIcons(void)
{
	for (int i = 0; i < 16; ++i)
		memset(&gameAssets.pticon[i], 0, sizeof(TextureAsset));
	for (int i = 0; i < kGenPetCount && i < 16; ++i) {
		char nm[40];
		snprintf(nm, sizeof(nm), "pt_%s", kGenPets[i].key);
		assetsLoadNamed(nm, &gameAssets.pticon[i]);
	}
}

/* Iconos de personaje: solo la pagina visible (32 = 4 filas x 8) porque
 * los 73 juntos (~300 KB) no caben en el arena. Se recarga al desplazarse. */
static int g_charPageFirst = -1;
static void loadCharPage(int first)
{
	assetsCharPageBegin();
	for (int i = 0; i < 80; ++i)
		memset(&gameAssets.cicon[i], 0, sizeof(TextureAsset));
	for (int i = first; i < first + 32 && i < kGenCharacterCount && i < 80; ++i) {
		char nm[40];
		snprintf(nm, sizeof(nm), "ci_%s", kGenCharacters[i].key);
		assetsLoadNamed(nm, &gameAssets.cicon[i]);
	}
	g_charPageFirst = first;
}


/* Recompensa de una caja (process_item_box): item aleatorio del tier de
 * la caja (UNCOMMON->II, LEGENDARY->IV) o arma si survivor tiene
 * effect_crate_give_weapon. Tiers PS1: items 0..3, armas 1..4. */
static void grantBoxReward(int boxTier)
{
	if (g_statAccum[ST_CRATE_GIVE_WEAPON] > 0.0f) {
		int wt = boxTier >= 4 ? 4 : 2;
		int cand[256];
		int nc = 0;
		for (int i = 0; i < kGenWeaponCount && nc < 256; ++i)
			if (kGenWeapons[i].tier == wt) cand[nc++] = i;
		if (nc == 0) return;
		int idx = cand[rand() % nc];
		const WeaponDef *w = &kGenWeapons[idx];
		for (int sl = 0; sl < wSlotCount; ++sl) {
			const WeaponDef *eq = &kGenWeapons[wSlotWeapon[sl]];
			if (eq->tier == w->tier && strcmp(eq->key, w->key) == 0) {
				int nx = kGenFindWeapon(w->key, w->tier + 1);
				if (nx >= 0) { wSlotWeapon[sl] = nx; statsRefresh(); }
				return;
			}
		}
		if (wSlotCount < maxSlotsNow()) {
			wSlotTimer[wSlotCount] = 0.0f;
			wSlotSwing[wSlotCount] = 0.0f;
			wSlotWeapon[wSlotCount++] = idx;
			statsRefresh();
		}
		platformLog("TRACE caja: arma %s tier %d\n", w->key, wt);
		return;
	}
	int it = boxTier >= 4 ? 3 : 1;
	int cand[256];
	int nc = 0;
	for (int i = 0; i < kGenItemCount && nc < 256; ++i) {
		const ItemDef &d = kGenItems[i];
		if (d.tier != it) continue;
		if (d.maxNb >= 0 && ownedItems[i] >= d.maxNb) continue;
		cand[nc++] = i;
	}
	if (nc == 0) return;
	int idx = cand[rand() % nc];
	ownedItems[idx]++;
	const ItemDef &item = kGenItems[idx];
	for (int e = 0; e < item.effCount; ++e)
		statsApplyEffectDef(&kGenEffects[item.effOff + e]);
	statsRefresh();
	platformLog("TRACE caja: item %s tier %d\n", item.id, it);
}

/* Recoge un material: oro + xp + efectos. Devuelve1 si sube de nivel. */
static int collectPickup(Pickup &p)
{
	p.active = 0;
	if (p.type == 2) { /* caja de botín */
		grantBoxReward(p.value);
		return 0;
	}
	if (p.type == 1) {
		/* fruta: cura al instante (+ en el tiempo con Jerky) y, con
		 * Spicy Sauce, explota alrededor del jugador */
		/* druid: la fruta envenena a los enemigos cercanos */
		if (g_statAccum[ST_POISONED_FRUIT] > 0.0f &&
		    (rand() % 100) < (int)g_statAccum[ST_POISONED_FRUIT]) {
			for (int i = 0; i < MAX_ENEMIES; ++i) {
				if (!enemies[i].active) continue;
				float dx = enemies[i].x - playerX, dy = enemies[i].y - playerY;
				if (dx * dx + dy * dy > 90.0f * 90.0f) continue;
				float pd = 6.0f + g_statAccum[ST_ELEMENTAL_DAMAGE];
				if (pd > enemies[i].burnDps) enemies[i].burnDps = pd;
				if (enemies[i].burnTime < 3.0f) enemies[i].burnTime = 3.0f;
			}
		}
		float heal = 1.0f + g_statAccum[ST_CONSUMABLE_HEAL];
		if (!canHealNow()) heal = 0.0f; /* ghost: sin curación */
		if (g_statAccum[ST_CONSUMABLE_HEAL_PERCENT] > 0.0f)
			heal += playerMaxHp * g_statAccum[ST_CONSUMABLE_HEAL_PERCENT] / 100.0f;
		if (heal < 1.0f && canHealNow()) heal = 1.0f;
		if (playerHp >= playerMaxHp) statsTempOnConsumableMax();
		{
			float hpBeforeHeal = playerHp;
			playerHp += heal;
			if (playerHp > playerMaxHp) playerHp = playerMaxHp;
			if (playerHp > hpBeforeHeal) triggerStatDamages(2);
		}
		if (canHealNow() && g_statAccum[ST_CONSUMABLE_HEAL_OVER_TIME] > 0.0f) {
			healBuffT = 4.0f;
			healBuffDps = g_statAccum[ST_CONSUMABLE_HEAL_OVER_TIME] * 0.5f;
		}
		if (g_statAccum[ST_EXPLODE_ON_CONSUMABLE] > 0.0f ||
		    g_statAccum[ST_EXPLODE_ON_CONSUMABLE_BURNING] > 0.0f)
			explodeAt(playerX, playerY, 80.0f + g_statAccum[ST_EXPLOSION_SIZE],
			          10.0f + g_statAccum[ST_EXPLOSION_DAMAGE]);
		return 0;
	}
	gold += p.value;
	triggerStatDamages(1);
	if (g_statAccum[ST_DOUBLE_GOLD_CHANCE] > 0.0f &&
	    (rand() % 100) < (int)g_statAccum[ST_DOUBLE_GOLD_CHANCE])
		gold += p.value;
	if (canHealNow() && g_statAccum[ST_HEAL_ON_GOLD] > 0.0f && playerHp < playerMaxHp) {
		playerHp += g_statAccum[ST_HEAL_ON_GOLD];
		if (playerHp > playerMaxHp) playerHp = playerMaxHp;
		triggerStatDamages(2);
	}
	/* recoger oro recarga las armas (item) */
	if (g_statAccum[ST_RELOAD_ON_GOLD] > 0.0f) {
		float f = 1.0f - g_statAccum[ST_RELOAD_ON_GOLD] / 100.0f;
		if (f < 0.1f) f = 0.1f;
		for (int s2 = 0; s2 < wSlotCount; ++s2) wSlotTimer[s2] *= f;
	}
	currentXp += (float)p.value * g_derived.xpMult;
	while (currentXp >= (float)nextLevelXp()) {
		currentXp -= (float)nextLevelXp();
		++level;
		statsApplyOnLevelUp();
		statsRefresh();
		if (g_statAccum[ST_NO_LEVEL_UPGRADES] > 0.0f) {
			/* droid: sin pantalla de mejoras; +1 HP máx y piezas (oro) */
			statsApplyEffect("stat_max_hp", 1, 0);
			statsRefresh();
			gold += 5;
			continue;
		}
		upgradeSelection = 0;
		generateLevelUpOffers();
		screen = SCREEN_LEVELUP;
		return 1;
	}
	return 0;
}

static void spawnAgroBullet(float x, float y, float tx, float ty, float speed,
                            float dmg, int pierce, float burnDps, float burnDur,
                            float explodeR, int isCrit)
{
	for (int i = 0; i < MAX_BULLETS; ++i) {
		Bullet &b = bullets[i];
		if (b.active) continue;
		float dx = tx - x, dy = ty - y;
		float d = sqrtf(dx * dx + dy * dy);
		if (d < 0.1f) return;
		b.active = 1;
		b.hits = pierce;
		b.lastHit = -1;
		b.x = x; b.y = y;
		b.vx = dx / d * speed; b.vy = dy / d * speed;
		b.damage = dmg;
		b.burnDps = burnDps; b.burnDur = burnDur;
		b.burnChance = burnDps > 0.0f ? 100 : 0;
		b.isCrit = isCrit; b.elem = burnDps > 0.0f ? 1 : 0;
		b.bounce = 0; b.hitCount = 0; b.explodeR = explodeR; b.lifesteal = 0;
		return;
	}
}

/* Fase 3b-5: tick de explosiones FX, charcos, aura, campana, minas y
 * el comportamiento de las estructuras de la oleada. */
static void updateStructures(float dt)
{
	if (slowT > 0.0f) slowT -= dt;
	if (bellCd > 0.0f) bellCd -= dt;
	if (healBuffT > 0.0f) {
		healBuffT -= dt;
		playerHp += healBuffDps * dt;
		if (playerHp > playerMaxHp) playerHp = playerMaxHp;
	}
	for (int i = 0; i < MAX_EXPLOSION_FX; ++i) {
		if (!explosionFx[i].active) continue;
		explosionFx[i].t += dt * 3.0f;
		if (explosionFx[i].t >= 1.0f) explosionFx[i].active = 0;
	}
	for (int i = 0; i < MAX_PUDDLES; ++i) {
		Puddle &p = puddles[i];
		if (!p.active) continue;
		p.t -= dt;
		if (p.t <= 0.0f) { p.active = 0; continue; }
		for (int j = 0; j < MAX_ENEMIES; ++j) {
			Enemy &e = enemies[j];
			if (!e.active) continue;
			float dx = e.x - p.x, dy = e.y - p.y;
			float rr = p.radius + e.radius;
			if (dx * dx + dy * dy > rr * rr) continue;
			if (p.dps > e.burnDps) e.burnDps = p.dps;
			if (e.burnTime < 0.6f) e.burnTime = 0.6f;
		}
	}
	/* aura de knockback (Lantern): empuja cada 1 s */
	auraT -= dt;
	if (auraT <= 0.0f) {
		auraT = 1.0f;
		if (g_statAccum[ST_KNOCKBACK_AURA] > 0.0f) {
			float push = g_statAccum[ST_KNOCKBACK_AURA] * 3.0f;
			for (int j = 0; j < MAX_ENEMIES; ++j) {
				Enemy &e = enemies[j];
				if (!e.active) continue;
				float dx = e.x - playerX, dy = e.y - playerY;
				float d2 = dx * dx + dy * dy;
				if (d2 > 130.0f * 130.0f || d2 < 0.01f) continue;
				float d = sqrtf(d2);
				e.x += dx / d * push;
				e.y += dy / d * push;
			}
		}
	}
	/* campana: explosion al bajar de mitad de vida (Sunken Bell) */
	if (g_statAccum[ST_EXPLODE_WHEN_BELOW_HP] > 0.0f && bellCd <= 0.0f &&
	    playerMaxHp > 0.0f && playerHp < 0.5f * playerMaxHp) {
		explodeAt(playerX, playerY, 90.0f + g_statAccum[ST_EXPLOSION_SIZE],
		          10.0f + g_statAccum[ST_EXPLOSION_DAMAGE]);
		bellCd = 5.0f;
	}
	/* landmines: una mina nueva cada 12 s cerca del jugador */
	if (itemOwnedCount("landmines") > 0) {
		mineTimer -= dt;
		if (mineTimer <= 0.0f) {
			mineTimer = 12.0f;
			int activeMines = 0;
			for (int i = 0; i < MAX_STRUCTURES; ++i)
				if (structures[i].active && structures[i].type == STR_MINE) ++activeMines;
			int mineCap = itemOwnedCount("landmines") * 2;
			if (mineCap > 8) mineCap = 8;
			if (activeMines < mineCap) {
				float x = playerX + (float)(rand() % 401) - 200.0f;
				float y = playerY + (float)(rand() % 301) - 150.0f;
				if (x < 40.0f) x = 40.0f;
				if (x > 1240.0f) x = 1240.0f;
				if (y < 100.0f) y = 100.0f;
				if (y > 680.0f) y = 680.0f;
				spawnStructureAt(STR_MINE, x, y);
			}
		}
	}
	float structAspd = 1.0f + g_statAccum[ST_STRUCTURE_ATTACK_SPEED] / 100.0f;
	float eng = g_statAccum[ST_ENGINEERING];
	for (int i = 0; i < MAX_STRUCTURES; ++i) {
		Structure &s = structures[i];
		if (!s.active) continue;
		if (s.type == STR_TREE) {
			s.fruitT -= dt;
			if (s.fruitT <= 0.0f) {
				s.fruitT = 7.0f;
				spawnFruitAt(s.x + 14.0f, s.y + 16.0f);
				if (g_statAccum[ST_ONE_SHOT_TREES] > 0.0f) s.active = 0;
			}
			continue;
		}
		if (s.type == STR_MINE) {
			int boom = 0;
			for (int j = 0; j < MAX_ENEMIES; ++j) {
				if (!enemies[j].active) continue;
				float dx = enemies[j].x - s.x, dy = enemies[j].y - s.y;
				if (dx * dx + dy * dy < 30.0f * 30.0f) { boom = 1; break; }
			}
			if (boom) {
				s.active = 0;
				explodeAt(s.x, s.y, 70.0f + g_statAccum[ST_EXPLOSION_SIZE],
				          10.0f + eng * 0.5f + g_statAccum[ST_EXPLOSION_DAMAGE]);
			}
			continue;
		}
		if (s.type == STR_BOT) {
			float dx = playerX - 44.0f - s.x, dy = playerY + 30.0f - s.y;
			float d = sqrtf(dx * dx + dy * dy);
			if (d > 50.0f) { s.x += dx / d * 200.0f * dt; s.y += dy / d * 200.0f * dt; }
		} else if (s.type == STR_WASP) {
			s.angle += dt;
			float dir = ((int)(s.angle / 3.0f) % 2 == 0) ? 1.0f : -1.0f;
			float dx = playerX + dir * 70.0f - s.x;
			float dy = playerY - 40.0f - s.y;
			float d = sqrtf(dx * dx + dy * dy);
			if (d > 10.0f) { s.x += dx / d * 260.0f * dt; s.y += dy / d * 260.0f * dt; }
		}
		if (s.type == STR_TURRET_HEAL) {
			s.cooldown -= dt;
			if (s.cooldown <= 0.0f) {
				float dx = playerX - s.x, dy = playerY - s.y;
				if (dx * dx + dy * dy < 230.0f * 230.0f && playerHp < playerMaxHp) {
					s.cooldown = 3.0f / (structAspd > 0.1f ? structAspd : 0.1f);
					playerHp += 1.0f;
					if (playerHp > playerMaxHp) playerHp = playerMaxHp;
					triggerStatDamages(2);
				} else {
					s.cooldown = 0.3f;
				}
			}
			continue;
		}
		float range = 260.0f, baseCd = 1.1f, baseDmg = 5.0f;
		int pierce = 1;
		float burnDps = 0.0f, burnDur = 0.0f, explodeR = 0.0f;
		switch (s.type) {
			case STR_TURRET: range = 275.0f; baseCd = 1.1f; baseDmg = 5.0f; break;
			case STR_TREE_TURRET: range = 260.0f; baseCd = 1.3f; baseDmg = 4.0f; break;
			case STR_BOT: range = 230.0f; baseCd = 1.0f; baseDmg = 4.0f; break;
			case STR_WASP: range = 240.0f; baseCd = 0.8f; baseDmg = 3.0f; break;
			case STR_TURRET_FLAME:
				range = 200.0f; baseCd = 0.5f; baseDmg = 2.0f;
				burnDps = 3.0f; burnDur = 2.0f; break;
			case STR_TURRET_LASER:
				range = 320.0f; baseCd = 1.7f; baseDmg = 12.0f; pierce = 99; break;
			case STR_TURRET_ROCKET:
				range = 300.0f; baseCd = 1.8f; baseDmg = 6.0f; explodeR = 55.0f; break;
			default: continue;
		}
		s.cooldown -= dt;
		if (s.cooldown > 0.0f) continue;
		int target = -1;
		float best = range * range;
		for (int j = 0; j < MAX_ENEMIES; ++j) {
			if (!enemies[j].active) continue;
			float dx = enemies[j].x - s.x, dy = enemies[j].y - s.y;
			float d2 = dx * dx + dy * dy;
			if (d2 <= best) { best = d2; target = j; }
		}
		if (target < 0) { s.cooldown = 0.1f; continue; }
		float cd = baseCd / (structAspd > 0.1f ? structAspd : 0.1f);
		if (cd < 0.15f) cd = 0.15f;
		s.cooldown = cd;
		float dmg = baseDmg + eng;
		int isCrit = 0;
		if (g_statAccum[ST_STRUCTURES_CAN_CRIT] > 0.0f &&
		    (rand() % 100) < g_derived.critChance) {
			dmg *= g_derived.critMult;
			isCrit = 1;
		}
		spawnAgroBullet(s.x, s.y, enemies[target].x, enemies[target].y,
		                520.0f, dmg, pierce, burnDps, burnDur, explodeR, isCrit);
	}
}

static void updateGame(float dt)
{
	if (screen != SCREEN_PLAY) return;
	{
		static int once = 0;
		if (!once) { once = 1; platformLog("TRACE updateGame1\n"); }
	}
	runTime -= dt;
	if (runTime <= 0.0f) { runTime = 0.0f; endWave(); return; }
	waveElapsed += dt;
	if (playerInvincibility > 0.0f) playerInvincibility -= dt;

	float mx = 0.0f, my = 0.0f;
	{
		/* Joystick izquierdo analógico: zona muerta radial del 20% y
		 * velocidad proporcional a la inclinación (suave = lento,
		 * a fondo = velocidad plena, diagonales incluidas). */
		float sx = curPad.stickX / 127.0f;
		float sy = curPad.stickY / 127.0f;
		float slen = sqrtf(sx * sx + sy * sy);
		if (slen > 0.20f) {
			float mag = (slen - 0.20f) / 0.80f;
			if (mag > 1.0f) mag = 1.0f;
			mx = sx / slen * mag;
			my = sy / slen * mag;
		}
	}
	if (curPad.left) mx = -1.0f;
	if (curPad.right) mx = 1.0f;
	if (curPad.up) my = -1.0f;
	if (curPad.down) my = 1.0f;
	float mlen = sqrtf(mx * mx + my * my);
	if (mlen > 1.0f) { mx /= mlen; my /= mlen; }
	playerMoving = mlen > 0.12f;
	if (playerMoving && !wasPlayerMoving) playerMoveTime = 0.0f;
	if (!playerMoving && wasPlayerMoving) playerIdleTime = 0.0f;
	if (playerMoving) playerMoveTime += dt;
	else playerIdleTime += dt;
	wasPlayerMoving = playerMoving;
	if (statsTickTemp(dt, playerMoving ? 1 : 0, playerHp, playerMaxHp, &gold)) {
		playerMaxHp = g_derived.maxHp;
		if (playerHp > playerMaxHp) playerHp = playerMaxHp;
		playerSpeed = g_derived.speed;
		playerArmor = (float)g_derived.armor;
	}
	playerX += mx * playerSpeed * dt;
	playerY += my * playerSpeed * dt;
	if (playerX < 45.0f) playerX = 45.0f;
	if (playerX > 1235.0f) playerX = 1235.0f;
	if (playerY < 112.0f) playerY = 112.0f;
	if (playerY > 672.0f) playerY = 672.0f;
	applyHoles(playerX, playerY, 16.0f);

	/* Cámara: sigue al jugador con suavizado, tope a los bordes del mundo. */
	{
		float tx = playerX * 0.5f - 160.0f;
		float ty = playerY * 0.5f - 120.0f;
		if (tx < 0.0f) tx = 0.0f;
		if (tx > 640.0f) tx = 640.0f;
		if (ty < 0.0f) ty = 0.0f;
		if (ty > 240.0f) ty = 240.0f;
		float k = dt * 8.0f;
		if (k > 1.0f) k = 1.0f;
		camXf += (tx - camXf) * k;
		camYf += (ty - camYf) * k;
		g_camX = (int)(camXf + 0.5f);
		g_camY = (int)(camYf + 0.5f);
		if (shakeT > 0) {
			--shakeT;
			g_camX += (rand() % 5) - 2;
			g_camY += (rand() % 5) - 2;
		}
	}

	/* Spawns: timeline real de grupos (wave_manager + entity_spawner)
	 * + tope progresivo de vivos: oleada1 =8, oleada2 =12, ... oleada9+ =40. */
	int aliveCap = 4 + waveNumber * 4;
	if (aliveCap > MAX_ENEMIES) aliveCap = MAX_ENEMIES;
	int alive = 0;
	for (int i = 0; i < MAX_ENEMIES; ++i)
		if (enemies[i].active) alive++;
	WaveSpawnEvent events[WAVES_MAX_EVENTS];
	int eventCount = wavesTick(dt, events, WAVES_MAX_EVENTS);
	for (int k = 0; k < eventCount; ++k)
		for (int c = 0; c < events[k].count; ++c) {
			if (alive >= aliveCap) break;
			spawnEnemy(events[k].enemyId, events[k].isBoss ? 2 : 0);
			alive++;
		}

	/* spawns diferidos: elite programada, horda, extras (lote 3) */
	for (int i = g_pendingCount - 1; i >= 0; --i) {
		PendingSpawn &ps = g_pending[i];
		ps.t -= dt;
		if (ps.t > 0.0f) continue;
		int id = ps.enemyId >= 0 ? ps.enemyId : randomPoolElite();
		int spawned = 0;
		while (spawned < ps.count && alive < aliveCap && id >= 0) {
			if (!spawnEnemy(id, ps.kind)) break;
			++alive;
			++spawned;
		}
		if (spawned >= ps.count || id < 0) {
			g_pending[i] = g_pending[g_pendingCount - 1];
			--g_pendingCount;
		} else {
			ps.count -= spawned;
			ps.t = 0.25f; /* reintentar cuando baje la presión */
		}
	}

	for (int s = 0; s < wSlotCount; ++s) {
		if (wSlotSwing[s] > 0.0f) wSlotSwing[s] -= dt;
		wSlotTimer[s] -= dt;
		if (wSlotTimer[s] <= 0.0f) {
			if (fireWeapon(s) > 0)
				wSlotTimer[s] = weaponCooldown(&kGenWeapons[wSlotWeapon[s]]);
			else
				wSlotTimer[s] = 0.15f; /* sin objetivo: reintenta en un rato */
		}
	}

	/* mascota: sigue al jugador con retardo */
	if (petActive) {
		float ptx = playerX - 44.0f, pty = playerY + 30.0f;
		float k = dt * 5.0f;
		if (k > 1.0f) k = 1.0f;
		petX += (ptx - petX) * k;
		petY += (pty - petY) * k;
	}

	/* Efecto lose_hp_per_second: drena vida cada segundo (puede matar). */
	if (g_statAccum[ST_LOSE_HP_PER_SECOND] > 0.0f) {
		static float drainAcc = 0.0f;
		drainAcc += g_statAccum[ST_LOSE_HP_PER_SECOND] * dt;
		while (drainAcc >= 1.0f) {
			drainAcc -= 1.0f;
			playerHp -= 1.0f;
			if (playerHp <= 0.0f) {
				playerHp = 0.0f; won = 0; endT = 0; screen = SCREEN_END;
				platformLog("TRACE muerte por lose_hp_per_second\n");
				return;
			}
		}
	}

	/* Regeneración de vida (timer = f(stat_hp_regeneration)). */
	if (g_derived.hpRegenTimer > 0.0f) {
		regenTimer -= dt;
		if (regenTimer <= 0.0f) {
			regenTimer = g_derived.hpRegenTimer;
			if (canHealNow() && playerHp < playerMaxHp) { playerHp += 1.0f; triggerStatDamages(2); }
		}
	}

	updateStructures(dt);

	for (int i = 0; i < MAX_ENEMIES; ++i) {
		Enemy &e = enemies[i];
		if (!e.active) continue;
		if (e.flashT > 0.0f) { e.flashT -= dt; if (e.flashT < 0.0f) e.flashT = 0.0f; }
		if (e.burnTime > 0.0f) {
			e.burnTime -= dt;
			float dps = e.burnDps;
			if (g_statAccum[ST_BURNING_ENEMY_HP_PERCENT] > 0.0f)
				dps += e.maxHp * g_statAccum[ST_BURNING_ENEMY_HP_PERCENT] / 100.0f * 0.25f;
			e.hp -= dps * dt;
			if (e.hp <= 0.0f) { killEnemy(i, 0, 1); continue; }
		}
		float dx = playerX - e.x, dy = playerY - e.y;
		float d = sqrtf(dx * dx + dy * dy);
		float spd = e.speed * (slowT > 0.0f ? 0.55f : 1.0f);
		if (d > 0.1f) { e.x += dx / d * spd * dt; e.y += dy / d * spd * dt; }
		applyHoles(e.x, e.y, e.radius);
		/* los enemigos danan los arboles por contacto */
		for (int si = 0; si < MAX_STRUCTURES; ++si) {
			Structure &st = structures[si];
			if (!st.active || st.type != STR_TREE) continue;
			float tdx = st.x - e.x, tdy = st.y - e.y;
			if (tdx * tdx + tdy * tdy > 30.0f * 30.0f) continue;
			st.hp -= e.damage * dt;
			if (st.hp <= 0.0f) {
				st.active = 0;
				spawnFruitAt(st.x, st.y);
				if (g_statAccum[ST_ONE_SHOT_TREES] > 0.0f) {
					for (int pk = 0; pk < MAX_PICKUPS; ++pk) {
						if (pickups[pk].active) continue;
						pickups[pk].active = 1; pickups[pk].type = 0;
						pickups[pk].x = st.x; pickups[pk].y = st.y;
						pickups[pk].value = 5; break;
					}
				}
			}
			break;
		}

		/* Enemigos a distancia: proyectil hacia el jugador cada attack_cd. */
		if (e.shooting) {
			e.shootT -= dt;
			if (e.shootT <= 0.0f) {
				e.shootT = e.shootCd;
				if (d > 1.0f) {
					for (int k = 0; k < 10; ++k) {
						if (ebullets[k].active) continue;
						ebullets[k].active = 1;
						ebullets[k].x = e.x;
						ebullets[k].y = e.y;
						ebullets[k].vx = dx / d * 380.0f;
						ebullets[k].vy = dy / d * 380.0f;
						ebullets[k].damage = e.damage;
						break;
					}
				}
			}
		}

		/* Contacto: dodge (tope60%) → armadura plana → daño. */
		if (d < e.radius + 9.0f && playerInvincibility <= 0.0f) {
			int dmg = (int)e.damage;
			if (dmg < 1) dmg = 1;
			if (g_derived.dodgeCap > 0 && (rand() % 100) < g_derived.dodgeCap) {
				dmg = 0;
				onPlayerDodge(i);
			} else {
				dmg -= g_derived.armor;
				if (dmg < 1) dmg = 1;
			}
			playerInvincibility = 0.3f + g_statAccum[ST_HIT_PROTECTION];
			if (playerInvincibility > 2.0f) playerInvincibility = 2.0f;
			if (optShake) shakeT = 8;
			if (dmg > 0) {
				if (g_statAccum[ST_DIE_IN_ONE_HIT] > 0.0f) {
					playerHp = 0.0f; /* wounded: cualquier golpe mata */
				} else {
					if (g_statAccum[ST_MATERIALS_AS_HEALTH] > 0.0f && gold > 0) {
						int pay = gold < dmg ? gold : dmg;
						gold -= pay; dmg -= pay;
					}
					if (dmg > 0) { playerHp -= (float)dmg; statsTempOnHit(); }
				}
				if (playerHp <= 0.0f) { playerHp = 0.0f; won = 0; endT = 0; shakeT = 0; screen = SCREEN_END; return; }
			}
		}
	}

	/* Proyectiles enemigos. */
	for (int i = 0; i < 10; ++i) {
		EnemyBullet &b = ebullets[i];
		if (!b.active) continue;
		b.x += b.vx * dt;
		b.y += b.vy * dt;
		if (b.x < -20 || b.x > 1300 || b.y < 80 || b.y > 740) { b.active = 0; continue; }
		float dx = b.x - playerX, dy = b.y - playerY;
		if (dx * dx + dy * dy < 20.0f * 20.0f && playerInvincibility <= 0.0f) {
			b.active = 0;
			int dmg = (int)b.damage;
			if (dmg < 1) dmg = 1;
			if (g_derived.dodgeCap > 0 && (rand() % 100) < g_derived.dodgeCap) {
				dmg = 0;
				onPlayerDodge(-1);
			} else {
				dmg -= g_derived.armor;
				if (dmg < 1) dmg = 1;
			}
			playerInvincibility = 0.3f + g_statAccum[ST_HIT_PROTECTION];
			if (playerInvincibility > 2.0f) playerInvincibility = 2.0f;
			if (optShake) shakeT = 8;
			if (dmg > 0) {
				if (g_statAccum[ST_DIE_IN_ONE_HIT] > 0.0f) {
					playerHp = 0.0f; /* wounded: cualquier golpe mata */
				} else {
					if (g_statAccum[ST_MATERIALS_AS_HEALTH] > 0.0f && gold > 0) {
						int pay = gold < dmg ? gold : dmg;
						gold -= pay; dmg -= pay;
					}
					if (dmg > 0) { playerHp -= (float)dmg; statsTempOnHit(); }
				}
				if (playerHp <= 0.0f) { playerHp = 0.0f; won = 0; endT = 0; shakeT = 0; screen = SCREEN_END; return; }
			}
		}
	}

	for (int i = 0; i < MAX_BULLETS; ++i) {
		Bullet &b = bullets[i];
		if (!b.active) continue;
		float oldX = b.x, oldY = b.y;
		b.x += b.vx * dt; b.y += b.vy * dt;
		if (b.x < -10 || b.x > 1290 || b.y < 90 || b.y > 730) { b.active = 0; continue; }
		float segmentX = b.x - oldX, segmentY = b.y - oldY;
		float segmentLength2 = segmentX * segmentX + segmentY * segmentY;
		for (int j = 0; j < MAX_ENEMIES; ++j) {
			Enemy &e = enemies[j];
			if (!e.active) continue;
			float fromX = e.x - oldX, fromY = e.y - oldY;
			float along = segmentLength2 > 0.0f ? (fromX * segmentX + fromY * segmentY) / segmentLength2 : 0.0f;
			if (along < 0.0f) along = 0.0f;
			if (along > 1.0f) along = 1.0f;
			float dx = oldX + along * segmentX - e.x;
			float dy = oldY + along * segmentY - e.y;
			float hit = (float)(e.size + 6);
			if (dx * dx + dy * dy < hit * hit) {
				if (b.lastHit != j) {
					b.lastHit = j;
					if (b.isCrit && g_statAccum[ST_PIERCE_ON_CRIT] > 0.0f)
						b.hits += (int)g_statAccum[ST_PIERCE_ON_CRIT];
					--b.hits;
					float bd = b.damage;
					if (b.hitCount >= 1)
						bd *= 1.0f + g_statAccum[ST_PIERCING_DAMAGE] / 100.0f;
					float hx = enemies[j].x, hy = enemies[j].y;
					g_pendingLifesteal = (float)b.lifesteal;
					hurtEnemy(j, (int)bd, b.isCrit, b.elem,
					          b.burnDps, b.burnDur, b.burnChance);
					++b.hitCount;
					if (b.explodeR > 0.0f && g_explosionDepth == 0)
						explodeAt(hx, hy, b.explodeR + g_statAccum[ST_EXPLOSION_SIZE],
						          bd * 0.5f + g_statAccum[ST_EXPLOSION_DAMAGE]);
					if (b.hits <= 0) {
						/* rebote (Ricochet): busca otro enemigo cercano */
						int bn = -1;
						float bb = 220.0f * 220.0f;
						if (b.bounce > 0) {
							for (int k2 = 0; k2 < MAX_ENEMIES; ++k2) {
								if (!enemies[k2].active || k2 == j) continue;
								float ddx = enemies[k2].x - b.x, ddy = enemies[k2].y - b.y;
								float dd2 = ddx * ddx + ddy * ddy;
								if (dd2 <= bb) { bb = dd2; bn = k2; }
							}
						}
						if (bn >= 0) {
							float ddx = enemies[bn].x - b.x, ddy = enemies[bn].y - b.y;
							float dd = sqrtf(ddx * ddx + ddy * ddy);
							float sp2 = sqrtf(b.vx * b.vx + b.vy * b.vy);
							if (dd > 0.1f && sp2 > 0.1f) {
								b.vx = ddx / dd * sp2; b.vy = ddy / dd * sp2;
								b.bounce--; b.hits = 1; b.lastHit = -1;
							} else b.active = 0;
						} else b.active = 0;
					}
					/* knockback del item: empuja en la dirección de la bala */
					if (g_statAccum[ST_KNOCKBACK] > 0.0f && enemies[j].active) {
						float bl = sqrtf(b.vx * b.vx + b.vy * b.vy);
						if (bl > 0.001f) {
							enemies[j].x += b.vx / bl * g_statAccum[ST_KNOCKBACK];
							enemies[j].y += b.vy / bl * g_statAccum[ST_KNOCKBACK];
						}
					}
				}
				break;
			}
		}
	}

	for (int i = 0; i < MAX_PICKUPS; ++i) {
		Pickup &p = pickups[i];
		if (!p.active) continue;
		float dx = playerX - p.x, dy = playerY - p.y;
		float d = sqrtf(dx * dx + dy * dy);
		float mag = 175.0f + g_statAccum[ST_GOLD_ATTRACT];
		if (d < mag && d > 0.1f) {
			p.x += dx / d * 180.0f * dt;
			p.y += dy / d * 180.0f * dt;
		}
		if (d < 26.0f) {
			/* Materiales = oro Y experiencia (main.gd add_gold + add_xp). */
			if (collectPickup(p)) return;
		} else if (petActive) {
			/* la mascota recoge los materiales a su alrededor */
			float pdx = petX - p.x, pdy = petY - p.y;
			if (pdx * pdx + pdy * pdy < 44.0f * 44.0f) {
				if (collectPickup(p)) return;
			}
		}
	}
}

/* ------------------------------------------------------------------ */
/* Fase2: stats/efectos, shop real con reroll y level-up real          */
/* ------------------------------------------------------------------ */

static const char *effectLabel(const char *key)
{
	if (!strcmp(key, "stat_damage")) return "DAMAGE";
	if (!strcmp(key, "stat_percent_damage")) return "DAMAGE";
	if (!strcmp(key, "stat_max_hp")) return "MAX HP";
	if (!strcmp(key, "stat_hp_regeneration")) return "HP REGEN";
	if (!strcmp(key, "stat_armor")) return "ARMOR";
	if (!strcmp(key, "stat_dodge")) return "DODGE";
	if (!strcmp(key, "stat_speed")) return "SPEED";
	if (!strcmp(key, "stat_melee_damage")) return "MELEE DMG";
	if (!strcmp(key, "stat_ranged_damage")) return "RANGED DMG";
	if (!strcmp(key, "stat_elemental_damage")) return "ELEMENTAL";
	if (!strcmp(key, "stat_attack_speed")) return "ATK SPEED";
	if (!strcmp(key, "stat_luck")) return "LUCK";
	if (!strcmp(key, "stat_crit_chance")) return "CRIT";
	if (!strcmp(key, "stat_crit_damage")) return "CRIT DMG";
	if (!strcmp(key, "stat_lifesteal")) return "LIFESTEAL";
	if (!strcmp(key, "stat_range")) return "RANGE";
	if (!strcmp(key, "xp_gain")) return "XP GAIN";
	if (!strcmp(key, "pickup_range")) return "PICKUP RANGE";
	if (!strcmp(key, "stat_harvesting")) return "HARVESTING";
	if (!strcmp(key, "number_of_enemies")) return "ENEMIES";
	if (!strcmp(key, "stat_engineering")) return "ENGINEERING";
	if (!strcmp(key, "knockback")) return "KNOCKBACK";
	if (!strcmp(key, "piercing")) return "PIERCING";
	if (!strcmp(key, "enemy_health")) return "ENEMY HP";
	if (!strcmp(key, "enemy_damage")) return "ENEMY DMG";
	if (!strcmp(key, "enemy_speed")) return "ENEMY SPEED";
	if (!strcmp(key, "lose_hp_per_second")) return "HP/S DRAIN";
	if (!strcmp(key, "heal_when_pickup_gold")) return "HEAL ON GOLD";
	if (!strcmp(key, "chance_double_gold")) return "DOUBLE GOLD";
	if (!strcmp(key, "hp_start_wave")) return "HP WAVE";
	if (!strcmp(key, "hp_start_next_wave")) return "HP WAVE";
	if (!strcmp(key, "gain_pct_gold_start_wave")) return "GOLD WAVE";
	if (!strcmp(key, "items_price")) return "ITEM PRICE";
	if (!strcmp(key, "free_rerolls")) return "FREE REROLL";
	if (!strcmp(key, "harvesting_growth")) return "HARVEST GROW";
	if (!strcmp(key, "instant_gold_attracting")) return "MAGNET";
	if (!strcmp(key, "explosion_damage")) return "EXPLOSION DMG";
	if (!strcmp(key, "explosion_size")) return "EXPLOSION SIZE";
	if (!strcmp(key, "explode_on_hit")) return "EXPLODE ON HIT";
	if (!strcmp(key, "explode_on_death")) return "EXPLODE ON DEATH";
	if (!strcmp(key, "explode_on_consumable")) return "EXPLODE ON EAT";
	if (!strcmp(key, "explode_on_consumable_burning")) return "EXPLODE ON EAT";
	if (!strcmp(key, "explode_when_below_hp")) return "LOW HP BOOM";
	if (!strcmp(key, "fire_explosion")) return "FIRE EXPLOSION";
	if (!strcmp(key, "fire_puddle_on_burning_death")) return "FIRE PUDDLE";
	if (!strcmp(key, "burning_cooldown_reduction")) return "BURN COOLDOWN";
	if (!strcmp(key, "burning_enemy_hp_percent_damage")) return "BURN % HP";
	if (!strcmp(key, "burning_spread")) return "BURN SPREAD";
	if (!strcmp(key, "bonus_damage_against_targets_above_hp")) return "DMG VS HEALTHY";
	if (!strcmp(key, "bonus_non_elemental_damage_against_burning_targets")) return "DMG VS BURNING";
	if (!strcmp(key, "burn_weapon")) return "BURN WEAPON";
	if (!strcmp(key, "gold_on_crit_kill")) return "GOLD ON CRIT KILL";
	if (!strcmp(key, "heal_on_crit_kill")) return "HEAL ON CRIT KILL";
	if (!strcmp(key, "heal_on_kill")) return "HEAL ON KILL";
	if (!strcmp(key, "hit_protection")) return "HIT PROTECTION";
	if (!strcmp(key, "pierce_on_crit")) return "PIERCE CRIT";
	if (!strcmp(key, "piercing_damage")) return "PIERCING DMG";
	if (!strcmp(key, "time_shift_on_hit")) return "TIME SHIFT";
	if (!strcmp(key, "knockback_aura")) return "KNOCKBACK AURA";
	if (!strcmp(key, "reload_when_pickup_gold")) return "RELOAD ON GOLD";
	if (!strcmp(key, "enemy_gold_drops") || !strcmp(key, "gold_drops")) return "GOLD DROPS";
	if (!strcmp(key, "bounce")) return "BOUNCE";
	if (!strcmp(key, "dodge_cap")) return "DODGE CAP";
	if (!strcmp(key, "damage_against_bosses")) return "DMG VS BOSSES";
	if (!strcmp(key, "structure")) return "STRUCTURE";
	if (!strcmp(key, "structure_attack_speed")) return "STRUCTURE SPEED";
	if (!strcmp(key, "structures_can_crit")) return "STRUCTURES CRIT";
	if (!strcmp(key, "tree_turrets")) return "TREE TURRETS";
	if (!strcmp(key, "trees")) return "TREES";
	if (!strcmp(key, "trees_start_wave")) return "TREES";
	if (!strcmp(key, "one_shot_trees")) return "ONE-SHOT TREES";
	if (!strcmp(key, "wandering_bot")) return "WANDERING BOT";
	if (!strcmp(key, "max_turret_count")) return "MAX TURRETS";
	if (!strcmp(key, "consumable_heal")) return "FOOD HEAL";
	if (!strcmp(key, "consumable_heal_over_time")) return "FOOD REGEN";
	if (!strcmp(key, "consumable_heal_percent")) return "FOOD HEAL %";
	if (!strcmp(key, "item_turret")) return "TURRET";
	if (!strcmp(key, "item_garden")) return "GARDEN";
	if (!strcmp(key, "item_builder_turret_0")) return "BUILDER TURRET";
	if (!strcmp(key, "stat_curse")) return "CURSE";
	if (!strcmp(key, "crate_chance")) return "CRATE CHANCE";
	if (!strcmp(key, "effect_crate_give_weapon")) return "CRATES GIVE WEAPONS";
	if (!strcmp(key, "more_horde")) return "MORE HORDES";
	if (!strcmp(key, "stronger_elites_on_kill")) return "ELITES STRONGER";
	if (!strcmp(key, "group_structures")) return "GROUP STRUCTURES";
	if (!strcmp(key, "map_size")) return "MAP SIZE";
	if (!strcmp(key, "item_steals")) return "STEALS";
	return "BONUS";
}

static int effectIsPercent(const char *key)
{
	return !strcmp(key, "stat_percent_damage") || !strcmp(key, "stat_speed") ||
	       !strcmp(key, "stat_dodge") || !strcmp(key, "stat_attack_speed") ||
	       !strcmp(key, "enemy_health") || !strcmp(key, "enemy_damage") ||
	       !strcmp(key, "enemy_speed") || !strcmp(key, "items_price") ||
	       !strcmp(key, "chance_double_gold") || !strcmp(key, "gain_pct_gold_start_wave") ||
	       !strcmp(key, "explosion_size") || !strcmp(key, "burning_cooldown_reduction") ||
	       !strcmp(key, "burning_enemy_hp_percent_damage") ||
	       !strcmp(key, "bonus_damage_against_targets_above_hp") ||
	       !strcmp(key, "piercing_damage") || !strcmp(key, "damage_against_bosses") ||
	       !strcmp(key, "structure_attack_speed") || !strcmp(key, "consumable_heal_percent") ||
	       !strcmp(key, "enemy_gold_drops") || !strcmp(key, "gold_drops");
}

static void formatEffect(char *buf, int size, const char *key, int value, int sign)
{
	int v = value;
	if (sign == 0) v = v < 0 ? -v : v;
	else if (sign == 1) v = v > 0 ? -v : v;
	snprintf(buf, size, "%+d%s %s", v, effectIsPercent(key) ? "%" : "", effectLabel(key));
}

/* Tirada de tier del shop/mejoras (item_service.get_tier_from_wave):
 * se recorre de LEGENDARY a COMMON y gana el primero que supere la tirada. */
static int rollTier(float wave, float luck)
{
	static const float odds[4][4] = {
		{ 0.0f, 1.0f,    0.0f,    1.0f  },
		{ 0.0f, 0.0f,    0.06f,   0.6f  },
		{ 2.0f, 0.0f,    0.02f,   0.25f },
		{ 6.0f, 0.0f,    0.0023f, 0.08f }
	};
	float r = rand() / (float)RAND_MAX;
	int tier = 0;
	for (int i = 3; i >= 0; --i) {
		float wb = (wave - 1.0f) - odds[i][0];
		if (wb < 0.0f) wb = 0.0f;
		float luckMul = luck >= 0.0f ? (1.0f + luck) : 1.0f / (1.0f - luck);
		float chance = odds[i][1] + wb * odds[i][2] * luckMul;
		float c = chance < odds[i][3] ? chance : odds[i][3];
		if (r <= c) { tier = i; break; }
	}
	return tier;
}

/*4 ofertas de mejora con las reglas de tier por nivel (get_upgrade_data):
 * nivel5→UNCOMMON,10/15/20→RARE, múltiplos de5→LEGENDARY. */
static void generateLevelUpOffers(void)
{
	int disp = level; /* ya incrementado al subir */
	int fixedTier = -1;
	if (disp == 5) fixedTier = 1;
	else if (disp == 10 || disp == 15 || disp == 20) fixedTier = 2;
	else if (disp > 0 && disp % 5 == 0) fixedTier = 3;
	float luck = g_statAccum[ST_LUCK] / 100.0f;

	/* baby: la "mejora" de nivel es +1 ranura de arma hasta
	 * weapon_slot_upgrades (en PS1 el tope de ranuras es 6). */
	{
		int target = (int)g_statAccum[ST_WEAPON_SLOT_UPGRADES];
		int cur = 6 + (int)g_statAccum[ST_WEAPON_SLOT];
		g_babySlotPending = (target > 0 && cur < target && cur < 6) ? 1 : 0;
		if (g_babySlotPending) {
			for (int slot = 0; slot < 4; ++slot) {
				upgradeOffers[slot] = 0;
				snprintf(upgradeOfferText[slot], sizeof(upgradeOfferText[0]),
				         "WEAPON SLOT +1");
			}
			return;
		}
	}

	for (int slot = 0; slot < 4; ++slot) {
		int tier = (fixedTier >= 0) ? fixedTier : rollTier((float)disp, luck);
		int pick = -1;
		while (tier >= 0 && pick < 0) {
			int count = 0;
			for (int u = 0; u < kGenUpgradeCount; ++u) {
				if (kGenUpgrades[u].tier != tier) continue;
				int dup = 0;
				for (int s2 = 0; s2 < slot; ++s2)
					if (upgradeOffers[s2] == u) dup = 1;
				if (dup) continue;
				count++;
				if ((rand() % count) == 0) pick = u;
			}
			if (pick < 0) tier--;
		}
		if (pick < 0) pick = slot % kGenUpgradeCount;
		upgradeOffers[slot] = pick;

		const UpgradeDef &u = kGenUpgrades[pick];
		char txt[48];
		txt[0] = 0;
		for (int e = 0; e < u.effCount && e < 2; ++e) {
			const EffectDef &ef = kGenEffects[u.effOff + e];
			char part[32];
			formatEffect(part, sizeof(part), ef.key, ef.value, ef.sign);
			if (e) strncat(txt, " ", sizeof(txt) - strlen(txt) - 1);
			strncat(txt, part, sizeof(txt) - strlen(txt) - 1);
		}
		if (!txt[0]) snprintf(txt, sizeof(txt), "%s", u.name);
		snprintf(upgradeOfferText[slot], sizeof(upgradeOfferText[0]), "%s", txt);
	}
}

static void applyUpgrade(void)
{
	if (g_babySlotPending) {
		g_babySlotPending = 0;
		g_statAccum[ST_WEAPON_SLOT] += 1.0f;
		statsRefresh();
		screen = SCREEN_PLAY;
		return;
	}
	const UpgradeDef &u = kGenUpgrades[upgradeOffers[upgradeSelection]];
	for (int e = 0; e < u.effCount; ++e) {
		const EffectDef &ef = kGenEffects[u.effOff + e];
		int v = ef.value;
		if (g_levelUpgradeMod != 0) { /* captain: mejoras reforzadas */
			float f = 1.0f + (float)g_levelUpgradeMod / 100.0f;
			v = (int)((float)ef.value * f + (ef.value >= 0 ? 0.5f : -0.5f));
		}
		statsApplyEffect(ef.key, v, ef.sign);
	}
	statsRefresh();
	screen = SCREEN_PLAY;
}

/* Precio real: max(1, base + wave + base×wave×0.1) (item_service.get_value). */
static int shopOfferWeapon[4]; /*1 = la oferta i es un arma */

static int weaponPrice(int weaponIdx)
{
	int base = kGenWeapons[weaponIdx].value;
	float p = (float)base + (float)waveNumber + (float)base * (float)waveNumber * 0.1f;
	int v = (int)p;
	float mod = 1.0f + g_statAccum[ST_WEAPONS_PRICE] / 100.0f;
	if (mod < 0.05f) mod = 0.05f;
	if (mod > 10.0f) mod = 10.0f;
	v = (int)((float)v * mod);
	return v < 1 ? 1 : v;
}

/* Pone un arma base (tier1) en la ranura de oferta;0 si no hay candidatas. */
static int shopTryWeapon(int slot)
{
	if (g_beastMaster) return 0; /* Beast Master no usa armas */
	int bases[128], nb = 0;
	for (int w = 0; w < kGenWeaponCount && nb < 128; ++w) {
		if (kGenWeapons[w].tier != 1) continue; /* solo tier1 comprable/fusionable */
		int dup = 0;
		for (int k = 0; k < 4; ++k)
			if (shopOfferWeapon[k] && shopOffers[k] == w) dup = 1;
		if (dup) continue;
		if (!charAllowsShopWeapon(&kGenWeapons[w])) continue;
		bases[nb++] = w;
	}
	if (nb == 0) return 0;
	shopOffers[slot] = bases[rand() % nb];
	shopOfferWeapon[slot] = 1;
	return 1;
}

static int itemPrice(int itemIdx)
{
	int base = kGenItems[itemIdx].price;
	float p = (float)base + (float)waveNumber + (float)base * (float)waveNumber * 0.1f;
	int v = (int)p;
	if (v < 1) v = 1;
	float mod = 1.0f + g_statAccum[ST_ITEMS_PRICE] / 100.0f;
	if (mod < 0.1f) mod = 0.1f;
	v = (int)((float)v * mod);
	return v < 1 ? 1 : v;
}

/* Reroll real: int(wave×0.75) + delta + delta×rerolls, delta=max(1,int(0.4×wave)). */
static int rerollPrice(void)
{
	if (g_statAccum[ST_FREE_REROLLS] > (float)shopRerollCount) return 0;
	int wave = waveNumber;
	int delta = (int)(0.4f * (float)wave);
	if (delta < 1) delta = 1;
	return (int)((float)wave * 0.75f) + delta + delta * shopRerollCount;
}

/* Moneda de tienda: oro normalmente; con hp_shop (demon) la moneda es la
 * vida maxima y cada compra la reduce ceil(precio/20) de forma permanente
 * (run_data.get_player_currency/remove_currency). */
static int shopHpMode(void) { return g_statAccum[ST_HP_SHOP] != 0.0f; }
static int shopCurPrice(int goldPrice) { return shopHpMode() ? (goldPrice + 19) / 20 : goldPrice; }
static int shopCanAfford(int goldPrice)
{
	return shopHpMode() ? (int)g_derived.maxHp >= shopCurPrice(goldPrice)
	                    : gold >= goldPrice;
}
static void shopPay(int goldPrice)
{
	if (shopHpMode()) {
		g_statAccum[ST_MAX_HP] -= (float)shopCurPrice(goldPrice);
		statsRefresh();
	} else gold -= goldPrice;
}

/* Al entrar a la tienda (base_shop): destroy_weapons borra todas las
 * armas; cada par upgrade_random_weapon sube un arma aleatoria elegible
 * o, si no hay ninguna (o lock_current_weapons), suma su stat. */
static void shopEntryEffects(void)
{
	int changed = 0;
	if (g_statAccum[ST_DESTROY_WEAPONS] != 0.0f && wSlotCount > 0) {
		wSlotCount = 0;
		changed = 1;
		platformLog("TRACE destroy_weapons: armas eliminadas\n");
	}
	int npairs = statsUpgRandomCount();
	for (int i = 0; i < npairs; ++i) {
		int elig[6]; int ne = 0;
		float maxTier = g_statAccum[ST_MAX_WEAPON_TIER];
		for (int sl = 0; sl < wSlotCount; ++sl) {
			const WeaponDef *w = &kGenWeapons[wSlotWeapon[sl]];
			if (kGenFindWeapon(w->key, w->tier + 1) < 0) continue;
			if (maxTier > 0.0f && (float)(w->tier + 1) > maxTier) continue;
			elig[ne++] = sl;
		}
		if (ne > 0 && g_statAccum[ST_LOCK_CURRENT_WEAPONS] == 0.0f) {
			int sl = elig[rand() % ne];
			const WeaponDef *w = &kGenWeapons[wSlotWeapon[sl]];
			wSlotWeapon[sl] = kGenFindWeapon(w->key, w->tier + 1);
			platformLog("TRACE anvil: %s -> tier %d\n", w->key, w->tier + 1);
		} else {
			int id = statsUpgRandomStat(i);
			if (id >= 0) g_statAccum[id] += statsUpgRandomValue(i);
			platformLog("TRACE anvil sin arma: stat %d += %.0f\n", id, statsUpgRandomValue(i));
		}
		changed = 1;
	}
	if (changed) statsRefresh();
}

static void shopGenerateOffers(void)
{
	float luck = g_statAccum[ST_LUCK] / 100.0f;
	for (int i = 0; i < 4; ++i) {
		if (shopBought[i] && shopOffers[i] >= 0) continue; /* comprado permanece */
		if (shopLocked[i] && shopOffers[i] >= 0) continue; /* bloqueado permanece */
		shopOffers[i] = -1;
		shopOfferWeapon[i] = 0;
		/* Reglas de armas (wiki): las2 primeras tiendas →2 armas;
		 * oleadas3-5 → al menos1 por tienda; después25% por ranura. */
		if (g_statAccum[ST_NO_WEAPON_IN_SHOP] <= 0.0f &&
		    ((waveNumber <= 2 && i < 2) ||
		     (waveNumber >= 3 && waveNumber <= 5 && i == 0) ||
		     (rand() % 100 < 25)) && shopTryWeapon(i))
			continue;
		int tier = rollTier((float)waveNumber, luck);
		while (tier >= 0 && shopOffers[i] < 0) {
			int count = 0, pick = -1;
			for (int it = 0; it < kGenItemCount; ++it) {
				const ItemDef &item = kGenItems[it];
				if (item.tier != tier) continue;
				int limit = item.maxNb > 0 ? item.maxNb : 1;
				if (ownedItems[it] >= limit) continue;
				int dup = 0;
				for (int s2 = 0; s2 < 4; ++s2)
					if (shopOffers[s2] == it) dup = 1;
				if (dup) continue;
				count++;
				if ((rand() % count) == 0) pick = it;
			}
			if (pick >= 0) shopOffers[i] = pick;
			else tier--;
		}
	}
	/* baby/arms_dealer: al menos N armas en la tienda */
	{
		int want = (int)g_statAccum[ST_MINIMUM_WEAPONS_IN_SHOP];
		int have = 0;
		for (int i = 0; i < 4; ++i) if (shopOfferWeapon[i]) ++have;
		for (int i = 0; i < 4 && have < want; ++i)
			if (!shopOfferWeapon[i] && !shopBought[i] && !shopLocked[i] && shopTryWeapon(i)) ++have;
	}
	for (int i = 0; i < 4; ++i)
		shopPrice[i] = shopOffers[i] < 0 ? 0
			: (shopOfferWeapon[i] ? weaponPrice(shopOffers[i]) : itemPrice(shopOffers[i]));
	shopIconsDirty = 1;
}

static void buyShopItem(int itemIndex)
{
	if (itemIndex < 0 || itemIndex >= 4 || shopBought[itemIndex]) return;
	int idx = shopOffers[itemIndex];
	if (idx < 0 || !shopCanAfford(shopPrice[itemIndex])) return;

	if (shopOfferWeapon[itemIndex]) {
		if (g_beastMaster) return;
		/* ARMA:2× mismo tier mismo arma → tier+1 (fusión);
		 * sin duplicado → equipar si hay ranura libre (máx6). */
		const WeaponDef *w = &kGenWeapons[idx];
		int mergeSlot = -1;
		for (int sl = 0; sl < wSlotCount; ++sl) {
			const WeaponDef *eq = &kGenWeapons[wSlotWeapon[sl]];
			if (eq->tier == w->tier && strcmp(eq->key, w->key) == 0) {
				mergeSlot = sl;
				break;
			}
		}
		int nextIdx = (mergeSlot >= 0) ? kGenFindWeapon(w->key, w->tier + 1) : -1;
		if (mergeSlot >= 0 && nextIdx < 0) return;   /* ya al tier máximo */
		if (mergeSlot >= 0 && g_statAccum[ST_MAX_WEAPON_TIER] > 0.0f &&
		    (float)(w->tier + 1) > g_statAccum[ST_MAX_WEAPON_TIER]) return;
		if (mergeSlot < 0 && wSlotCount >= maxSlotsNow()) return; /* sin ranuras */
		shopPay(shopPrice[itemIndex]);
		shopBought[itemIndex] = 1;
		shopLocked[itemIndex] = 0;
		if (mergeSlot >= 0) {
			wSlotWeapon[mergeSlot] = nextIdx; /* fusión → tier+1 */
			platformLog("TRACE fusion %s -> tier %d\n", w->key, kGenWeapons[nextIdx].tier);
		} else {
			wSlotWeapon[wSlotCount] = idx;
			wSlotTimer[wSlotCount] = 0.0f;
			wSlotSwing[wSlotCount] = 0.0f;
			++wSlotCount;
			platformLog("TRACE arma equipada %s (slots %d)\n", w->key, wSlotCount);
		}
		statsRefresh();
		return;
	}

	shopPay(shopPrice[itemIndex]);
	shopBought[itemIndex] = 1;
	shopLocked[itemIndex] = 0;
	ownedItems[idx]++;
	const ItemDef &item = kGenItems[idx];
	for (int e = 0; e < item.effCount; ++e) {
		const EffectDef &ef = kGenEffects[item.effOff + e];
		statsApplyEffectDef(&ef);
	}
	statsRefresh();
}

/* Robo en tienda (gangster): gasta un robo, posible castigo (elite la
 * oleada siguiente) y compra gratis (precio 0). Prob. de ser atrapado:
 * min(0.95, base + oleada*0.1 * precio/300 * (tier+1)*0.25). */
static void doSteal(int itemIndex)
{
	if (itemIndex < 0 || itemIndex >= 4 || shopBought[itemIndex]) return;
	if (g_shopStealsLeft <= 0) return;
	int idx = shopOffers[itemIndex];
	if (idx < 0) return;
	--g_shopStealsLeft;
	float caught = g_statAccum[ST_ITEM_STEALS_SPAWNS_ELITE] / 100.0f;
	float tierF = (float)(shopOfferWeapon[itemIndex] ? kGenWeapons[idx].tier
	                                                 : kGenItems[idx].tier + 1) * 0.25f;
	caught += ((float)waveNumber * 0.1f) * ((float)shopPrice[itemIndex] / 300.0f) * tierF;
	if (caught > 0.95f) caught = 0.95f;
	if ((rand() / (float)RAND_MAX) < caught) ++g_pendingElitesNext;
	int saved = shopPrice[itemIndex];
	shopPrice[itemIndex] = 0; /* se lo lleva gratis (value = 0) */
	buyShopItem(itemIndex);
	shopPrice[itemIndex] = saved;
}

static void doReroll(void)
{
	int price = rerollPrice();
	if (!shopCanAfford(price)) return;
	shopPay(price);
	shopRerollCount++;
	shopGenerateOffers();
}

static void continueFromShop(void)
{
	if (waveNumber < kGenWaveCount) startWave(waveNumber + 1);
	else { won = 1; endT = 0; screen = SCREEN_END; }
}

/* Menu principal: JUGAR a la izquierda; abajo AJUSTES, CREDITOS y SALIR.
 * Si hay partida guardada aparece CONTINUAR como primera opcion. */
enum MenuAction { MA_CONTINUE, MA_PLAY, MA_OPTIONS, MA_CREDITS, MA_EXIT };

static int menuCount(void) { return saveExists() ? 5 : 4; }

static const char *menuLabel(int i)
{
	static const char *withSave[5] = { "CONTINUAR", "JUGAR", "AJUSTES", "CREDITOS", "SALIR" };
	static const char *noSave[4] = { "JUGAR", "AJUSTES", "CREDITOS", "SALIR" };
	return saveExists() ? withSave[i] : noSave[i];
}

static int menuAction(int i)
{
	if (saveExists())
		return i == 0 ? MA_CONTINUE : i == 1 ? MA_PLAY : i == 2 ? MA_OPTIONS : i == 3 ? MA_CREDITS : MA_EXIT;
	return i == 0 ? MA_PLAY : i == 1 ? MA_OPTIONS : i == 2 ? MA_CREDITS : MA_EXIT;
}

static void inputFrame(const PadHeld *pad)
{
	int cross = pad->cross && !previousCross;
	int circle = pad->circle && !previousCircle;
	int start = pad->start && !previousStart;
	int select = pad->select && !previousSelect;
	int stealKey = pad->triangle && !previousTriangle;
	if (stealKey && screen == SCREEN_PLAY) g_debugHud = !g_debugHud; /* diagnostico oculto */
	/* El joystick izquierdo también navega los menús: con una
	 * inclinación clara (>=56/127) genera la misma dirección que la
	 * cruceta, con su flanco de pulsación. La cruceta sigue valiendo. */
	int heldUp = pad->up || pad->stickY < -56;
	int heldDown = pad->down || pad->stickY > 56;
	int heldLeft = pad->left || pad->stickX < -56;
	int heldRight = pad->right || pad->stickX > 56;
	int up = heldUp && !previousUp;
	int down = heldDown && !previousDown;
	int left = heldLeft && !previousLeft;
	int right = heldRight && !previousRight;
	previousCross = pad->cross ? 1 : 0;
	previousCircle = pad->circle ? 1 : 0;
	previousStart = pad->start ? 1 : 0;
	previousSelect = pad->select ? 1 : 0;
	previousTriangle = pad->triangle ? 1 : 0;
	previousUp = heldUp;
	previousDown = heldDown;
	previousLeft = heldLeft;
	previousRight = heldRight;

	if (screen == SCREEN_SPLASH1 || screen == SCREEN_SPLASH2) {
		++splashT;
		if (cross || start || splashT >= 150) {
			splashT = 0;
			screen = (screen == SCREEN_SPLASH1) ? SCREEN_SPLASH2 : SCREEN_MENU;
		}
	}
	else if (screen == SCREEN_MENU) {
		if (stealKey) g_debugHud = !g_debugHud; /* diagnostico oculto */
		int n = menuCount();
		if (up && menuSelection > 0) --menuSelection;
		if (down && menuSelection < n - 1) ++menuSelection;
		if (cross) {
			switch (menuAction(menuSelection)) {
				case MA_CONTINUE:
					if (!loadGame()) screen = SCREEN_SELECT;
					break;
				case MA_PLAY:
					screen = SCREEN_SELECT;
					break;
				case MA_OPTIONS:
					optSel = 0;
					screen = SCREEN_OPTIONS;
					break;
				case MA_CREDITS:
					screen = SCREEN_CREDITS;
					break;
				case MA_EXIT:
					running = 0;
					break;
			}
		}
	}
	else if (screen == SCREEN_OPTIONS) {
		if (up && optSel > 0) --optSel;
		if (down && optSel < 2) ++optSel;
		if (optSel == 0 && (left || right)) optMusic = !optMusic;
		if (optSel == 1 && (left || right)) optShake = !optShake;
		if (circle) screen = SCREEN_MENU;
	}
	else if (screen == SCREEN_CREDITS) {
		if (circle || cross) screen = SCREEN_MENU;
	}
	else if (screen == SCREEN_SELECT) {
		if (stealKey) g_debugHud = !g_debugHud; /* diagnostico oculto */
		int n = kGenCharacterCount;
		if (n > 0 && selCharacter >= n) selCharacter = 0;
		if (left && selCharacter > 0) --selCharacter;
		if (right && selCharacter < n - 1) ++selCharacter;
		if (up && selCharacter >= 8) selCharacter -= 8;
		if (down && selCharacter + 8 < n) selCharacter += 8;
		if (circle) screen = SCREEN_MENU;
		if (cross) {
			const CharacterDef &ch = kGenCharacters[selCharacter];
			if (strcmp(ch.key, "beast_master") == 0) {
				/* por defecto, la oruga (lootworm): recoge materiales */
				petCursor = 0;
				for (int i = 0; i < kGenPetCount; ++i)
					if (strcmp(kGenPets[i].key, "lootworm") == 0) { petCursor = i; break; }
				screen = SCREEN_SELECT_PET;
			} else
				screen = SCREEN_SELECT_WEAPON;
		}
	}
	else if (screen == SCREEN_SELECT_WEAPON) {
		int n = g_tier1Count;
		if (n > 0 && weaponCursor >= n) weaponCursor = 0;
		if (left && weaponCursor > 0) --weaponCursor;
		if (right && weaponCursor < n - 1) ++weaponCursor;
		if (up && weaponCursor >= 17) weaponCursor -= 17;
		if (down && weaponCursor + 17 < n) weaponCursor += 17;
		if (circle) screen = SCREEN_SELECT;
		if (cross && n > 0) {
			selWeapon = g_tier1[weaponCursor];
			screen = SCREEN_SELECT_ZONE;
		}
	}
	else if (screen == SCREEN_SELECT_PET) {
		int n = kGenPetCount;
		if (n > 0 && petCursor >= n) petCursor = 0;
		if (left && petCursor > 0) --petCursor;
		if (right && petCursor < n - 1) ++petCursor;
		if (up && petCursor >= 6) petCursor -= 6;
		if (down && petCursor + 6 < n) petCursor += 6;
		if (circle) screen = SCREEN_SELECT;
		if (cross && n > 0) screen = SCREEN_SELECT_ZONE;
	}
	else if (screen == SCREEN_SELECT_ZONE) {
		if (left && selZone > 0) --selZone;
		if (right && selZone < kGenZoneCount - 1) ++selZone;
		if (circle) screen = SCREEN_SELECT_WEAPON;
		if (cross) resetRun();
	}
	else if (screen == SCREEN_PLAY) {
		if (start) screen = SCREEN_PAUSE;
	}
	else if (screen == SCREEN_PAUSE) {
		if (cross || start) screen = SCREEN_PLAY;
		else if (circle) screen = SCREEN_MENU;
	}
	else if (screen == SCREEN_LEVELUP) {
		if (up && upgradeSelection > 0) --upgradeSelection;
		if (down && upgradeSelection < 3) ++upgradeSelection;
		if (cross) applyUpgrade();
	}
	else if (screen == SCREEN_SHOP) {
		/* Selección:0-3 tarjetas,4 = REROLL,5 = START WAVE. */
		if (shopSelection < 4) {
			if (left && shopSelection > 0) --shopSelection;
			if (right && shopSelection < 3) ++shopSelection;
			if (down) shopSelection = 4;
		} else if (shopSelection == 4) {
			if (up) shopSelection = 2;
			if (down) shopSelection = 5;
		} else {
			if (up) shopSelection = 4;
		}
		if (select && shopSelection < 4 && !shopBought[shopSelection] &&
		    shopOffers[shopSelection] >= 0 &&
		    g_statAccum[ST_DISABLE_ITEM_LOCKING] == 0.0f)
			shopLocked[shopSelection] = !shopLocked[shopSelection];
		if (stealKey && shopSelection < 4) doSteal(shopSelection);
		if (cross) {
			if (shopSelection < 4) buyShopItem(shopSelection);
			else if (shopSelection == 4) doReroll();
			else continueFromShop();
		}
		if (circle) continueFromShop();
	}
	else if (screen == SCREEN_END) {
		++endT;
		if (circle) {
			screen = SCREEN_MENU;
			menuSelection = 0;
		} else if (cross) {
			if (!won) {
				/* en derrota: esperar a que termine el texto */
				if (endT >= 300) resetRun();
			} else {
				resetRun();
			}
		}
	}
}

/* ------------------------------------------------------------------ */
/* Dibujo: fondo, mundo y HUD (mundo mapeado a320x240)                 */
/* ------------------------------------------------------------------ */

static void drawPlayfieldBackground(void)
{
	/* Suelo de la Crash Zone: color PLANO de la celda de relleno de
	 * tiles_1.png (índice11 = col2,row3 =0x786758) + decoración ESCASA
	 * (1/16 de las celdas, rocas/plantas de las variantes0..10).
	 * Antes se pintaban los80 azulejos completos por frame y el juego
	 * caía a ~10 fps; ahora es1 relleno + ~5 blits. */
	/* Fondo NEGRO; el suelo solo cubre el rect del mundo (1280x720). */
	gfxClear(0x000000);
	{
		int sx0 = WX(0), sy0 = WY(0), sx1 = WX(1280), sy1 = WY(720);
		if (sx0 < 0) sx0 = 0;
		if (sy0 < 0) sy0 = 0;
		if (sx1 > SCREEN_W) sx1 = SCREEN_W;
		if (sy1 > SCREEN_H) sy1 = SCREEN_H;
		if (sx1 > sx0 && sy1 > sy0) {
			static const uint32_t kZoneFloor[3] = { 0x786758, 0x383848, 0x486858 };
			uint32_t fc = (selZone >= 0 && selZone < 3) ? kZoneFloor[selZone] : 0x786758;
			gfxFillRect(sx0, sy0, sx1 - sx0, sy1 - sy0, fc);
		}
	}
	if (gameAssets.arena.pixels) {
		const int T = 32;
		int x0 = -(g_camX % T);
		int y0 = -(g_camY % T);
		for (int sy = y0; sy < SCREEN_H; sy += T) {
			int row = (sy + g_camY) / T;
			for (int sx = x0; sx < SCREEN_W; sx += T) {
				if (sx + g_camX < 0 || sy + g_camY < 0 ||
				    sx + g_camX >= 640 || sy + g_camY >= 360)
					continue; /* fuera del mundo */
				int col = (sx + g_camX) / T;
				unsigned h = (unsigned)col * 73856093u ^ (unsigned)row * 19349663u;
				if ((h & 15) != 0) continue; /* solo1/16 de celdas tiene decoración */
				int cell = (int)((h >> 4) % 11); /* variantes0..10 (sin el relleno) */
				gfxBlitRegion(&gameAssets.arena, (cell % 3) * 64, (cell / 3) * 64,
					64, 64, sx, sy, T, T, 0);
			}
		}
	} else {
		/* Respaldo: grilla con desplazamiento de cámara. */
		gfxClear(0x101723);
		for (int x = -(g_camX % 10); x < SCREEN_W; x += 10)
			gfxFillRect(x, 33, 1, SCREEN_H - 33, 0x182331);
		for (int y = -(g_camY % 13); y < SCREEN_H; y += 13)
			if (y >= 33) gfxFillRect(0, y, SCREEN_W, 1, 0x182331);
	}
	/* Agujeros de terreno (lote 3): elipses oscuras en el suelo. */
	for (int i = 0; i < g_holeCount; ++i) {
		int cx = WX((int)g_holes[i].x), cy = WY((int)g_holes[i].y);
		int r = (int)(g_holes[i].r * 0.5f);
		gfxEllipse(cx, cy, r, r, 0x0A0A12);
		gfxEllipse(cx, cy, r > 4 ? r - 4 : 1, r > 4 ? r - 4 : 1, 0x12121E);
	}
	/* Banda superior (HUD). */
	gfxFillRect(0, 0, SCREEN_W, 31, 0x0A1019);
	gfxFillRect(0, 31, SCREEN_W, 1, 0x1B2734);
	gfxFillRect(0, 32, SCREEN_W, 1, 0x283442);
}

static void drawHud(void)
{
	char text[32];
	/* Fondo oscuro para que el HUD se lea sobre cualquier suelo. */
	gfxFillRect(2, 2, 316, 38, 0x0A1019);
	/* Fila 1: barra de vida roja con "actual/total" dentro. */
	gfxText(4, 4, "HP", 1, 0xF1F3F6);
	gfxBar(17, 3, 120, 10, playerHp / playerMaxHp, 0xD63A32, 0x4B2730);
	{
		int hp = (int)playerHp;
		int mx = (int)playerMaxHp;
		if (hp < 0) hp = 0;
		if (mx < 1) mx = 1;
		sprintf(text, "%d/%d", hp, mx);
		gfxText(17 + (120 - gfxTextWidth(text, 1)) / 2, 5, text, 1, 0xFFFFFF);
	}
	sprintf(text, "LV %d", level + 1);
	gfxText(143, 4, text, 1, 0xF2B851);
	/* Fila 2: barra de XP verde. */
	gfxText(4, 17, "XP", 1, 0xF1F3F6);
	gfxBar(17, 16, 120, 8, currentXp / (float)nextLevelXp(), 0x51C94F, 0x1F3D4A);
	/* Fila 3: materiales, oleada, bajas y tiempo. */
	if (gameAssets.matui.pixels) gfxBlit(&gameAssets.matui, 4, 27, 10, 10, 0);
	else gfxFillRect(6, 29, 6, 6, 0xFFD967);
	sprintf(text, "%d", gold);
	gfxText(17, 29, text, 1, 0xFFD967);
	sprintf(text, "W %d", waveNumber);
	gfxText(72, 29, text, 1, 0xB9C6D4);
	sprintf(text, "K %d", killCount);
	gfxText(110, 29, text, 1, 0xB9C6D4);
	{
		int seconds = (int)runTime;
		sprintf(text, "%d:%02d", seconds / 60, seconds % 60);
		gfxText(SCREEN_W - gfxTextWidth(text, 1) - 4, 29, text, 1, 0xF1F3F6);
	}
	/* iconos de las armas equipadas (derecha) */
	for (int s = 0; s < wSlotCount && s < 6; ++s)
		if (gameAssets.wicon[s].pixels)
			gfxBlit(&gameAssets.wicon[s], 168 + s * 17, 14, 16, 16, 0);
}

static float sampleLoop(float time, float duration, const float *values, int count)
{
	if (!values || count < 2 || duration <= 0.0f) return values ? values[0] : 0.0f;
	float t = fmodf(time, duration);
	if (t < 0.0f) t += duration;
	float step = duration / (float)(count - 1);
	int index = (int)(t / step);
	if (index >= count - 1) index = count - 2;
	float fraction = (t - (float)index * step) / step;
	return values[index] + (values[index + 1] - values[index]) * fraction;
}

static void drawPlayer(int x, int y)
{
	static const float moveY[] = {-24.0f, -14.0f, -29.0f, -24.0f, -14.0f, -29.0f, -24.0f};
	static const float moveScaleX[] = {1.0f, 1.2f, 0.9f, 1.0f, 1.2f, 0.9f, 1.0f};
	static const float moveScaleY[] = {1.0f, 0.8f, 1.1f, 1.0f, 0.8f, 1.1f, 1.0f};
	static const float rightX[] = {-16.0f, -11.4325f, 12.6265f, 13.0f, 14.98f, -7.66991f, -16.0f};
	static const float rightY[] = {18.0f, 20.0598f, 20.136f, 20.0f, 17.9527f, 20.822f, 18.0f};
	static const float leftX[] = {15.0f, 11.5003f, -16.8894f, -15.0f, -12.0619f, -0.132312f, 15.0f};
	static const float leftY[] = {18.0f, 16.286f, 18.0515f, 19.0f, 19.9366f, 20.8938f, 18.0f};
	static const float idleY[] = {-24.0f, -19.0f, -24.0f};
	static const float idleScaleX[] = {1.0f, 1.15f, 1.0f};
	static const float idleScaleY[] = {1.0f, 0.85f, 1.0f};
	const float viewScale = 2.0f / 3.0f;
	float animY, scaleX, scaleY, legRightX, legRightY, legLeftX, legLeftY;
	if (playerMoving) {
		animY = sampleLoop(playerMoveTime, 0.6f, moveY, 7);
		scaleX = sampleLoop(playerMoveTime, 0.6f, moveScaleX, 7);
		scaleY = sampleLoop(playerMoveTime, 0.6f, moveScaleY, 7);
		legRightX = sampleLoop(playerMoveTime, 0.6f, rightX, 7);
		legRightY = sampleLoop(playerMoveTime, 0.6f, rightY, 7);
		legLeftX = sampleLoop(playerMoveTime, 0.6f, leftX, 7);
		legLeftY = sampleLoop(playerMoveTime, 0.6f, leftY, 7);
	} else {
		animY = sampleLoop(playerIdleTime, 1.0f, idleY, 3);
		scaleX = sampleLoop(playerIdleTime, 1.0f, idleScaleX, 3);
		scaleY = sampleLoop(playerIdleTime, 1.0f, idleScaleY, 3);
		legRightX = -16.0f; legRightY = 18.0f;
		legLeftX = 15.0f; legLeftY = 18.0f;
	}
	float centerY = (float)y + animY * viewScale;
	int bodyW = (int)(150.0f * viewScale * scaleX);
	int bodyH = (int)(150.0f * viewScale * scaleY);
	int legW = (int)(50.0f * viewScale * scaleX);
	int legH = (int)(50.0f * viewScale * scaleY);

	/* Sombra (mundo -> pantalla). */
	gfxEllipse(WX(x), WY(y + 28), WS(31), WS(10), 0x080C13);

	if (gameAssets.legs.pixels) {
		int rightCx = x + (int)((legRightX - 3.0f) * viewScale * scaleX);
		int rightCy = y + (int)((animY + legRightY + 7.0f) * viewScale * scaleY);
		int leftCx = x + (int)((legLeftX + 4.0f) * viewScale * scaleX);
		int leftCy = y + (int)((animY + legLeftY + 7.0f) * viewScale * scaleY);
		gfxBlitRegion(&gameAssets.legs, 0, 0, 16, 16,
			WX(rightCx - legW / 2), WY(rightCy - legH / 2), WS(legW), WS(legH), 0);
		gfxBlitRegion(&gameAssets.legs, 16, 0, 16, 16,
			WX(leftCx - legW / 2), WY(leftCy - legH / 2), WS(legW), WS(legH), 0);
	} else {
		gfxFillRect(WX(x - 18), WY(y + 12), WS(10), WS(22), 0x7B532D);
		gfxFillRect(WX(x + 8), WY(y + 12), WS(10), WS(22), 0x7B532D);
	}

	if (gameAssets.skin.pixels) {
		/* ícono del personaje elegido, al MISMO tamaño que un enemigo común */
		int skinS = (int)(64.0f * scaleX); /* cabeza: 64 px (antes 52) */
		gfxBlit(&gameAssets.skin, WX(x - skinS / 2), WY((int)centerY - skinS / 2),
			WS(skinS), WS(skinS), 0);
	} else if (gameAssets.potato.pixels)
		gfxBlit(&gameAssets.potato, WX(x - bodyW / 2), WY((int)centerY - bodyH / 2),
			WS(bodyW), WS(bodyH), 0);
	else {
		gfxEllipse(WX(x), WY((int)centerY), WS(30), WS(36), 0x673D28);
		gfxEllipse(WX(x), WY((int)centerY - 1), WS(26), WS(31), 0xF0B04B);
	}

	if (!gameAssets.skin.pixels) {
		/* Ojos y boca: rasgos chicos, tamaño mínimo en pantalla. */
		gfxEllipse(WX(x - (int)(12.0f * scaleX)), WY((int)centerY - (int)(6.0f * scaleY)), 1, 1, 0x181414);
		gfxEllipse(WX(x + (int)(12.0f * scaleX)), WY((int)centerY - (int)(6.0f * scaleY)), 1, 1, 0x181414);
		gfxFillRect(WX(x - 6), WY((int)centerY + 10), WS(12), 1, 0x9C452B);
	}

	/* TODAS las armas equipadas alrededor del jugador, apuntando al objetivo
	 * (abanico perpendicular al aim; sin trig — solo flip horizontal). */
	{
		int flip = aimX < 0.0f;
		int dw = 30, dh = 30;
		float perpX = -aimY, perpY = aimX;
		int n = wSlotCount;
		if (n == 0) {
			gfxFillRect(WX(x + 18), WY((int)centerY + 2), WS(15), WS(8), 0x242C37);
			gfxFillRect(WX(x + 29), WY((int)centerY + 4), WS(8), WS(4), 0xFFD06D);
		}
		for (int sw = 0; sw < n && sw < 6; ++sw) {
			const TextureAsset *wp = gameAssets.wspr[sw].pixels
				? &gameAssets.wspr[sw] : (sw == 0 ? &gameAssets.pistol : NULL);
			if (!wp || !wp->pixels) continue;
			float off = (n > 1) ? ((float)sw - (float)(n - 1) / 2.0f) : 0.0f;
			float reach = (wSlotSwing[sw] > 0.0f) ? 24.0f : 16.0f;
			int ox = (int)(aimX * reach + perpX * off * 20.0f);
			int oy = (int)(aimY * reach + perpY * off * 20.0f);
			gfxBlit(wp, WX(x + (flip ? -12 - dw : 12) + ox),
				WY((int)centerY - dh / 2 + oy), WS(dw), WS(dh), flip);
		}
	}

	/* mascota activa (Beast Master) */
	if (petActive && gameAssets.pet.pixels) {
		gfxEllipse(WX((int)petX), WY((int)petY + 14), WS(12), WS(4), 0x080C13);
		gfxBlit(&gameAssets.pet, WX((int)petX - 16), WY((int)petY - 16),
			WS(32), WS(32), aimX < 0.0f);
	}
}

/* ¿El punto (espacio pantalla) está dentro del viewport? (culling) */
static int onScreen(int sx, int sy, int margin)
{
	return sx >= -margin && sx <= SCREEN_W + margin &&
	       sy >= -margin && sy <= SCREEN_H + margin;
}

/* Fase 3b-5: dibuja una estructura de la oleada (torreta, bot, avispa,
 * arbol o mina) con su sprite original. */
static void drawStructure(int idx)
{
	Structure &s = structures[idx];
	const TextureAsset *tex = NULL;
	int worldSize = 48;
	switch (s.type) {
		case STR_TURRET:
		case STR_TREE_TURRET:
		case STR_TURRET_FLAME:
		case STR_TURRET_HEAL:
		case STR_TURRET_LASER:
		case STR_TURRET_ROCKET:
			tex = &gameAssets.turret_str;
			break;
		case STR_BOT: tex = &gameAssets.bot_str; break;
		case STR_WASP: tex = &gameAssets.wasp_str; break;
		case STR_TREE: tex = &gameAssets.tree_str; worldSize = 56; break;
		case STR_MINE: tex = &gameAssets.mine_str; worldSize = 32; break;
		default: return;
	}
	if (!tex || !tex->pixels) return;
	int sx = WX((int)s.x), sy = WY((int)s.y);
	if (!onScreen(sx, sy, 40)) return;
	int dw = WS(worldSize), dh = WS(worldSize);
	gfxEllipse(sx, sy + WS(12), WS(14), WS(4), 0x070A0F); /* sombra */
	gfxBlit(tex, sx - dw / 2, sy - dh / 2, dw, dh, 0);
}

static void drawEnemy(const Enemy &e)
{
	/* Optimización: los enemigos fuera de la cámara no se renderizan. */
	if (!onScreen(WX((int)e.x), WY((int)e.y), 40))
		return;

	int r = e.size;
	/* Sombra. */
	gfxEllipse(WX((int)e.x), WY((int)e.y + r), WS(r + 3), WS(5), 0x070A0F);

	const TextureAsset *sprite = NULL;
	if (e.enemyId >= 0 && e.enemyId < MAX_ENEMY_SPRITES)
		sprite = &gameAssets.enemy[e.enemyId];

	if (sprite && sprite->pixels) {
		int spriteSize = (int)(e.radius * 2.0f);
		gfxBlit(sprite, WX((int)e.x - spriteSize / 2), WY((int)e.y - spriteSize / 2),
			WS(spriteSize), WS(spriteSize), 0);
	} else {
		gfxEllipse(WX((int)e.x), WY((int)e.y), WS(r + 2), WS(r + 2), 0x351C27);
		gfxEllipse(WX((int)e.x), WY((int)e.y - 1), WS(r), WS(r), 0xD75555);
	}

	/* Fase 3b-5: destello de impacto y llama si esta quemado. */
	if (e.flashT > 0.0f)
		gfxEllipse(WX((int)e.x), WY((int)e.y), WS(r + 3), WS(r + 3), 0xFFF0A0);
	if (e.burnTime > 0.0f && ((frameCounter / 5) & 1) == 0)
		gfxEllipse(WX((int)e.x), WY((int)e.y - r - 8), 3, 4, 0xFF8C2E);

	/* Barra de vida: tamaño fijo en pantalla para que se lea a320x240. */
	int bw = WS(r * 2);
	if (bw < 6) bw = 6;
	int bx = WX((int)e.x) - bw / 2;
	int by = WY((int)e.y - r) - 4;
	gfxBar(bx, by, bw, 3, e.hp / e.maxHp, 0xED5B57, 0x45272D);
}

/* ------------------------------------------------------------------ */
/* Overlays (en coordenadas de pantalla)                               */
/* ------------------------------------------------------------------ */

static void drawPauseOverlay(void)
{
	gfxFillRect(70, 88, 180, 78, 0x080D16);
	gfxTextCentered(98, "PAUSED", 2, 0xF2B851);
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 92, 130, 14, 14, 0);
	gfxText(112, 133, "RESUME", 1, 0xF1F3F6);
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 92, 150, 14, 14, 0);
	gfxText(112, 153, "TO MENU", 1, 0xB9C6D4);
}

static void drawLevelUpOverlay(void)
{
	/*4 ofertas reales (item_service.get_upgrades → number=4). */
	gfxFillRect(30, 30, 260, 194, 0x0A111B);
	gfxTextCentered(40, "LEVEL UP", 2, 0xF2B851);
	for (int i = 0; i < 4; ++i) {
		int y = 70 + i * 32;
		uint32_t border = (i == upgradeSelection) ? 0xF2B851 : 0x354250;
		uint32_t inner = (i == upgradeSelection) ? 0x36333A : 0x18232F;
		gfxFillRect(50, y, 220, 24, border);
		gfxFillRect(52, y + 2, 216, 20, inner);
		int w = gfxTextWidth(upgradeOfferText[i], 1);
		gfxText(50 + (220 - w) / 2, y + 8, upgradeOfferText[i], 1, 0xF1F3F6);
	}
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 86, 204, 12, 12, 0);
	gfxText(102, 206, "CHOOSE  D-PAD SELECT", 1, 0xB9C6D4);
}

static void drawGame(void)
{
	{
		static int once = 0;
		if (!once) { once = 1; platformLog("TRACE drawGame1\n"); }
	}

	drawPlayfieldBackground();
	drawHud();

	/* Fase 3b-5: charcos de fuego en el suelo. */
	for (int i = 0; i < MAX_PUDDLES; ++i) {
		if (!puddles[i].active) continue;
		int sx = WX((int)puddles[i].x), sy = WY((int)puddles[i].y);
		if (!onScreen(sx, sy, 80)) continue;
		int pr = WS((int)puddles[i].radius);
		if (((frameCounter / 8) + (uint32_t)i) & 1) pr += 1;
		if (pr < 3) pr = 3;
		gfxEllipse(sx, sy, pr, WS(pr), 0x8A2A10);
		gfxEllipse(sx, sy, pr - 2 > 0 ? pr - 2 : 1, WS(pr - 2 > 0 ? pr - 2 : 1), 0xE86A17);
		gfxEllipse(sx, sy, pr / 2 > 0 ? pr / 2 : 1, WS(pr / 2 > 0 ? pr / 2 : 1), 0xFFC93C);
	}

	/* Materiales (oro/XP). */
	for (int i = 0; i < MAX_PICKUPS; ++i) {
		if (!pickups[i].active) continue;
		if (!onScreen(WX((int)pickups[i].x), WY((int)pickups[i].y), 16))
			continue; /* fuera de cámara */
		if (pickups[i].type == 1) {
			/* fruta: cura al recogerla (Fase 3b-5) */
			int bob = ((frameCounter / 12 + (uint32_t)i) & 1) ? -2 : 0;
			if (gameAssets.fruit_tex.pixels) {
				gfxBlit(&gameAssets.fruit_tex, WX((int)pickups[i].x - 8),
				        WY((int)pickups[i].y - 8) + bob, WS(32), WS(32), 0);
			} else {
				gfxEllipse(WX((int)pickups[i].x), WY((int)pickups[i].y) + bob, 5, 6, 0xFF5B7F);
			}
			continue;
		}
		if (pickups[i].type == 2) {
			/* caja de botín: marrón (legendaria: dorada) con cruz */
			int cx = WX((int)pickups[i].x), cy = WY((int)pickups[i].y);
			uint32_t col = pickups[i].value >= 4 ? 0xC8A028 : 0x7A5A30;
			gfxFillRect(cx - 6, cy - 5, 12, 10, col);
			gfxFillRect(cx - 6, cy - 5, 12, 2, 0x4A3620);
			gfxFillRect(cx - 1, cy - 5, 2, 10, 0x4A3620);
			continue;
		}
		int frame = (int)((frameCounter / 8 + (uint32_t)i) % 11);
		if (gameAssets.mat[frame].pixels) {
			gfxBlit(&gameAssets.mat[frame], WX((int)pickups[i].x - 12), WY((int)pickups[i].y - 12),
				WS(24), WS(24), 0);
		} else {
			gfxFillRect(WX((int)pickups[i].x - 6), WY((int)pickups[i].y - 6), WS(12), WS(12), 0x795A28);
			gfxFillRect(WX((int)pickups[i].x - 4), WY((int)pickups[i].y - 4), WS(8), WS(8), 0xFFD967);
		}
	}

	/* Balas. */
	for (int i = 0; i < MAX_BULLETS; ++i) {
		if (!bullets[i].active) continue;
		if (!onScreen(WX((int)bullets[i].x), WY((int)bullets[i].y), 12))
			continue; /* fuera de cámara */
		int frame = (int)((frameCounter / 4) & 1);
		if (gameAssets.bullet[frame].pixels) {
			gfxBlit(&gameAssets.bullet[frame], WX((int)bullets[i].x - 9), WY((int)bullets[i].y - 9),
				WS(18), WS(18), 0);
		} else {
			gfxEllipse(WX((int)bullets[i].x), WY((int)bullets[i].y), 1, 1, 0xFFDE8B);
		}
	}

	/* Proyectiles enemigos. */
	for (int i = 0; i < 10; ++i) {
		if (!ebullets[i].active) continue;
		int esx = WX((int)ebullets[i].x), esy = WY((int)ebullets[i].y);
		if (esx < -8 || esx > SCREEN_W + 8 || esy < -8 || esy > SCREEN_H + 8)
			continue; /* fuera de cámara: no se dibuja */
		gfxEllipse(esx, esy, 2, 2, 0xFF6B5A);
	}

	/* Fase 3b-5: estructuras de la oleada (torretas, bot, arboles...). */
	for (int i = 0; i < MAX_STRUCTURES; ++i)
		if (structures[i].active) drawStructure(i);

	for (int i = 0; i < MAX_ENEMIES; ++i)
		if (enemies[i].active) drawEnemy(enemies[i]);

	/* Fase 3b-5: destellos de explosion. */
	for (int i = 0; i < MAX_EXPLOSION_FX; ++i) {
		if (!explosionFx[i].active) continue;
		int sx = WX((int)explosionFx[i].x), sy = WY((int)explosionFx[i].y);
		if (!onScreen(sx, sy, 120)) continue;
		float rr = explosionFx[i].radius * (0.35f + explosionFx[i].t * 0.85f);
		int r1 = WS((int)rr);
		if (r1 < 2) r1 = 2;
		gfxEllipse(sx, sy, r1, WS(r1), 0xD93A16);
		int r2 = (r1 * 2) / 3; if (r2 < 1) r2 = 1;
		gfxEllipse(sx, sy, r2, WS(r2), 0xFF8C2E);
		int r3 = r1 / 3; if (r3 < 1) r3 = 1;
		gfxEllipse(sx, sy, r3, WS(r3), 0xFFE9A8);
	}

	drawPlayer((int)playerX, (int)playerY);

	gfxText(4, 232, "STICK/D-PAD MOVE  AUTO FIRE  START PAUSE", 1, 0xBBC7D2);

	if (screen == SCREEN_PAUSE) drawPauseOverlay();
	else if (screen == SCREEN_LEVELUP) drawLevelUpOverlay();
}

/* ------------------------------------------------------------------ */
/* Pantallas de menú / shop / fin (coordenadas de pantalla)            */
/* ------------------------------------------------------------------ */

static void drawTitleBackground(void)
{
	if (gameAssets.titlebg.pixels)
		gfxBlit(&gameAssets.titlebg, 0, 0, SCREEN_W, SCREEN_H, 0);
	else
		drawPlayfieldBackground();
}

/* ------------------------------------------------------------------ */
/* Guardado de partida (memcard PS1 / archivo en PC)                   */
/* ------------------------------------------------------------------ */
#define SAVE_MAGIC 0x32545242u /* "BRT2": incluye pasivas de personaje */
typedef struct SaveGame {
	uint32_t magic;
	int32_t  selCharacter, selWeapon, selZone;
	int32_t  gold, level, wave, rerollCount;
	float    xp, hp, maxHp;
	int32_t  beastMaster, petCursor;
	int32_t  weaponCount, weapons[6];
	uint8_t  ownedItems[256];
	float    stats[128]; /* ST_COUNT con pasivas de personaje (Fase pasivas) */
} SaveGame;

static uint8_t saveBuf[8192]; /* cabecera de save512 B + datos */

/* Cabecera estándar de archivo PS1: "SC" + título + paleta + icono16x16. */
static void saveBuildHeader(void)
{
	memset(saveBuf, 0, sizeof(saveBuf));
	saveBuf[0] = 'S'; saveBuf[1] = 'C';
	saveBuf[2] = 0x11;    /*1 icono */
	saveBuf[3] = 1;       /*1 bloque de8 KB */
	const char *title = "BROTATO PS1 SAVE";
	for (int i = 0; title[i] && i < 31; ++i)
		saveBuf[4 + i] = (uint8_t)title[i];
	/* paleta RGB555:0 transparente,1 marrón,2 negro,3 blanco,4 rojo */
	static const uint16_t pal[5] = { 0x0000, 0x14a4, 0x0001, 0x7fff, 0x001f };
	for (int i = 0; i < 5; ++i) {
		saveBuf[96 + i * 2] = (uint8_t)(pal[i] & 0xff);
		saveBuf[97 + i * 2] = (uint8_t)(pal[i] >> 8);
	}
	/* icono: potato de16x16 (óvalo marrón + ojos) */
	for (int y = 0; y < 16; ++y) {
		for (int x = 0; x < 16; ++x) {
			float dx = (x - 7.5f) / 6.5f, dy = (y - 8.0f) / 7.0f;
			int idx = 0;
			if (dx * dx + dy * dy < 1.0f) {
				idx = 1;
				if ((x == 5 || x == 10) && (y == 6 || y == 7)) idx = 2;
				if (y == 10 && x >= 6 && x <= 9) idx = 2;
				if (y == 2 && x >= 6 && x <= 9) idx = 4;
			}
			int pi = 128 + y * 8 + x / 2;
			if (x & 1) saveBuf[pi] = (uint8_t)((saveBuf[pi] & 0x0f) | (idx << 4));
			else saveBuf[pi] = (uint8_t)((saveBuf[pi] & 0xf0) | idx);
		}
	}
}

static int saveGame(void)
{
	saveBuildHeader();
	SaveGame *sv = (SaveGame *)(saveBuf + 512);
	memset(sv, 0, sizeof(*sv));
	sv->magic = SAVE_MAGIC;
	sv->selCharacter = selCharacter;
	sv->selWeapon = selWeapon;
	sv->selZone = selZone;
	sv->gold = gold;
	sv->level = level;
	sv->wave = waveNumber;
	sv->rerollCount = shopRerollCount;
	sv->xp = currentXp;
	sv->hp = playerHp;
	sv->maxHp = playerMaxHp;
	sv->beastMaster = g_beastMaster;
	sv->petCursor = petCursor;
	sv->weaponCount = wSlotCount;
	for (int i = 0; i < wSlotCount && i < 6; ++i)
		sv->weapons[i] = wSlotWeapon[i];
	memcpy(sv->ownedItems, ownedItems, sizeof(ownedItems));
	for (int i = 0; i < ST_COUNT; ++i)
		sv->stats[i] = g_statAccum[i];
	return platformSaveWrite(saveBuf, (int)sizeof(saveBuf));
}

static int g_saveValid = -1; /* -1 sin comprobar; se cachea el resultado */

static int saveExists(void)
{
	if (g_saveValid >= 0) return g_saveValid;
	if (platformSaveRead(saveBuf, (int)sizeof(saveBuf)) != 1) {
		g_saveValid = 0;
		return 0;
	}
	const SaveGame *sv = (const SaveGame *)(saveBuf + 512);
	g_saveValid = (sv->magic == SAVE_MAGIC) ? 1 : 0;
	return g_saveValid;
}

static int loadGame(void)
{
	if (saveExists() != 1) return 0;
	const SaveGame *sv = (const SaveGame *)(saveBuf + 512);
	selCharacter = sv->selCharacter;
	selWeapon = sv->selWeapon;
	selZone = sv->selZone;
	gold = sv->gold;
	level = sv->level;
	waveNumber = sv->wave;
	shopRerollCount = sv->rerollCount;
	currentXp = sv->xp;
	playerHp = sv->hp;
	playerMaxHp = sv->maxHp;
	g_beastMaster = sv->beastMaster;
	petCursor = sv->petCursor;
	wSlotCount = sv->weaponCount;
	if (wSlotCount < 0) wSlotCount = 0;
	if (wSlotCount > 6) wSlotCount = 6;
	for (int i = 0; i < wSlotCount; ++i)
		wSlotWeapon[i] = sv->weapons[i];
	memcpy(ownedItems, sv->ownedItems, sizeof(ownedItems));
	for (int i = 0; i < ST_COUNT; ++i)
		g_statAccum[i] = sv->stats[i];
	g_saveValid = 1;
	petActive = g_beastMaster;
	won = 0;
	/* Restaurar pasivas derivadas del personaje (ganancias, scaling,
	 * naval, captain y mapa de oleadas) igual que en resetRun. */
	statsSetCharacter(selCharacter);
	for (int i = 0; i < kGenCharGainCount; ++i) {
		const CharGainDef &cg = kGenCharGains[i];
		if (cg.chr == selCharacter) statsAddGainMod(cg.stat, cg.pct);
	}
	{
		const CharacterDef &ch = kGenCharacters[selCharacter < kGenCharacterCount ? selCharacter : 0];
		g_navalBonus = 0; g_eowEnemyHealth = 0; g_eowEnemyDamage = 0;
		g_levelUpgradeMod = 0; g_babySlotPending = 0;
		for (int i = 0; i < ch.effCount; ++i) {
			const EffectDef &ef = kGenEffects[ch.effOff + i];
			if (strcmp(ef.key, "weapon_class_naval") == 0)
				g_navalBonus += ef.value;
			if (strcmp(ef.key, "level_upgrades_modifications") == 0)
				g_levelUpgradeMod += ef.value;
			if (strcmp(ch.key, "captain") == 0 &&
			    (strcmp(ef.key, "enemy_health") == 0 ||
			     strcmp(ef.key, "enemy_damage") == 0)) {
				if (ef.key[6] == 'h') g_eowEnemyHealth += ef.value;
				else g_eowEnemyDamage += ef.value;
			}
		}
	}
	/* Reconstruir buckets dyn desde personaje + items poseidos (las
	 * ganancias ya estan restauradas) y fijar los aplicados: el stats[]
	 * guardado ya incluye sets/dyn horneados. */
	{
		const CharacterDef &ch2 = kGenCharacters[selCharacter < kGenCharacterCount ? selCharacter : 0];
		statsClearDyn();
		for (int i = 0; i < ch2.effCount; ++i)
			statsCollectDyn(&kGenEffects[ch2.effOff + i]);
		for (int ii = 0; ii < kGenItemCount; ++ii) {
			const ItemDef &it2 = kGenItems[ii];
			for (int n = 0; n < ownedItems[ii]; ++n)
				for (int e = 0; e < it2.effCount; ++e)
					statsCollectDyn(&kGenEffects[it2.effOff + e]);
		}
		initSetsDynApplied();
		statsReplaceInitApplied();
		memset(shopLocked, 0, sizeof(shopLocked));
	}
	buildWaveMap();
	statsRefresh();
	shopSelection = 0;
	memset(shopBought, 0, sizeof(shopBought));
	g_shopStealsLeft = (int)g_statAccum[ST_ITEM_STEALS];
	shopGenerateOffers();
	screen = SCREEN_SHOP;
	platformLog("TRACE loadGame wave=%d gold=%d\n", waveNumber, gold);
	return 1;
}

/* Pantallas de arranque con fundido de entrada/salida (30 frames). */
static void drawSplash(void)
{
	const TextureAsset *t =
		(screen == SCREEN_SPLASH1) ? &gameAssets.splash1 : &gameAssets.splash2;
	if (t->pixels) gfxBlit(t, 0, 0, SCREEN_W, SCREEN_H, 0);
	else gfxClear(0x000000);
	int a = 255;
	if (splashT < 30) a = splashT * 255 / 30;
	else if (splashT > 120) a = (150 - splashT) * 255 / 30;
	gfxFade(a);
}

static void drawCredits(void)
{
	drawTitleBackground();
	gfxFillRect(24, 28, 272, 184, 0x0A111B);
	gfxTextCentered(38, "CREDITOS", 2, 0xF2B851);
	static const char *lines[] = {
		"BROTATO (BASE GAME)",
		"",
		"DESARROLLO: BLOBFISH GAMES",
		"DISTRIBUIDOR: EVIL EMPIRE",
		"ARTE Y ASSETS: JUEGO ORIGINAL",
		"",
		"MOTOR: GODOT ENGINE",
		"",
		"PORT A PS1: NIGHTYCRAFT200",
		"MUSICA: TEMAS DEL JUEGO (11 KHZ)",
		"GUARDADO: MEMORY CARD",
		"",
		"GRACIAS POR JUGAR",
	};
	for (int i = 0; i < (int)(sizeof(lines) / sizeof(lines[0])); ++i) {
		uint32_t c = (i == 12) ? 0xF2B851 : 0xE2E6EB;
		gfxTextCentered(64 + i * 10, lines[i], 1, c);
	}
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 112, 192, 14, 14, 0);
	gfxText(130, 195, "VOLVER", 1, 0xF2B851);
}

static void drawMenu(void)
{
	drawTitleBackground();
	/* Logo arriba a la izquierda, con un leve balanceo (animacion). */
	int bob = ((frameCounter / 12) % 2) ? 2 : 0;
	if (gameAssets.logo.pixels)
		gfxBlit(&gameAssets.logo, 12, 10 + bob, 144, 42, 0);
	else
		gfxText(12, 16 + bob, "BROTATO", 3, 0xF2B851);
	gfxText(14, 56, "PS1 BASE GAME SLICE", 1, 0xE2E6EB);

	/* Opciones a la izquierda; AJUSTES y CREDITOS debajo de JUGAR. */
	int n = menuCount();
	if (menuSelection >= n) menuSelection = n - 1;
	for (int i = 0; i < n; ++i) {
		int y = 102 + i * 24;
		uint32_t border = (i == menuSelection) ? 0xF2B851 : 0x3D4A58;
		uint32_t inner = (i == menuSelection) ? 0x35313A : 0x1B2531;
		gfxFillRect(14, y, 118, 18, border);
		gfxFillRect(16, y + 2, 114, 14, inner);
		const char *label = menuLabel(i);
		int w = gfxTextWidth(label, 1);
		gfxText(14 + (118 - w) / 2, y + 6, label, 1, 0xF1F3F6);
		if (i == menuSelection)
			gfxFillRect(138, y + 6, 6, 6, 0xF2B851);
	}
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 14, 214, 14, 14, 0);
	gfxText(32, 217, "SELECT  D-PAD MOVE", 1, 0xE2E6EB);
}

static void drawSelect(void)
{
	gfxClear(0x101723);
	gfxFillRect(0, 0, SCREEN_W, 22, 0x0A1019);
	gfxTextCentered(6, "SELECT CHARACTER", 2, 0xF2B851);

	int n = kGenCharacterCount;
	int maxRows = (n + 7) / 8;
	int top = (n > 0) ? selCharacter / 8 : 0;
	if (top > maxRows - 4) top = maxRows - 4;
	if (top < 0) top = 0;
	if (top * 8 != g_charPageFirst) loadCharPage(top * 8);

	for (int idx = 0; idx < n && idx < 80; ++idx) {
		int row = idx / 8 - top;
		if (row < 0 || row >= 4) continue;
		int x = 6 + (idx % 8) * 39;
		int y = 28 + row * 34;
		uint32_t border = (idx == selCharacter) ? 0xF2B851 : 0x3D4A58;
		gfxFillRect(x, y, 36, 34, border);
		gfxFillRect(x + 1, y + 1, 34, 32, 0x1A2027);
		if (gameAssets.cicon[idx].pixels)
			gfxBlit(&gameAssets.cicon[idx], x + 2, y + 1, 32, 32, 0);
	}

	/* panel de info del personaje seleccionado */
	if (n > 0) {
		const CharacterDef &ch = kGenCharacters[selCharacter];
		gfxFillRect(4, 170, 312, 66, 0x0A111B);
		gfxText(10, 175, ch.name, 2, 0xF1F3F6);
		char txt[40];
		snprintf(txt, sizeof(txt), "WEAPON: %s",
			(ch.startWeapon >= 0) ? kGenWeapons[ch.startWeapon].name : "PISTOL");
		gfxText(10, 193, txt, 1, 0xE8C27A);
		for (int i = 0; i < ch.effCount && i < 4; ++i) {
			const EffectDef &ef = kGenEffects[ch.effOff + i];
			formatEffect(txt, sizeof(txt), ef.key, ef.value, ef.sign);
			gfxText(10 + (i % 2) * 156, 205 + (i / 2) * 11, txt, 1, 0xB9C6D4);
		}
	}
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 6, 226, 10, 10, 0);
	gfxText(20, 227, "START", 1, 0xE2E6EB);
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 66, 226, 10, 10, 0);
	gfxText(80, 227, "BACK", 1, 0xE2E6EB);
}

static void drawSelectWeapon(void)
{
	gfxClear(0x101723);
	gfxFillRect(0, 0, SCREEN_W, 22, 0x0A1019);
	gfxTextCentered(6, "SELECT STARTING WEAPON", 2, 0xF2B851);

	int n = g_tier1Count;
	for (int i = 0; i < n; ++i) {
		int col = i % 17, row = i / 17;
		int x = 4 + col * 18;
		int y = 30 + row * 18;
		uint32_t border = (i == weaponCursor) ? 0xF2B851 : 0x3D4A58;
		gfxFillRect(x, y, 17, 17, border);
		gfxFillRect(x + 1, y + 1, 15, 15, 0x1A2027);
		if (gameAssets.wsicon[i].pixels)
			gfxBlit(&gameAssets.wsicon[i], x + 1, y + 1, 15, 15, 0);
	}

	if (n > 0 && weaponCursor < n) {
		const WeaponDef &w = kGenWeapons[g_tier1[weaponCursor]];
		gfxFillRect(4, 130, 312, 66, 0x0A111B);
		gfxText(10, 136, w.name, 2, 0xF1F3F6);
		char txt[40];
		snprintf(txt, sizeof(txt), "TIER %d", w.tier);
		gfxText(10, 156, txt, 1, 0xE8C27A);
		snprintf(txt, sizeof(txt), "DMG %d", w.damage);
		gfxText(70, 156, txt, 1, 0xB9C6D4);
		snprintf(txt, sizeof(txt), "CD %d.%d", w.cooldown / 60, (w.cooldown * 10 / 60) % 10);
		gfxText(140, 156, txt, 1, 0xB9C6D4);
		snprintf(txt, sizeof(txt), "RNG %d", w.maxRange);
		gfxText(220, 156, txt, 1, 0xB9C6D4);
		snprintf(txt, sizeof(txt), "PROJ %d  PIERCE %d", w.nbProj, w.piercing);
		gfxText(10, 172, txt, 1, 0xB9C6D4);
		snprintf(txt, sizeof(txt), "TYPE %s", w.type == 0 ? "MELEE" : "RANGED");
		gfxText(160, 172, txt, 1, 0xB9C6D4);
	}
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 6, 226, 10, 10, 0);
	gfxText(20, 227, "START", 1, 0xE2E6EB);
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 66, 226, 10, 10, 0);
	gfxText(80, 227, "BACK", 1, 0xE2E6EB);
}

static void drawSelectPet(void)
{
	gfxClear(0x101723);
	gfxFillRect(0, 0, SCREEN_W, 22, 0x0A1019);
	gfxTextCentered(6, "BEAST MASTER: SELECT PET", 2, 0xF2B851);

	int n = kGenPetCount;
	for (int i = 0; i < n && i < 16; ++i) {
		int col = i % 6, row = i / 6;
		int x = 14 + col * 50;
		int y = 36 + row * 50;
		uint32_t border = (i == petCursor) ? 0xF2B851 : 0x3D4A58;
		gfxFillRect(x, y, 44, 44, border);
		gfxFillRect(x + 2, y + 2, 40, 40, 0x1A2027);
		if (gameAssets.pticon[i].pixels)
			gfxBlit(&gameAssets.pticon[i], x + 6, y + 6, 32, 32, 0);
	}

	if (n > 0 && petCursor < n) {
		gfxFillRect(4, 150, 312, 46, 0x0A111B);
		gfxText(10, 156, kGenPets[petCursor].name, 2, 0xF1F3F6);
		gfxText(10, 180, "PICKS UP MATERIALS FOR YOU", 1, 0xB9C6D4);
	}
	gfxTextCentered(204, "NO WEAPONS - PETS FIGHT FOR YOU", 1, 0x9C8A7A);
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 6, 226, 10, 10, 0);
	gfxText(20, 227, "START", 1, 0xE2E6EB);
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 66, 226, 10, 10, 0);
	gfxText(80, 227, "BACK", 1, 0xE2E6EB);
}

static void drawSelectZone(void)
{
	gfxClear(0x101723);
	gfxFillRect(0, 0, SCREEN_W, 22, 0x0A1019);
	gfxTextCentered(6, "SELECT ZONE", 2, 0xF2B851);

	for (int i = 0; i < kGenZoneCount && i < 3; ++i) {
		int x = 6 + i * 104;
		int y = 50;
		uint32_t border = (i == selZone) ? 0xF2B851 : 0x3D4A58;
		gfxFillRect(x, y, 100, 90, border);
		gfxFillRect(x + 2, y + 2, 96, 86, 0x1A2027);
		static const uint32_t kZoneCol[3] = { 0x786758, 0x383848, 0x486858 };
		gfxFillRect(x + 8, y + 8, 84, 46, kZoneCol[i]);
		if (i == 0 && gameAssets.arena.pixels)
			gfxBlit(&gameAssets.arena, x + 8, y + 8, 84, 46, 0);
		gfxText(x + 8, y + 60, kGenZoneNames[i], 1, 0xF1F3F6);
		char t[24];
		snprintf(t, sizeof(t), "WAVES 20");
		gfxText(x + 8, y + 74, t, 1, 0x9C8A7A);
	}
	gfxTextCentered(160, "CRASH ZONE / ABYSS / JUNGLE", 1, 0xB9C6D4);
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 6, 226, 10, 10, 0);
	gfxText(20, 227, "START", 1, 0xE2E6EB);
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 66, 226, 10, 10, 0);
	gfxText(80, 227, "BACK", 1, 0xE2E6EB);
}

static void drawOptions(void)
{
	drawTitleBackground();
	gfxFillRect(24, 36, 272, 168, 0x0A111B);
	gfxTextCentered(44, "AJUSTES", 2, 0xF2B851);
	/* Ajustes del original adaptados a PS1: sin efectos pesados
	 * ni resoluciones de PC; solo lo que la consola soporta. */
	static const char *labels[3] = { "MUSICA", "SCREEN SHAKE", "VIDEO" };
	char values[3][24];
	snprintf(values[0], sizeof(values[0]), "< %s >", optMusic ? "ON" : "OFF");
	snprintf(values[1], sizeof(values[1]), "< %s >", optShake ? "ON" : "OFF");
	snprintf(values[2], sizeof(values[2]), "320X240 NTSC");
	for (int i = 0; i < 3; ++i) {
		int y = 76 + i * 18;
		uint32_t c = (i == optSel) ? 0xF1F3F6 : 0x8FA3B5;
		gfxText(52, y, labels[i], 1, c);
		int vw = gfxTextWidth(values[i], 1);
		gfxText(284 - vw, y, values[i], 1, (i == optSel) ? 0xF2B851 : 0x8FA3B5);
		if (i == optSel)
			gfxFillRect(40, y + 1, 6, 6, 0xF2B851);
	}
	gfxTextCentered(140, "LEFT/RIGHT: CHANGE  D-PAD: MOVE", 1, 0xB9C6D4);
	gfxTextCentered(156, "MOVE: LEFT STICK OR D-PAD", 1, 0xB9C6D4);
	gfxTextCentered(172, "WEAPONS FIRE AUTOMATICALLY", 1, 0xB9C6D4);
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 96, 188, 14, 14, 0);
	gfxText(114, 191, "TO RETURN", 1, 0xF2B851);
}

static void drawShop(void)
{
	if (gameAssets.shopbg.pixels)
		gfxBlit(&gameAssets.shopbg, 0, 0, SCREEN_W, SCREEN_H, 0);
	else {
		gfxClear(0x101723);
		gfxFillRect(0, 0, SCREEN_W, 31, 0x0A1019);
	}

	char title[40];
	sprintf(title, "SHOP AFTER WAVE %d", waveNumber);
	gfxTextCentered(4, title, 2, 0xF2B851);

	if (shopHpMode()) {
		gfxText(246, 22, "HP", 1, 0xEF7770);
		sprintf(title, "%d", (int)g_derived.maxHp);
		gfxText(266, 22, title, 1, 0xEF7770);
	} else {
		if (gameAssets.matui.pixels) gfxBlit(&gameAssets.matui, 246, 20, 10, 10, 0);
		gfxText(260, 22, "GOLD", 1, 0xE2E6EB);
		sprintf(title, "%d", gold);
		gfxText(288, 22, title, 1, 0xF2B851);
	}

	/*4 tarjetas con íconos y stats reales del item. */
	for (int i = 0; i < 4; ++i) {
		int x = 4 + i * 79;
		int y = 34;
		uint32_t border = (i == shopSelection) ? 0xF2B851 : 0x636B73;
		gfxFillRect(x, y, 74, 144, border);
		gfxFillRect(x + 2, y + 2, 70, 140, 0x1A2027);

		if (shopOffers[i] < 0) {
			gfxText(x + 14, y + 64, "EMPTY", 1, 0x77818B);
			continue;
		}
		int w = 0;
		if (shopOfferWeapon[i]) {
			/* ---- tarjeta de ARMA: icono, nombre, stats ---- */
			const WeaponDef &wpn = kGenWeapons[shopOffers[i]];
			if (gameAssets.icon[i].pixels)
				gfxBlit(&gameAssets.icon[i], x + 19, y + 8, 36, 36, 0);
			else
				gfxFillRect(x + 27, y + 16, 20, 20, 0x354250);
			char nm[40];
			snprintf(nm, sizeof(nm), "%s", wpn.name);
			w = gfxTextWidth(nm, 1);
			int nameY = y + 50;
			if (w > 70) {
				int split = -1;
				for (int c = (int)strlen(nm) - 1; c > 0; --c) {
					if (nm[c] != ' ') continue;
					nm[c] = 0;
					if (gfxTextWidth(nm, 1) <= 70) { split = c; break; }
					nm[c] = ' ';
				}
				if (split > 0) {
					w = gfxTextWidth(nm, 1);
					gfxText(x + (74 - w) / 2, y + 44, nm, 1, 0xF1F3F6);
					const char *rest = wpn.name + split + 1;
					w = gfxTextWidth(rest, 1);
					gfxText(x + (74 - w) / 2, y + 55, rest, 1, 0xF1F3F6);
					nameY = y + 66;
				} else {
					nm[11] = 0;
					w = gfxTextWidth(nm, 1);
					gfxText(x + (74 - w) / 2, nameY, nm, 1, 0xF1F3F6);
				}
			} else {
				gfxText(x + (74 - w) / 2, nameY, nm, 1, 0xF1F3F6);
			}
			char txt[32];
			int effY = nameY + 16;
			snprintf(txt, sizeof(txt), "TIER %d", wpn.tier);
			w = gfxTextWidth(txt, 1);
			gfxText(x + (74 - w) / 2, effY, txt, 1, 0xE8C27A);
			snprintf(txt, sizeof(txt), "DMG %d", wpn.damage);
			w = gfxTextWidth(txt, 1);
			gfxText(x + (74 - w) / 2, effY + 12, txt, 1, 0xB9C6D4);
			snprintf(txt, sizeof(txt), "CD %d.%d", wpn.cooldown / 60, (wpn.cooldown * 10 / 60) % 10);
			w = gfxTextWidth(txt, 1);
			gfxText(x + (74 - w) / 2, effY + 24, txt, 1, 0xB9C6D4);
			snprintf(txt, sizeof(txt), "RNG %d", wpn.maxRange);
			w = gfxTextWidth(txt, 1);
			gfxText(x + (74 - w) / 2, effY + 36, txt, 1, 0xB9C6D4);
		} else {
		const ItemDef &item = kGenItems[shopOffers[i]];
		if (gameAssets.icon[i].pixels)
			gfxBlit(&gameAssets.icon[i], x + 19, y + 8, 36, 36, 0);
		else
			gfxFillRect(x + 27, y + 16, 20, 20, 0x354250);

		/* nombre: hasta2 líneas si no entra en70px */
		char nm[40];
		snprintf(nm, sizeof(nm), "%s", item.name);
		w = gfxTextWidth(nm, 1);
		int nameY = y + 50;
		if (w > 70) {
			int split = -1;
			for (int c = (int)strlen(nm) - 1; c > 0; --c) {
				if (nm[c] != ' ') continue;
				nm[c] = 0;
				if (gfxTextWidth(nm, 1) <= 70) { split = c; break; }
				nm[c] = ' ';
			}
			if (split > 0) {
				w = gfxTextWidth(nm, 1);
				gfxText(x + (74 - w) / 2, y + 44, nm, 1, 0xF1F3F6);
				const char *rest = item.name + split + 1;
				w = gfxTextWidth(rest, 1);
				gfxText(x + (74 - w) / 2, y + 55, rest, 1, 0xF1F3F6);
				nameY = y + 66; /* los efectos bajan */
			} else {
				nm[11] = 0;
				w = gfxTextWidth(nm, 1);
				gfxText(x + (74 - w) / 2, nameY, nm, 1, 0xF1F3F6);
			}
		} else {
			gfxText(x + (74 - w) / 2, nameY, nm, 1, 0xF1F3F6);
		}

		/* hasta2 efectos */
		char txt[32];
		int effY = nameY + 16;
		for (int e = 0; e < item.effCount && e < 2; ++e) {
			const EffectDef &ef = kGenEffects[item.effOff + e];
			formatEffect(txt, sizeof(txt), ef.key, ef.value, ef.sign);
			w = gfxTextWidth(txt, 1);
			if (w > 70) {
				txt[11] = 0;
				w = gfxTextWidth(txt, 1);
			}
			gfxText(x + (74 - w) / 2, effY + e * 12, txt, 1, 0xB9C6D4);
		}
		if (item.effCount > 2) {
			sprintf(txt, "+%d MORE", item.effCount - 2);
			w = gfxTextWidth(txt, 1);
			gfxText(x + (74 - w) / 2, effY + 2 * 12, txt, 1, 0x77818B);
		}
		}

		char priceText[24];
		if (shopBought[i]) sprintf(priceText, "BOUGHT");
		else sprintf(priceText, "%d %s", shopCurPrice(shopPrice[i]), shopHpMode() ? "HP" : "G");
		w = gfxTextWidth(priceText, 1);
		uint32_t pc = shopBought[i] ? 0x77D89B :
			(shopCanAfford(shopPrice[i]) ? 0xF2B851 : 0xEF7770);
		gfxText(x + (74 - w) / 2, y + 124, priceText, 1, pc);
		if (shopLocked[i] && !shopBought[i]) {
			const char *lk = "LOCKED";
			int lw = gfxTextWidth(lk, 1);
			gfxText(x + (74 - lw) / 2, y + 136, lk, 1, 0xE8C27A);
		}
	}

	/* Botones: REROLL (4) y START WAVE (5). */
	int rb = (shopSelection == 4) ? 0xF2B851 : 0x4B5661;
	gfxFillRect(6, 186, 110, 20, rb);
	gfxFillRect(8, 188, 106, 16, (shopSelection == 4) ? 0x35313A : 0x1B2531);
	char rollText[28];
	sprintf(rollText, "REROLL %d %s", shopCurPrice(rerollPrice()), shopHpMode() ? "HP" : "G");
	int w = gfxTextWidth(rollText, 1);
	gfxText(6 + (110 - w) / 2, 193, rollText, 1,
		shopCanAfford(rerollPrice()) ? 0xF1F3F6 : 0xEF7770);

	int sb = (shopSelection == 5) ? 0xF2B851 : 0x4B5661;
	gfxFillRect(130, 186, 184, 20, sb);
	gfxFillRect(132, 188, 180, 16, (shopSelection == 5) ? 0x35313A : 0x1B2531);
	char nextWaveText[32];
	sprintf(nextWaveText, "START WAVE %d", waveNumber + 1);
	w = gfxTextWidth(nextWaveText, 1);
	gfxText(130 + (184 - w) / 2, 193, nextWaveText, 1, 0xF1F3F6);

	gfxText(4, 216, "L/R PICK  D/DOWN BTNS", 1, 0xE2E6EB);
	if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 166, 212, 12, 12, 0);
	gfxText(182, 216, "BUY", 1, 0xE2E6EB);
	if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 230, 212, 12, 12, 0);
	gfxText(246, 216, "NEXT", 1, 0xE2E6EB);
	gfxText(4, 228, "SELECT LOCK ITEM", 1, 0xE2E6EB);
}

static void drawEnd(void)
{
	drawPlayfieldBackground();
	if (won) {
		gfxTextCentered(80, "ALL 20 WAVES CLEAR", 2, 0xF2B851);
		char result[48];
		sprintf(result, "KILLS %d   LEVEL %d", killCount, level + 1);
		gfxTextCentered(110, result, 1, 0xF1F3F6);
		if (gameAssets.keycross.pixels) gfxBlit(&gameAssets.keycross, 110, 140, 14, 14, 0);
		gfxText(130, 143, "TO PLAY AGAIN", 1, 0xB9C6D4);
		if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 110, 166, 14, 14, 0);
		gfxText(130, 169, "TO MENU", 1, 0xB9C6D4);
		return;
	}
	/* Derrota: todos los enemigos mueren, uno tras otro. */
	{
		int idx = 0;
		for (int i = 0; i < MAX_ENEMIES; ++i) {
			const Enemy &e = enemies[i];
			if (!e.active) continue;
			int deathAt = 15 + idx * 7;
			++idx;
			if (endT < deathAt) {
				drawEnemy(e);
			} else {
				int left = deathAt + 18 - endT;
				if (left > 0) {
					int sz = (int)(e.size * left / 18.0f);
					if (sz < 2) sz = 2;
					gfxEllipse(WX((int)e.x), WY((int)e.y), WS(sz + 2), WS(sz + 2), 0xD75555);
					gfxEllipse(WX((int)e.x), WY((int)e.y), WS(sz), WS(sz), 0xF28B82);
				}
			}
		}
	}
	/* "perdiste" aparece letra por letra, lento. */
	{
		static const char *msg = "perdiste";
		int letters = (endT - 45) / 28;
		if (letters < 0) letters = 0;
		if (letters > 8) letters = 8;
		if (letters > 0) {
			char buf[16];
			memcpy(buf, msg, (size_t)letters);
			buf[letters] = 0;
			int w = gfxTextWidth(buf, 3);
			gfxText((SCREEN_W - w) / 2, 92, buf, 3, 0xEF4038);
		}
		if (letters >= 8) {
			char result[48];
			sprintf(result, "KILLS %d   LEVEL %d", killCount, level + 1);
			gfxTextCentered(140, result, 1, 0xF1F3F6);
			if (endT >= 300 && gameAssets.keycross.pixels)
				gfxBlit(&gameAssets.keycross, 110, 166, 14, 14, 0);
			if (endT >= 300)
				gfxText(130, 169, "TO PLAY AGAIN", 1, 0xB9C6D4);
			if (gameAssets.keycircle.pixels) gfxBlit(&gameAssets.keycircle, 110, 192, 14, 14, 0);
			gfxText(130, 195, "TO MENU", 1, 0xB9C6D4);
		}
	}
}

/* ------------------------------------------------------------------ */
/* Interfaz pública                                                    */
/* ------------------------------------------------------------------ */

static int sceneForScreen(int s)
{
	switch (s) {
		case SCREEN_MENU:
		case SCREEN_OPTIONS:
		case SCREEN_CREDITS:  return SCENE_MENU;
		case SCREEN_SPLASH1:
		case SCREEN_SPLASH2:  return SCENE_SPLASH;
		case SCREEN_SELECT:   return SCENE_SELECT;
		case SCREEN_SELECT_WEAPON: return SCENE_WEAPONS;
		case SCREEN_SELECT_PET:    return SCENE_PET;
		case SCREEN_SELECT_ZONE:   return SCENE_SELECT;
		case SCREEN_SHOP:     return SCENE_SHOP;
		default:              return SCENE_GAME;
	}
}

void gameInit(void)
{
	running = 1;
#ifndef GAME_DEBUG
	screen = SCREEN_SPLASH1;
#else
	screen = SCREEN_MENU;
#endif
	splashT = 0;
	endT = 0;
	menuSelection = 0;
	selCharacter = 0;
	selWeapon = -1;
	weaponCursor = 0;
	petCursor = 0;
	petActive = 0;
	g_beastMaster = 0;
	selZone = 0;
	srand(1);
	assetsEnterScene(SCENE_MENU);
}

void gameUpdate(float dt, const PadHeld *pad)
{
	curPad = *pad;
	inputFrame(pad);
	updateGame(dt);
	++frameCounter;
	/* Música según la pantalla (fade en platform). */
	{
		static int lastMusicScreen = -1;
		static int lastMusicOpt = -1;
		if ((int)screen != lastMusicScreen || optMusic != lastMusicOpt) {
			int m = 0;
			switch (screen) {
			case SCREEN_PLAY: case SCREEN_LEVELUP: case SCREEN_PAUSE: m = 2; break;
			case SCREEN_SHOP: m = 1; break;
			default: m = 0; break;
			}
			platformMusic(optMusic ? m : -1);
			lastMusicScreen = (int)screen;
			lastMusicOpt = optMusic;
		}
		platformAudioFrame();
	}
	/* Streaming de texturas: cargar solo los assets de la escena actual. */
	if (assetsEnterScene(sceneForScreen(screen))) {
		if (screen == SCREEN_PLAY) { loadWeaponAssets(); assetsLoadEnemies(); }
		else if (screen == SCREEN_SELECT) g_charPageFirst = -1;
		else if (screen == SCREEN_SELECT_WEAPON) loadSelWeaponIcons();
		else if (screen == SCREEN_SELECT_PET) loadPetIcons();
	}
	{
		/* Splash: una pantalla por vez (SPLASH1 y SPLASH2 comparten escena). */
		static int splashLoaded = 0;
		if (screen == SCREEN_SPLASH1 && splashLoaded != 1) { assetsLoadSplash(1); splashLoaded = 1; }
		else if (screen == SCREEN_SPLASH2 && splashLoaded != 2) { assetsLoadSplash(2); splashLoaded = 2; }
		else if (screen != SCREEN_SPLASH1 && screen != SCREEN_SPLASH2) splashLoaded = 0;
	}
	/* Íconos del shop: se cargan cuando la escena ya está montada. */
	if (screen == SCREEN_SHOP && shopIconsDirty) {
		char idbuf[4][64];
		const char *ids[4];
		for (int i = 0; i < 4; ++i) {
			if (shopOffers[i] < 0) { ids[i] = NULL; continue; }
			if (shopOfferWeapon[i])
				snprintf(idbuf[i], sizeof(idbuf[i]), "wi_%s", kGenWeapons[shopOffers[i]].key);
			else
				snprintf(idbuf[i], sizeof(idbuf[i]), "icon_%s", kGenItems[shopOffers[i]].id);
			ids[i] = idbuf[i];
		}
		assetsLoadIcons(ids, 4);
		shopIconsDirty = 0;
	}
}

void gameRender(void)
{
	switch (screen) {
		case SCREEN_SPLASH1:
		case SCREEN_SPLASH2: drawSplash(); break;
		case SCREEN_MENU:    drawMenu(); break;
		case SCREEN_OPTIONS: drawOptions(); break;
		case SCREEN_CREDITS: drawCredits(); break;
		case SCREEN_SELECT:  drawSelect(); break;
		case SCREEN_SELECT_WEAPON: drawSelectWeapon(); break;
		case SCREEN_SELECT_PET:    drawSelectPet(); break;
		case SCREEN_SELECT_ZONE:   drawSelectZone(); break;
		case SCREEN_SHOP:    drawShop(); break;
		case SCREEN_PLAY:
		case SCREEN_LEVELUP:
		case SCREEN_PAUSE:   drawGame(); break;
		default:             drawEnd(); break;
	}
	if (g_debugHud) {
		char buf[56];
		snprintf(buf, sizeof(buf), "TEX ARENA %d USED %d", assetsDiagArenaSize(), assetsDiagArenaUsed());
		gfxText(2, 226, buf, 1, 0xFF5555);
		snprintf(buf, sizeof(buf), "FALLO %s COD %d", assetsDiagFailName(), assetsDiagFailCode());
		gfxText(2, 233, buf, 1, 0xFF5555);
	}
}

int gameWantsExit(void)
{
	return !running;
}

#ifdef GAME_DEBUG
int gameScreenState(void) { return (int)screen; }
int gameKills(void) { return killCount; }
int gameLevel(void) { return level; }

void gameDebug(int s, int w, int g)
{
	screen = (ScreenState)s;
	won = w;
	if (g >= 0) gold = g;
	if (screen == SCREEN_LEVELUP) {
		level = 2;
		currentXp = 3.0f;
		upgradeSelection = 0;
		generateLevelUpOffers();
	}
	if (screen == SCREEN_SHOP) {
		shopRerollCount = 0;
		memset(shopBought, 0, sizeof(shopBought));
		shopGenerateOffers();
	}
	if (screen == SCREEN_END) {
		killCount = 17;
		level = 3;
		endT = 40;
	}
	if (screen == SCREEN_SPLASH1 || screen == SCREEN_SPLASH2) {
		splashT = 60; /* pleno (sin fundido) para la captura */
	}
}


/* ---- Lote 3: hooks de prueba (solo host) ---- */
int gameDebugEliteCount(void) { return g_eliteSchedCount; }

int gameDebugEliteAt(int i, int *wave, int *type, int *enemyId)
{
	if (i < 0 || i >= g_eliteSchedCount) return 0;
	if (wave) *wave = g_eliteSched[i].wave;
	if (type) *type = g_eliteSched[i].type;
	if (enemyId) *enemyId = g_eliteSched[i].enemyId;
	return 1;
}

float gameDebugSpawnTestEnemy(int enemyId, int kind, float *dmgOut)
{
	/* limpia el campo y spawnea junto al jugador para medir */
	memset(enemies, 0, sizeof(enemies));
	if (!spawnEnemy(enemyId, kind)) return -1.0f;
	for (int i = 0; i < MAX_ENEMIES; ++i) {
		if (!enemies[i].active) continue;
		if (dmgOut) *dmgOut = enemies[i].damage;
		return enemies[i].maxHp;
	}
	return -1.0f;
}

int gameDebugWave(void) { return waveNumber; }

void gameDebugSetZone(int z) { selZone = z; }

int gameDebugHoles(void) { return g_holeCount; }

void gameDebugDropBox(int tier) { spawnBoxAt(playerX + 40.0f, playerY, tier); }

int gameDebugItemCount(const char *id) { return itemOwnedCount(id); }

void gameDebugStealOffer(int i) { doSteal(i); }

int gameDebugStealsLeft(void) { return g_shopStealsLeft; }

int gameDebugPendingElites(void) { return g_pendingElitesNext; }

int gameDebugEliteKills(void) { return g_elitesKilled + g_bossesKilled; }

int gameDebugEnemyKindCount(int kind)
{
	int n = 0;
	for (int i = 0; i < MAX_ENEMIES; ++i)
		if (enemies[i].active && enemies[i].kind == kind) ++n;
	return n;
}

int gameDebugStructureCount(void)
{
	int n = 0;
	for (int i = 0; i < MAX_STRUCTURES; ++i) if (structures[i].active) ++n;
	return n;
}

int gameDebugStructurePos(int i, float *x, float *y)
{
	for (int k = 0; k < MAX_STRUCTURES; ++k) {
		if (!structures[k].active) continue;
		if (i == 0) {
			if (x) *x = structures[k].x;
			if (y) *y = structures[k].y;
			return 1;
		}
		--i;
	}
	return 0;
}

void gameDebugRespawnStructures(void) { spawnStructures(); }

/* Arranca una run con un personaje/arma concretos (solo host). */
void gameDebugRun(const char *charKey, const char *weaponKey, int tier)
{
	selCharacter = 0;
	for (int i = 0; i < kGenCharacterCount; ++i)
		if (strcmp(kGenCharacters[i].key, charKey) == 0) { selCharacter = i; break; }
	selWeapon = (weaponKey && weaponKey[0]) ? kGenFindWeapon(weaponKey, tier) : -1;
	selZone = 0; /* zona crash (offsets saneados {0,20,40,60}) */
	platformLog("TRACE gameDebugRun char=%s weapon=%s/%d sel=%d\n",
	            charKey, weaponKey ? weaponKey : "-", tier, selWeapon);
	resetRun();
}


/* Solo host: fusiona si ya hay misma arma+tier; si no, equipa en ranura libre. */
void gameDebugAddWeapon(const char *key, int tier)
{
	int idx = kGenFindWeapon(key, tier);
	if (idx < 0) return;
	for (int sl = 0; sl < wSlotCount; ++sl) {
		const WeaponDef *eq = &kGenWeapons[wSlotWeapon[sl]];
		if (eq->tier == kGenWeapons[idx].tier && strcmp(eq->key, key) == 0) {
			int ni = kGenFindWeapon(key, tier + 1);
			if (ni >= 0) wSlotWeapon[sl] = ni;
			statsRefresh();
			return;
		}
	}
	if (wSlotCount < 6) wSlotWeapon[wSlotCount++] = idx;
	statsRefresh();
}

int gameDebugWeaponCount(void) { return wSlotCount; }
int gameDebugWeaponTier(int slot)
{
	return (slot >= 0 && slot < wSlotCount) ? kGenWeapons[wSlotWeapon[slot]].tier : -1;
}
void gameDebugGiveItem(const char *id)
{
	for (int i = 0; i < kGenItemCount; ++i) {
		if (strcmp(kGenItems[i].id, id) != 0) continue;
		ownedItems[i]++;
		const ItemDef &item = kGenItems[i];
		for (int e = 0; e < item.effCount; ++e) {
			const EffectDef &ef = kGenEffects[item.effOff + e];
			statsApplyEffectDef(&ef);
		}
		break;
	}
	statsRefresh();
}
void gameDebugBuyOffer(int i) { buyShopItem(i); }
void gameDebugShopLock(int i)
{
	if (i >= 0 && i < 4 && !shopBought[i] && shopOffers[i] >= 0 &&
	    g_statAccum[ST_DISABLE_ITEM_LOCKING] == 0.0f)
		shopLocked[i] = !shopLocked[i];
}
int gameDebugShopOffer(int i)
{
	if (i < 0 || i >= 4 || shopOffers[i] < 0) return -9999;
	return shopOfferWeapon[i] ? shopOffers[i] : -(shopOffers[i] + 1);
}
int gameDebugShopOfferWeapon(int i) { return (i >= 0 && i < 4) ? shopOfferWeapon[i] : 0; }
int gameDebugShopPrice(int i) { return (i >= 0 && i < 4) ? shopPrice[i] : 0; }
void gameDebugReroll(void) { doReroll(); }
void gameDebugSetHp(float v) { playerHp = v; }
void gameDebugPlayerHit(void) { statsTempOnHit(); }

void gameDebugEndWave(void) { endWave(); }
int gameDebugGold(void) { return gold; }
int gameDebugClassBonus(const char *stat)
{
	if (wSlotCount <= 0) return 0;
	return (int)classBonus(&kGenWeapons[wSlotWeapon[0]], stat);
}
float gameDebugHp(void) { return playerHp; }
float gameDebugMaxHp(void) { return playerMaxHp; }

/* Carga de prueba (solo host): lanzallamas + torreta + arboles + bot +
 * avispa + minas + quemado/explosiones, para capturar la Fase 3b-5. */
void gameDebugFx(void)
{
	int fw = kGenFindWeapon("flamethrower", 2);
	if (fw >= 0) { wSlotWeapon[0] = fw; wSlotCount = 1; }
	g_statAccum[ST_ITEM_TURRET] = 1;
	g_statAccum[ST_TREES] = 2;
	g_statAccum[ST_WANDERING_BOT] = 1;
	g_statAccum[ST_TREE_TURRETS] = 1;
	g_statAccum[ST_STRUCTURE_ATTACK_SPEED] = 25;
	g_statAccum[ST_ENGINEERING] = 6;
	g_statAccum[ST_BURN_WEAPON] = 4;
	g_statAccum[ST_FIRE_PUDDLE] = 1;
	g_statAccum[ST_FIRE_EXPLOSION] = 1;
	g_statAccum[ST_BURNING_SPREAD] = 1;
	g_statAccum[ST_EXPLODE_ON_HIT] = 1;
	g_statAccum[ST_HEAL_ON_KILL] = 25;
	g_statAccum[ST_EXPLOSION_DAMAGE] = 15;
	g_statAccum[ST_EXPLOSION_SIZE] = 20;
	const char *ids[] = { "landmines", "clockwork_wasp", "garden", "turret_flame" };
	for (unsigned n = 0; n < sizeof(ids) / sizeof(ids[0]); ++n)
		for (int i = 0; i < kGenItemCount; ++i)
			if (strcmp(kGenItems[i].id, ids[n]) == 0) ownedItems[i]++;
	spawnStructures();
	platformLog("TRACE gameDebugFx cargado\n");
}
#endif
