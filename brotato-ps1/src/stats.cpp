#include "stats.h"
#include "data_gen.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

float g_statAccum[ST_COUNT];
static float g_gainMod[ST_COUNT]; /* % de ganancia por stat (personaje) */
static int g_charIdx = -1;
DerivedStats g_derived;

/* Claves reales del juego (extraídas de los .tres de items/mejoras). */
static const char *STAT_KEYS[ST_COUNT] = {
	"stat_max_hp",
	"stat_hp_regeneration",
	"stat_armor",
	"stat_dodge",
	"stat_speed",
	"stat_percent_damage",
	"stat_damage",
	"stat_melee_damage",
	"stat_ranged_damage",
	"stat_elemental_damage",
	"stat_attack_speed",
	"stat_luck",
	"stat_crit_chance",
	"stat_crit_damage",
	"stat_lifesteal",
	"stat_range",
	"xp_gain",
	"pickup_range",
	"stat_harvesting",
	"number_of_enemies",
	"knockback",
	"piercing",
	"enemy_health",
	"enemy_damage",
	"enemy_speed",
	"lose_hp_per_second",
	"heal_when_pickup_gold",
	"chance_double_gold",
	"hp_start_wave",
	"hp_start_next_wave",
	"gain_pct_gold_start_wave",
	"items_price",
	"free_rerolls",
	"harvesting_growth",
	"instant_gold_attracting",
	"stat_engineering",
	"explosion_damage",
	"explosion_size",
	"explode_on_hit",
	"explode_on_death",
	"explode_on_consumable",
	"explode_on_consumable_burning",
	"explode_when_below_hp",
	"fire_explosion",
	"fire_puddle_on_burning_death",
	"burning_cooldown_reduction",
	"burning_enemy_hp_percent_damage",
	"burning_spread",
	"bonus_damage_against_targets_above_hp",
	"bonus_non_elemental_damage_against_burning_targets",
	"burn_weapon",
	"gold_on_crit_kill",
	"heal_on_crit_kill",
	"heal_on_kill",
	"hit_protection",
	"pierce_on_crit",
	"piercing_damage",
	"time_shift_on_hit",
	"knockback_aura",
	"reload_when_pickup_gold",
	"enemy_gold_drops",
	"bounce",
	"dodge_cap",
	"damage_against_bosses",
	"structure",
	"structure_attack_speed",
	"structures_can_crit",
	"tree_turrets",
	"trees",
	"trees_start_wave",
	"one_shot_trees",
	"wandering_bot",
	"max_turret_count",
	"consumable_heal",
	"consumable_heal_over_time",
	"consumable_heal_percent",
	"item_turret",
	"item_garden",
	"item_builder_turret_0",
	"next_level_xp_needed",
	"weapons_price",
	"weapon_slot",
	"weapon_slot_upgrades",
	"no_ranged_weapons",
	"no_melee_weapons",
	"max_melee_weapons",
	"max_ranged_weapons",
	"min_weapon_tier",
	"max_weapon_tier",
	"no_duplicate_weapons",
	"no_heal",
	"die_in_one_hit",
	"no_cure_between_wave",
	"pacifist",
	"no_level_upgrades",
	"materials_as_health",
	"effect_no_weapon_in_shop",
	"explode_on_overkill",
	"enemy_fruit_drops",
	"poisoned_fruit",
	"increase_material_value",
	"effect_mixing_up_wave",
	"projectiles",
	"accuracy",
	"materials",
	"gold",
	"minimum_weapons_in_shop",
	"all_weapons_count_for_sets",
	"weapon_set_bonus",
	"hp_shop",
	"destroy_weapons",
	"lock_current_weapons",
	"disable_item_locking",
	"stat_curse",
	"crate_chance",
	"effect_crate_give_weapon",
	"more_horde",
	"stronger_elites_on_kill",
	"group_structures",
	"map_size",
	"item_steals",
	"item_steals_spawns_random_elite"
};

int statsKeyToId(const char *key)
{
	for (int i = 0; i < ST_COUNT; i++)
		if (strcmp(key, STAT_KEYS[i]) == 0)
			return i;
	if (strcmp(key, "gold_drops") == 0) return ST_GOLD_DROPS; /* alias */
	return -1;
}


