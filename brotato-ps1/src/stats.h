/*
 * stats: sistema de estadísticas del jugador (port del GDScript real).
 *
 * Los items y mejoras acumulan efectos por clave (stat_max_hp, ...);
 * statsRecalc() deriva los valores usados en combate con las fórmulas
 * de Brotato (ver comentarios en stats.cpp).
 */
#pragma once

enum StatId {
	ST_MAX_HP = 0,
	ST_HP_REGEN,
	ST_ARMOR,
	ST_DODGE,
	ST_SPEED,
	ST_PCT_DAMAGE,
	ST_DAMAGE, /* stat_damage: daño plano total (mejoras de nivel) */
	ST_MELEE_DAMAGE,
	ST_RANGED_DAMAGE,
	ST_ELEMENTAL_DAMAGE,
	ST_ATTACK_SPEED,
	ST_LUCK,
	ST_CRIT_CHANCE,
	ST_CRIT_DAMAGE,
	ST_LIFESTEAL,
	ST_RANGE,
	ST_XP_GAIN,
	ST_PICKUP_RANGE,
	ST_HARVESTING,
	ST_NUMBER_OF_ENEMIES,
	/* Fase3b-3: efectos especiales de items (antes se ignoraban) */
	ST_KNOCKBACK,
	ST_PIERCING,
	ST_ENEMY_HEALTH,
	ST_ENEMY_DAMAGE,
	ST_ENEMY_SPEED,
	ST_LOSE_HP_PER_SECOND,
	ST_HEAL_ON_GOLD,
	ST_DOUBLE_GOLD_CHANCE,
	ST_HP_START_WAVE,
	ST_HP_START_NEXT_WAVE,
	ST_GOLD_START_WAVE,
	ST_ITEMS_PRICE,
	ST_FREE_REROLLS,
	ST_HARVESTING_GROWTH,
	ST_GOLD_ATTRACT,
	/* Fase 3b-5: efectos pendientes (fuego, explosiones, estructuras) */
	ST_ENGINEERING,
	ST_EXPLOSION_DAMAGE,
	ST_EXPLOSION_SIZE,
	ST_EXPLODE_ON_HIT,
	ST_EXPLODE_ON_DEATH,
	ST_EXPLODE_ON_CONSUMABLE,
	ST_EXPLODE_ON_CONSUMABLE_BURNING,
	ST_EXPLODE_WHEN_BELOW_HP,
	ST_FIRE_EXPLOSION,
	ST_FIRE_PUDDLE,
	ST_BURNING_COOLDOWN_REDUCTION,
	ST_BURNING_ENEMY_HP_PERCENT,
	ST_BURNING_SPREAD,
	ST_BONUS_DMG_ABOVE_HP,
	ST_BONUS_NON_ELEM_VS_BURNING,
	ST_BURN_WEAPON,
	ST_GOLD_ON_CRIT_KILL,
	ST_HEAL_ON_CRIT_KILL,
	ST_HEAL_ON_KILL,
	ST_HIT_PROTECTION,
	ST_PIERCE_ON_CRIT,
	ST_PIERCING_DAMAGE,
	ST_TIME_SHIFT_ON_HIT,
	ST_KNOCKBACK_AURA,
	ST_RELOAD_ON_GOLD,
	ST_GOLD_DROPS,
	ST_BOUNCE,
	ST_DODGE_CAP,
	ST_DAMAGE_VS_BOSSES,
	ST_STRUCTURE_COUNT,
	ST_STRUCTURE_ATTACK_SPEED,
	ST_STRUCTURES_CAN_CRIT,
	ST_TREE_TURRETS,
	ST_TREES,
	ST_TREES_START_WAVE,
	ST_ONE_SHOT_TREES,
	ST_WANDERING_BOT,
	ST_MAX_TURRET_COUNT,
	ST_CONSUMABLE_HEAL,
	ST_CONSUMABLE_HEAL_OVER_TIME,
	ST_CONSUMABLE_HEAL_PERCENT,
	ST_ITEM_TURRET,
	ST_ITEM_GARDEN,
	ST_ITEM_BUILDER_TURRET,
	/* Fase pasivas de personaje: efectos no-stat de los personajes */
	ST_NEXT_LEVEL_XP_NEEDED,
	ST_WEAPONS_PRICE,
	ST_WEAPON_SLOT,
	ST_WEAPON_SLOT_UPGRADES,
	ST_NO_RANGED,
	ST_NO_MELEE,
	ST_MAX_MELEE_WEAPONS,
	ST_MAX_RANGED_WEAPONS,
	ST_MIN_WEAPON_TIER,
	ST_MAX_WEAPON_TIER,
	ST_NO_DUPLICATE_WEAPONS,
	ST_NO_HEAL,
	ST_DIE_IN_ONE_HIT,
	ST_NO_CURE_BETWEEN_WAVE,
	ST_PACIFIST,
	ST_NO_LEVEL_UPGRADES,
	ST_MATERIALS_AS_HEALTH,
	ST_NO_WEAPON_IN_SHOP,
	ST_EXPLODE_ON_OVERKILL,
	ST_ENEMY_FRUIT_DROPS,
	ST_POISONED_FRUIT,
	ST_INCREASE_MATERIAL_VALUE,
	ST_MIXING_UP_WAVE,
	ST_PROJECTILES,
	ST_ACCURACY,
	ST_MATERIALS,
	ST_GOLD_ONCE,
	ST_MINIMUM_WEAPONS_IN_SHOP,
	ST_ALL_WEAPONS_COUNT_FOR_SETS,
	ST_WEAPON_SET_BONUS,
	ST_HP_SHOP,
	ST_DESTROY_WEAPONS,
	ST_LOCK_CURRENT_WEAPONS,
	ST_DISABLE_ITEM_LOCKING,
	/* Lote 3: elites/crates/steals (efectos de personaje) */
	ST_CURSE,
	ST_CRATE_CHANCE,
	ST_CRATE_GIVE_WEAPON,
	ST_MORE_HORDE,
	ST_STRONGER_ELITES_ON_KILL,
	ST_GROUP_STRUCTURES,
	ST_MAP_SIZE,
	ST_ITEM_STEALS,
	ST_ITEM_STEALS_SPAWNS_ELITE,
	ST_COUNT
};

