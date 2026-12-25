// GENERADO por tools/extract_data.py — NO editar a mano.

#pragma once


struct EffectDef { const char *key; const char *customKey; int value; int sign; int storage; int value2; int chance; int interval; int resetFlag; };

struct ItemDef { const char *id; const char *name; int tier, price, maxNb, effOff, effCount; };

struct UpgradeDef { const char *name; int tier, effOff, effCount; };

struct WUnitDef { const char *enemy; int minN, maxN; float chance; };

struct WGroupDef { float spawnTiming, interval, reduce, minInterval;

	int repeating, minWave, maxWave, flags, unitCount, unitOff; };

struct WaveDef { int duration, maxEnemies, groupCount, groupOff, spawnHoles; };

struct EnemyDef { const char *key; int health, speed, speedRand, damage, value, armor;

	float healthInc, damageInc, armorInc, attackCd, radius; int shooting; const char *sprite;
	float baseDrop, itemDrop; int alwaysDrop, minTier, maxTier; };


extern const EffectDef kGenEffects[];
extern const int kGenEffectCount;

extern const ItemDef kGenItems[];
extern const int kGenItemCount;

extern const UpgradeDef kGenUpgrades[];
extern const int kGenUpgradeCount;

extern const WUnitDef kGenUnits[];
extern const int kGenUnitCount;

extern const WGroupDef kGenGroups[];
extern const int kGenGroupCount;

extern const WaveDef kGenWaves[];
extern const int kGenWaveCount;

extern const int kGenWaveGroups[];
extern const int kGenWaveGroupCount;
extern const int kGenAllWaveGroups[];
extern const int kGenAllWaveGroupCount;

extern const EnemyDef kGenEnemies[];
extern const int kGenEnemyCount;

extern const int kGenFindEnemy(const char *key);

struct WeaponDef { const char *key; const char *name;

	int tier, type, value, cooldown, damage;

	float accuracy, critChance, critDmg;

	int minRange, maxRange, knockback, nbProj;

	float spread; int piercing, projSpeed;

	float scaling; int attackType; int sets; };


extern const WeaponDef kGenWeapons[];
extern const int kGenWeaponCount;

extern const int kGenFindWeapon(const char *key, int tier);

struct CharacterDef { const char *key; const char *name; int tier;

	int effOff, effCount, startWeapon, startItem; };


extern const CharacterDef kGenCharacters[];
extern const int kGenCharacterCount;

struct CharGainDef { int chr; const char *stat; int pct; };

struct CharClassBonusDef { int chr; int setBit; const char *stat; int value; };

struct CharScalingDef { int chr; const char *stat; int value; int nb; const char *scaled; int permOnly; };

extern const CharGainDef kGenCharGains[];
extern const int kGenCharGainCount;

extern const CharClassBonusDef kGenCharClassBonuses[];
extern const int kGenCharClassBonusCount;

extern const CharScalingDef kGenCharScalings[];
extern const int kGenCharScalingCount;

struct SetBonusDef { int setIdx; int pieces; int effOff; int effCount; };

extern const SetBonusDef kGenSetBonuses[];
extern const int kGenSetBonusCount;
extern const int kGenSetCount;

struct WeaponDynDef { int weapon; int kind; const char *stat; int value; };

extern const WeaponDynDef kGenWeaponDyn[];
extern const int kGenWeaponDynCount;

struct PetDef { const char *key; const char *name; };


extern const PetDef kGenPets[];
extern const int kGenPetCount;

extern const int kGenZoneWaveOff[];
extern const int kGenZoneAllOff[];

extern const char *const kGenZoneNames[];
extern const int kGenZoneCount;

extern const int kGenZoneElites[];
extern const int kGenZoneEliteOff[];

extern const int kGenZoneBosses[];
extern const int kGenZoneBossOff[];

extern const int kGenZoneHordeGroups[];
extern const int kGenZoneHordeOff[];