/* Efectos dinámicos por arma (run_data.update_*_bonuses): los pares
 * [stat, valor] con custom_key unique/additional/tier_iv/tier_i_weapon_
 * effects se acumulan en buckets y se multiplican por el conteo de armas
 * correspondiente. El valor se guarda ya multiplicado por la ganancia del
 * stat (en el original la ganancia multiplica al leer el total). */
static float g_dynBucket[4][ST_COUNT];
static float g_dynApplied[ST_COUNT];

static int dynKindOf(const char *ck)
{
	if (!ck || !ck[0]) return -1;
	if (strcmp(ck, "unique_weapon_effects") == 0) return 0;
	if (strcmp(ck, "additional_weapon_effects") == 0) return 1;
	if (strcmp(ck, "tier_iv_weapon_effects") == 0) return 2;
	if (strcmp(ck, "tier_i_weapon_effects") == 0) return 3;
	return -1;
}

float statsGainFactor(int id)
{
	if (id < 0 || id >= ST_COUNT) return 1.0f;
	float g = 1.0f + g_gainMod[id] / 100.0f;
	return g < 0.0f ? 0.0f : g;
}

static void dynBucketAdd(const EffectDef *ef)
{
	if (ef->storage != 1 && ef->storage != 4) return;
	int kind = dynKindOf(ef->customKey);
	if (kind < 0) return;
	int id = statsKeyToId(ef->key);
	if (id < 0) return;
	g_dynBucket[kind][id] += (float)ef->value * statsGainFactor(id);
}

/* Storage REPLACE (2): effects[key] = value (no suma). Delta sobre el
 * ultimo valor fijado, igual que dyn/sets. */
static float g_replaceVal[ST_COUNT];
static float g_replaceApplied[ST_COUNT];
static unsigned char g_replaceOn[ST_COUNT];

/* Pares upgrade_random_weapon (anvil): [stat, valor] para la entrada a
 * tienda (subir un arma aleatoria o sumar el stat si no se puede). */
struct UpgPair { int id; float value; };
static UpgPair g_upgPairs[32];
static int g_upgCount = 0;

static void replaceDelta(void)
{
	for (int id = 0; id < ST_COUNT; ++id) {
		float tgt = g_replaceOn[id] ? g_replaceVal[id] : 0.0f;
		g_statAccum[id] += tgt - g_replaceApplied[id];
		g_replaceApplied[id] = tgt;
	}
}

void statsReplaceInitApplied(void)
{
	for (int id = 0; id < ST_COUNT; ++id)
		g_replaceApplied[id] = g_replaceOn[id] ? g_replaceVal[id] : 0.0f;
}

int statsUpgRandomCount(void) { return g_upgCount; }
int statsUpgRandomStat(int i) { return (i >= 0 && i < g_upgCount) ? g_upgPairs[i].id : -1; }
float statsUpgRandomValue(int i) { return (i >= 0 && i < g_upgCount) ? g_upgPairs[i].value : 0.0f; }

static void upgPairAdd(const EffectDef *ef)
{
	int id = statsKeyToId(ef->key);
	if (id < 0 || g_upgCount >= 32) return;
	g_upgPairs[g_upgCount].id = id;
	g_upgPairs[g_upgCount].value = (float)ef->value * statsGainFactor(id);
	++g_upgCount;
}

static int tempRoute(const EffectDef *ef); /* definido mas abajo */

/* Al cargar partida: solo buckets/valores fijados, sin tocar el acumulado. */
void statsCollectDyn(const EffectDef *ef)
{
	if (ef->storage == 2) {
		int id = statsKeyToId(ef->key);
		if (id >= 0) {
			g_replaceVal[id] = (float)ef->value * statsGainFactor(id);
			g_replaceOn[id] = 1;
		}
		return;
	}
	dynBucketAdd(ef);
	if ((ef->storage == 1 || ef->storage == 4) && ef->customKey &&
	    strcmp(ef->customKey, "upgrade_random_weapon") == 0)
		upgPairAdd(ef);
	tempRoute(ef);
}


/* Temp stats (TempStats del original): stats temporales por estado o
 * evento durante la oleada, que se SUMAN al total (Utils.get_stat =
 * RunData + TempStats + LinkedStats) y se resetean entre oleadas. Al
 * entrar a un bucket se guarda el valor ya multiplicado por la ganancia
 * (en el original la ganancia multiplica al leer el temp). */