/* Mapea clave de efecto GDScript -> StatId. -1 = efecto no stat (se ignora). */
int statsKeyToId(const char *key);

/* Acumulado del run (base + items + mejoras). */
extern float g_statAccum[ST_COUNT];

/* Valores derivados (se recalculan con statsRecalc). */
struct DerivedStats {
	float maxHp;
	float speed;
	int armor;
	int dodgeCap;      /* puntos de dodge (máx 60) */
	float dmgMult;     /* 1 + %damage/100 */
	int critChance;    /* % con bonus del arma (10) ya incluido */
	float critMult;    /* multiplicador crítico */
	float atkCooldown; /* segundos entre disparos */
	float xpMult;
	float pickupRange;
	int extraEnemies;  /* % extra de enemigos por spawn */
	float hpRegenTimer;/* segundos entre regeneraciones (0 = sin regen) */
};
extern DerivedStats g_derived;

void statsReset(void);
/* sign: 0=positivo(+value), 1=negativo(-value), otro=usa value tal cual */
void statsApplyEffect(const char *key, int value, int sign);
struct EffectDef;
/* Aplica un efecto del pool generado: los pares dyn (unique/additional/
 * tier_iv/tier_i_weapon_effects) van a buckets según su custom_key; el
 * resto se aplica como SUM. */
void statsApplyEffectDef(const EffectDef *ef);
void statsCollectDyn(const EffectDef *ef); /* solo buckets (al cargar partida) */
void statsClearDyn(void);
/* Fija el objetivo dyn = Σ bucket×conteo (weaponBucket: bucket de armas
 * [4*ST_COUNT] o NULL) y aplica el delta sobre el acumulado. */
void statsApplyDynCounts(int uniqueN, int totalN, int tierIVN, int tierIN, const float *weaponBucket);
void statsDynInitApplied(int uniqueN, int totalN, int tierIVN, int tierIN, const float *weaponBucket);
void statsReplaceInitApplied(void); /* tras cargar: fijar aplicados REPLACE */
int statsUpgRandomCount(void);
int statsUpgRandomStat(int i);
float statsUpgRandomValue(int i);
/* Temp stats (TempStats del original): buckets por movimiento/evento,
 * aplicados como delta sobre el acumulado durante la oleada.
 * statsTickTemp devuelve 1 si cambio algun stat derivado (recalcular). */
int statsTickTemp(float dt, int moving, float hp, float maxHp, int *goldIo);
void statsTempOnHit(void);
void statsTempOnDodge(void);
void statsTempOnConsumableMax(void);
void statsTempStartWave(void);
void statsTempEndWave(void);
void statsApplyEndOfWave(void);
void statsApplyOnLevelUp(void);
int statsRollHealOnDodge(void);
int statsRiposteCount(void);
void statsRipostePair(int i, int *sid, int *val, int *chance);
int statsStatDmgCount(int kind); /* 0 al morir enemigo, 1 al recoger oro, 2 al curar */
void statsStatDmgPair(int kind, int i, int *sid, int *val, int *chance);
float statsGainFactor(int id); /* 1 + ganancia% del stat (mín 0) */
void statsSetCharacter(int chr);   /* personaje actual (scaling en statsRecalc) */
void statsAddGainMod(const char *key, int pct); /* effect_increase/reduce_stat_gains */
void statsRecalc(void);

/* Fórmula de daño del jugador: max(1, round(max(1, base+flat) * mult)) */
int statsApplyDamage(int base, int flat);