static float g_tempMoveBucket[ST_COUNT];   /* temp_stats_while_moving */
static float g_tempIdleBucket[ST_COUNT];   /* temp_stats_while_not_moving */
static float g_tempBelowBucket[ST_COUNT];  /* stats_below_half_health */
static float g_tempNextActive[ST_COUNT];   /* stats_next_wave de esta oleada */
static float g_tempNextPending[ST_COUNT];  /* stats_next_wave comprados */
static float g_tempEventBucket[ST_COUNT];  /* on_hit / on_dodge / consumable_max */
static float g_eowBucket[ST_COUNT];        /* stats_end_of_wave (permanentes) */
static float g_levelBucket[ST_COUNT];      /* stats_on_level_up (permanentes) */
static float g_tempApplied[ST_COUNT];
static int g_pctMove[2];                   /* percent_materials moviendose: {pct, cap} */
static int g_pctIdle[2];                   /* percent_materials quieto */
struct TempPairG { int id; float value; }; /* valor ya con ganancia */
static TempPairG g_onHitPairs[8]; static int g_onHitCount = 0;
static TempPairG g_onDodgePairs[8]; static int g_onDodgeCount = 0;
static TempPairG g_consumablePairs[8]; static int g_consumableCount = 0;
struct IntervalEntry { int id; float value; int interval; int resetOnHit; float gained; };
static IntervalEntry g_intervals[16]; static int g_intervalCount = 0;
struct StatDmgPair { int id; int value; int chance; };
static StatDmgPair g_statDmg[3][16]; static int g_statDmgCount[3];
static StatDmgPair g_ripostePairs[8]; static int g_riposteCount = 0;
static StatDmgPair g_healDodgePairs[8]; static int g_healDodgeCount = 0;
static int g_tempMoving = -1; /* -1 = inactivo (fuera de oleada) */
static float g_stateTimer = 0.0f;
static float g_waveTimer = 0.0f;
static int g_waveSeconds = 0;

static float tempGained(const EffectDef *ef, int id)
{
	return (float)ef->value * statsGainFactor(id);
}

static int tempApplyTarget(int moving, int belowHalf)
{
	float tgt[ST_COUNT];
	for (int id = 0; id < ST_COUNT; ++id) {
		float sm = g_tempEventBucket[id] + g_tempNextActive[id];
		if (moving > 0) sm += g_tempMoveBucket[id];
		else if (moving == 0) sm += g_tempIdleBucket[id];
		if (belowHalf) sm += g_tempBelowBucket[id];
		tgt[id] = sm;
	}
	for (int i = 0; i < g_intervalCount; ++i) tgt[g_intervals[i].id] += g_intervals[i].gained;
	int changed = 0;
	for (int id = 0; id < ST_COUNT; ++id) {
		float d = tgt[id] - g_tempApplied[id];
		if (d != 0.0f) changed = 1;
		g_statAccum[id] += d;
		g_tempApplied[id] = tgt[id];
	}
	return changed;
}

int statsTickTemp(float dt, int moving, float hp, float maxHp, int *goldIo)
{
	if (moving != g_tempMoving) { g_tempMoving = moving; g_stateTimer = 0.0f; }
	g_stateTimer += dt;
	while (g_stateTimer >= 1.0f) {
		g_stateTimer -= 1.0f;
		int pct = moving ? g_pctMove[0] : g_pctIdle[0];
		int cap = moving ? g_pctMove[1] : g_pctIdle[1];
		if (pct != 0 && goldIo) { /* handle_gold_stat: % del oro cada 1s */
			float val = (float)pct / 100.0f * (float)*goldIo;
			int actual = (int)fabsf(val);
			if (actual < 1) actual = 1;
			if (cap > 0 && actual > cap) actual = cap;
			if (val < 0.0f) { *goldIo -= actual; if (*goldIo < 0) *goldIo = 0; }
			else *goldIo += actual;
		}
	}
	g_waveTimer += dt;
	while (g_waveTimer >= 1.0f) {
		g_waveTimer -= 1.0f;
		++g_waveSeconds; /* _on_OneSecondTimer */
		for (int i = 0; i < g_intervalCount; ++i) {
			IntervalEntry &e = g_intervals[i];
			if (e.interval > 0 && (g_waveSeconds % e.interval) == 0) e.gained += e.value;
		}
	}
	int below = (maxHp > 0.0f && hp * 2.0f < maxHp) ? 1 : 0;
	int changed = tempApplyTarget(moving, below);
	if (changed) statsRecalc();
	return changed;
}

static void tempWaveResetCommon(int activateNext)
{
	memset(g_tempEventBucket, 0, sizeof(g_tempEventBucket));
	for (int i = 0; i < g_intervalCount; ++i) g_intervals[i].gained = 0.0f;
	memset(g_tempNextActive, 0, sizeof(g_tempNextActive));
	if (activateNext) {
		memcpy(g_tempNextActive, g_tempNextPending, sizeof(g_tempNextActive));
		memset(g_tempNextPending, 0, sizeof(g_tempNextPending));
	}
	g_waveTimer = 0.0f; g_waveSeconds = 0; g_stateTimer = 0.0f; g_tempMoving = -1;
	tempApplyTarget(-1, 0);
	statsRecalc();
}

void statsTempStartWave(void) { tempWaveResetCommon(1); }
void statsTempEndWave(void) { tempWaveResetCommon(0); }

void statsTempOnHit(void)
{
	for (int i = 0; i < g_onHitCount; ++i)
		g_tempEventBucket[g_onHitPairs[i].id] += g_onHitPairs[i].value;
	for (int i = 0; i < g_intervalCount; ++i)
		if (g_intervals[i].resetOnHit) g_intervals[i].gained = 0.0f;
}

void statsTempOnDodge(void)
{
	for (int i = 0; i < g_onDodgeCount; ++i)
		g_tempEventBucket[g_onDodgePairs[i].id] += g_onDodgePairs[i].value;
}

void statsTempOnConsumableMax(void)
{
	for (int i = 0; i < g_consumableCount; ++i)
		g_tempEventBucket[g_consumablePairs[i].id] += g_consumablePairs[i].value;
}

void statsApplyEndOfWave(void)
{
	for (int id = 0; id < ST_COUNT; ++id) g_statAccum[id] += g_eowBucket[id];
}

void statsApplyOnLevelUp(void)
{
	for (int id = 0; id < ST_COUNT; ++id) g_statAccum[id] += g_levelBucket[id];
}

int statsRollHealOnDodge(void)
{
	int total = 0;
	for (int i = 0; i < g_healDodgeCount; ++i) {
		int ch = g_healDodgePairs[i].chance;
		if (ch > 0 && (rand() % 100) < ch) total += g_healDodgePairs[i].value;
	}
	return total;
}

int statsRiposteCount(void) { return g_riposteCount; }
void statsRipostePair(int i, int *sid, int *val, int *chance)
{
	*sid = 0; *val = 0; *chance = 0;
	if (i < 0 || i >= g_riposteCount) return;
	*sid = g_ripostePairs[i].id; *val = g_ripostePairs[i].value; *chance = g_ripostePairs[i].chance;
}
int statsStatDmgCount(int kind) { return (kind >= 0 && kind < 3) ? g_statDmgCount[kind] : 0; }
void statsStatDmgPair(int kind, int i, int *sid, int *val, int *chance)
{
	*sid = 0; *val = 0; *chance = 0;
	if (kind < 0 || kind >= 3 || i < 0 || i >= g_statDmgCount[kind]) return;
	*sid = g_statDmg[kind][i].id; *val = g_statDmg[kind][i].value; *chance = g_statDmg[kind][i].chance;
}

/* Enruta los custom_key temporales/triggers a sus buckets. Devuelve 1 si
 * el custom_key era uno de los suyos (aunque el stat no exista). */
static int tempRoute(const EffectDef *ef)
{
	const char *ck = ef->customKey;
	if (!ck || !ck[0]) return 0;
	int isPercent = strcmp(ef->key, "percent_materials") == 0;
	if (strcmp(ck, "temp_stats_while_moving") == 0) {
		if (isPercent) { g_pctMove[0] = ef->value; g_pctMove[1] = ef->value2; return 1; }
		int id = statsKeyToId(ef->key);
		if (id >= 0) g_tempMoveBucket[id] += tempGained(ef, id);
		return 1;
	}
	if (strcmp(ck, "temp_stats_while_not_moving") == 0) {
		if (isPercent) { g_pctIdle[0] = ef->value; g_pctIdle[1] = ef->value2; return 1; }
		int id = statsKeyToId(ef->key);
		if (id >= 0) g_tempIdleBucket[id] += tempGained(ef, id);
		return 1;
	}
	if (strcmp(ck, "temp_stats_per_interval") == 0) {
		int id = statsKeyToId(ef->key);
		if (id >= 0 && ef->interval > 0 && g_intervalCount < 16) {
			IntervalEntry &e = g_intervals[g_intervalCount++];
			e.id = id; e.value = tempGained(ef, id); e.interval = ef->interval;
			e.resetOnHit = ef->resetFlag; e.gained = 0.0f;
		}
		return 1;
	}
	TempPairG *list = NULL; int *lcount = NULL;
	if (strcmp(ck, "temp_stats_on_hit") == 0) { list = g_onHitPairs; lcount = &g_onHitCount; }
	else if (strcmp(ck, "temp_stats_on_dodge") == 0) { list = g_onDodgePairs; lcount = &g_onDodgeCount; }
	else if (strcmp(ck, "consumable_stats_while_max") == 0 ||
	         strcmp(ck, "temp_consumable_stats_while_max") == 0) { list = g_consumablePairs; lcount = &g_consumableCount; }
	if (list) {
		int id = statsKeyToId(ef->key);
		if (id >= 0 && *lcount < 8) {
			list[*lcount].id = id;
			list[*lcount].value = tempGained(ef, id);
			++(*lcount);
		}
		return 1;
	}
	float *bucket = NULL;
	if (strcmp(ck, "stats_below_half_health") == 0) bucket = g_tempBelowBucket;
	else if (strcmp(ck, "stats_next_wave") == 0) bucket = g_tempNextPending;
	else if (strcmp(ck, "stats_end_of_wave") == 0) bucket = g_eowBucket;
	else if (strcmp(ck, "stats_on_level_up") == 0) bucket = g_levelBucket;
	if (bucket) {
		int id = statsKeyToId(ef->key);
		if (id >= 0) bucket[id] += tempGained(ef, id);
		return 1;
	}
	StatDmgPair *dlist = NULL; int *dcount = NULL; int dcap = 0;
	if (strcmp(ck, "dmg_on_dodge") == 0) { dlist = g_ripostePairs; dcount = &g_riposteCount; dcap = 8; }
	else if (strcmp(ck, "heal_on_dodge") == 0) { dlist = g_healDodgePairs; dcount = &g_healDodgeCount; dcap = 8; }
	else if (strcmp(ck, "dmg_when_death") == 0) { dlist = g_statDmg[0]; dcount = &g_statDmgCount[0]; dcap = 16; }
	else if (strcmp(ck, "dmg_when_pickup_gold") == 0) { dlist = g_statDmg[1]; dcount = &g_statDmgCount[1]; dcap = 16; }
	else if (strcmp(ck, "dmg_when_heal") == 0) { dlist = g_statDmg[2]; dcount = &g_statDmgCount[2]; dcap = 16; }
	if (dlist) {
		int id = statsKeyToId(ef->key);
		if (*dcount < dcap) {
			dlist[*dcount].id = id;
			dlist[*dcount].value = ef->value;
			dlist[*dcount].chance = ef->chance;
			++(*dcount);
		}
		return 1;
	}
	return 0;
}

void statsClearDyn(void)
{
	memset(g_dynBucket, 0, sizeof(g_dynBucket));
	memset(g_dynApplied, 0, sizeof(g_dynApplied));
	memset(g_replaceVal, 0, sizeof(g_replaceVal));
	memset(g_replaceApplied, 0, sizeof(g_replaceApplied));
	memset(g_replaceOn, 0, sizeof(g_replaceOn));
	g_upgCount = 0;
	memset(g_tempMoveBucket, 0, sizeof(g_tempMoveBucket));
	memset(g_tempIdleBucket, 0, sizeof(g_tempIdleBucket));
	memset(g_tempBelowBucket, 0, sizeof(g_tempBelowBucket));
	memset(g_tempNextActive, 0, sizeof(g_tempNextActive));
	memset(g_tempNextPending, 0, sizeof(g_tempNextPending));
	memset(g_tempEventBucket, 0, sizeof(g_tempEventBucket));
	memset(g_eowBucket, 0, sizeof(g_eowBucket));
	memset(g_levelBucket, 0, sizeof(g_levelBucket));
	memset(g_tempApplied, 0, sizeof(g_tempApplied));
	memset(g_pctMove, 0, sizeof(g_pctMove));
	memset(g_pctIdle, 0, sizeof(g_pctIdle));
	g_onHitCount = 0; g_onDodgeCount = 0; g_consumableCount = 0;
	g_intervalCount = 0;
	memset(g_statDmgCount, 0, sizeof(g_statDmgCount));
	g_riposteCount = 0; g_healDodgeCount = 0;
	g_tempMoving = -1; g_stateTimer = 0.0f; g_waveTimer = 0.0f; g_waveSeconds = 0;
}

void statsApplyEffectDef(const EffectDef *ef)
{
	if (ef->storage == 2) { /* REPLACE: fija el valor, no suma */
		int id = statsKeyToId(ef->key);
		if (id >= 0) {
			g_replaceVal[id] = (float)ef->value * statsGainFactor(id);
			g_replaceOn[id] = 1;
			replaceDelta();
		}
		return;
	}
	if ((ef->storage == 1 || ef->storage == 4) && ef->customKey && ef->customKey[0]) {
		if (dynKindOf(ef->customKey) >= 0) { dynBucketAdd(ef); return; }
		if (strcmp(ef->customKey, "upgrade_random_weapon") == 0) { upgPairAdd(ef); return; }
		if (tempRoute(ef)) return;
	}
	statsApplyEffect(ef->key, ef->value, ef->sign);
}

static void dynTargetCalc(int u, int t, int t4, int t1, const float *wb, float *out)
{
	int counts[4];
	counts[0] = u; counts[1] = t; counts[2] = t4; counts[3] = t1;
	for (int id = 0; id < ST_COUNT; ++id) {
		float sm = 0.0f;
		for (int k = 0; k < 4; ++k)
			sm += (g_dynBucket[k][id] + (wb ? wb[k * ST_COUNT + id] : 0.0f)) * (float)counts[k];
		out[id] = sm;
	}
}

void statsApplyDynCounts(int u, int t, int t4, int t1, const float *wb)
{
	float tgt[ST_COUNT];
	dynTargetCalc(u, t, t4, t1, wb, tgt);
	for (int id = 0; id < ST_COUNT; ++id) {
		g_statAccum[id] += tgt[id] - g_dynApplied[id];
		g_dynApplied[id] = tgt[id];
	}
}

void statsDynInitApplied(int u, int t, int t4, int t1, const float *wb)
{
	dynTargetCalc(u, t, t4, t1, wb, g_dynApplied);
}

void statsReset(void)
{
	memset(g_statAccum, 0, sizeof(g_statAccum));
	memset(g_gainMod, 0, sizeof(g_gainMod));
	statsClearDyn();
	statsRecalc();
}

void statsApplyEffect(const char *key, int value, int sign)
{
	(void)sign; /* el juego original aplica value tal cual (effect.gd): el
	 * signo solo afecta al texto mostrado, nunca al valor aplicado.
	 * Ej.: weapons_price -95 (sign POSITIVE) debe ser -95, no +95. */
	int id = statsKeyToId(key);
	if (id < 0) return;
	float gain = 1.0f + g_gainMod[id] / 100.0f; /* get_stat_gain (run_data) */
	if (gain < 0.0f) gain = 0.0f;
	g_statAccum[id] += (float)value * gain;
}

void statsSetCharacter(int chr)
{
	g_charIdx = chr;
	memset(g_gainMod, 0, sizeof(g_gainMod));
}

void statsAddGainMod(const char *key, int pct)
{
	int id = statsKeyToId(key);
	if (id >= 0) g_gainMod[id] += (float)pct;
}

void statsRecalc(void)
{
	DerivedStats &d = g_derived;

	/* gain_stat_for_every_stat (chunky, hunter, knight...): bonus derivado
	 * del acumulado de otro stat. Se suma antes de derivar y se retira al
	 * final para no contaminar g_statAccum. Las claves no-stat (materials,
	 * free_weapon_slots, conteos de items...) se ignoran. */
	float extra[ST_COUNT];
	memset(extra, 0, sizeof(extra));
	if (g_charIdx >= 0) {
		for (int i = 0; i < kGenCharScalingCount; ++i) {
			const CharScalingDef &r = kGenCharScalings[i];
			if (r.chr != g_charIdx || r.nb == 0) continue;
			int tgt = statsKeyToId(r.stat);
			int sc = statsKeyToId(r.scaled);
			if (tgt < 0 || sc < 0) continue;
			extra[tgt] += (float)(int)((float)r.value *
				(g_statAccum[sc] / (float)r.nb));
		}
		for (int i = 0; i < ST_COUNT; ++i) g_statAccum[i] += extra[i];
	}

	/* Vida máxima: base10 + bonus */
	d.maxHp = 10.0f + g_statAccum[ST_MAX_HP];

	/* Velocidad: base300 × (1 + %speed/100) */
	d.speed = 300.0f * (1.0f + g_statAccum[ST_SPEED] / 100.0f);

	/* Armadura: redacción plana (se aplica en take_damage) */
	float ar = g_statAccum[ST_ARMOR];
	d.armor = (int)(ar + (ar >= 0.0f ? 0.5f : -0.5f));

	/* Dodge:1 punto =1%, tope60 (get_capped_stat) */
	float dodge = g_statAccum[ST_DODGE];
	float dodgeCapMax = 60.0f + g_statAccum[ST_DODGE_CAP];
	if (dodgeCapMax < 0.0f) dodgeCapMax = 0.0f;
	if (dodge > dodgeCapMax) dodge = dodgeCapMax;
	if (dodge < -100.0f) dodge = -100.0f;
	d.dodgeCap = (int)dodge;

	/* Multiplicador de daño: 1 + %damage/100, mínimo1 (apply_damage_bonus) */
	d.dmgMult = 1.0f + g_statAccum[ST_PCT_DAMAGE] / 100.0f;
	if (d.dmgMult < 1.0f) d.dmgMult = 1.0f;

	/* Crítico: la pistola base10%/×2 + bonus en puntos/% */
	d.critChance = (int)(10.0f + g_statAccum[ST_CRIT_CHANCE]);
	if (d.critChance < 0) d.critChance = 0;
	d.critMult = 2.0f + g_statAccum[ST_CRIT_DAMAGE] / 100.0f;
	if (d.critMult < 1.0f) d.critMult = 1.0f;

	/* Velocidad de ataque: cd = max(MIN, base / (1 + atkspd/100))
	 * (weapon_service.apply_attack_speed_mod_to_cooldown; arma base60). */
	float aspd = g_statAccum[ST_ATTACK_SPEED] / 100.0f;
	float cd = 60.0f / 60.0f; /*60 frames a60fps =1.0s */
	if (aspd < 0.0f)
		cd = cd * (1.0f + (-aspd));
	else
		cd = cd / (1.0f + aspd);
	if (cd < 2.0f / 60.0f) cd = 2.0f / 60.0f; /* MIN_COOLDOWN=2 */
	d.atkCooldown = cd;

	/* XP y recolección */
	d.xpMult = 1.0f + g_statAccum[ST_XP_GAIN] / 100.0f;
	d.pickupRange = 55.0f + g_statAccum[ST_PICKUP_RANGE];
	if (d.pickupRange < 20.0f) d.pickupRange = 20.0f;
	d.extraEnemies = (int)g_statAccum[ST_NUMBER_OF_ENEMIES];

	/* Regeneración: timer = 5 / (1 + (|regen-1| /2.25)) (run_data) */
	float regen = g_statAccum[ST_HP_REGEN];
	if (regen <= 0.0f)
		d.hpRegenTimer = 0.0f;
	else {
		float t = 5.0f / (1.0f + (fabsf(regen - 1.0f) / 2.25f));
		if (t < 0.1f) t = 0.1f;
		d.hpRegenTimer = t;
	}
	for (int i = 0; i < ST_COUNT; ++i) g_statAccum[i] -= extra[i];
}

int statsApplyDamage(int base, int flat)
{
	int v = base + flat + (int)g_statAccum[ST_DAMAGE];
	if (v < 1) v = 1;
	float out = (float)v * g_derived.dmgMult;
	int r = (int)(out + 0.5f);
	return r < 1 ? 1 : r;
}
