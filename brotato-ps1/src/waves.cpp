#include "waves.h"

#include <stdlib.h>

#include "data_gen.h"
#include "stats.h"

struct ActiveGroup {
	int groupIdx;
	float time;       /* próximo disparo (segundos desde inicio de oleada) */
	float interval;   /* intervalo actual (se reduce con cada repetición) */
	int repeats;      /* repeticiones ya hechas */
	int valid;
};

static ActiveGroup g_groups[WAVES_MAX_GROUPS];
static int g_groupCount = 0;
static int g_wave = 1;
static int g_budget = 0;   /* enemigos que pueden salir en la oleada */
static int g_spawned = 0;
static int g_spawnHoles = 0;
static int g_preventHorde = 0, g_preventElite = 0;

void wavesInit(int wave, int zone)
{
	g_wave = wave;
	g_groupCount = 0;

	if (zone < 0) zone = 0;
	if (zone >= kGenZoneCount) zone = kGenZoneCount - 1;
	int wOff = kGenZoneWaveOff[zone];
	int wEnd = kGenZoneWaveOff[zone + 1];
	if (wave < 1) wave = 1;
	if (wOff + wave - 1 >= wEnd) wave = wEnd - wOff;
	const WaveDef &w = kGenWaves[wOff + wave - 1];
	g_spawnHoles = w.spawnHoles;

	/* Grupos presentes en todas las oleadas DE ESTA ZONA + oleada. */
	int aOff = kGenZoneAllOff[zone], aEnd = kGenZoneAllOff[zone + 1];
	for (int i = aOff; i < aEnd && g_groupCount < WAVES_MAX_GROUPS; i++)
		g_groups[g_groupCount++].groupIdx = kGenAllWaveGroups[i];
	/* groupOff es un offset en kGenWaveGroups (lista plana por oleada),
	 * que contiene índices del pool global kGenGroups. */
	for (int i = 0; i < w.groupCount && g_groupCount < WAVES_MAX_GROUPS; i++) {
		int flat = w.groupOff + i;
		if (flat < 0 || flat >= kGenWaveGroupCount) break;
		g_groups[g_groupCount].groupIdx = kGenWaveGroups[flat];
		g_groupCount++;
	}

	for (int i = 0; i < g_groupCount; i++) {
		ActiveGroup &ag = g_groups[i];
		const WGroupDef &g = kGenGroups[ag.groupIdx];
		ag.time = g.spawnTiming;
		ag.interval = g.interval;
		ag.repeats = 0;
		ag.valid = (wave >= g.minWave && wave <= g.maxWave) ? 1 : 0;
		if (g_preventHorde && (g.flags & 16)) ag.valid = 0;
		if (g_preventElite && (g.flags & 32)) ag.valid = 0;
	}

	/* Presupuesto PROGRESIVO: simula los spawns esperados del timeline y
	 * aplica un factor que arranca muy bajo y llega al100% en la oleada5.
	 * (oleada1 ≈32% → ~10 enemigos; oleada2 ≈49% → ~21; etc.) */
	float expected = 0.0f;
	for (int i = 0; i < g_groupCount; i++) {
		const ActiveGroup &ag = g_groups[i];
		if (!ag.valid) continue;
		const WGroupDef &g = kGenGroups[ag.groupIdx];
		float t = g.spawnTiming, iv = g.interval;
		int reps = 0;
		while (t < (float)w.duration && reps < g.repeating) {
			for (int u = 0; u < g.unitCount; u++) {
				const WUnitDef &unit = kGenUnits[g.unitOff + u];
				expected += 0.5f * (float)(unit.minN + unit.maxN) * unit.chance;
			}
			reps++;
			iv -= g.reduce;
			if (iv < g.minInterval) iv = g.minInterval;
			t += iv;
		}
	}
	float factor = 0.15f + 0.17f * (float)wave;
	if (factor > 1.0f) factor = 1.0f;
	g_budget = (int)(expected * factor + 0.5f);
	if (g_budget < 1) g_budget = 1;
	g_spawned = 0;
}

static int rollCount(const WUnitDef &u)
{
	int n = u.minN + (rand() % (u.maxN - u.minN + 1));
	/* spawn_chance fraccional: piso + tirada del residuo (entity_spawner) */
	float total = (float)n * u.chance;
	int floored = (int)total;
	float residual = total - (float)floored;
	int count = floored;
	if ((rand() / (float)RAND_MAX) < residual) count += 1;

	/* efecto number_of_enemies (+N% de enemigos) */
	if (g_derived.extraEnemies > 0)
		count += count * g_derived.extraEnemies / 100;
	if (count < 1) count = 1;
	return count;
}

int wavesTick(float dt, WaveSpawnEvent *out, int maxOut)
{
	if (g_spawned >= g_budget) return 0; /* presupuesto de la oleada agotado */
	int n = 0;
	for (int i = 0; i < g_groupCount && n < maxOut; i++) {
		ActiveGroup &ag = g_groups[i];
		if (!ag.valid) continue;
		const WGroupDef &g = kGenGroups[ag.groupIdx];

		ag.time -= dt;
		if (ag.time > 0.0f) continue;
		if (ag.repeats >= g.repeating) { ag.valid = 0; continue; }

		/* disparo del grupo */
		for (int u = 0; u < g.unitCount && n < maxOut; u++) {
			const WUnitDef &unit = kGenUnits[g.unitOff + u];
			int enemyId = kGenFindEnemy(unit.enemy);
			if (enemyId < 0) continue;
			int count = rollCount(unit);
			if (g_spawned + count > g_budget) count = g_budget - g_spawned;
			if (count <= 0) return n;
			out[n].enemyId = enemyId;
			out[n].count = count;
			out[n].isBoss = (g.flags & 8) ? 1 : 0;
			g_spawned += count;
			n++;
		}

		ag.repeats++;
		/* siguiente disparo: reduce el intervalo hasta el mínimo */
		ag.interval -= g.reduce;
		if (ag.interval < g.minInterval) ag.interval = g.minInterval;
		ag.time += ag.interval;
		if (ag.repeats >= g.repeating) ag.valid = 0;
	}
	return n;
}

int wavesGroupCount(void)
{
	return g_groupCount;
}

void wavesSetPreventFlags(int hordeWave, int eliteWave)
{
	g_preventHorde = hordeWave;
	g_preventElite = eliteWave;
}

int wavesSpawnHoles(void) { return g_spawnHoles; }

int wavesRandomWaveEnemy(void)
{
	int ids[64];
	int n = 0;
	for (int i = 0; i < g_groupCount && n < 64; i++) {
		const ActiveGroup &ag = g_groups[i];
		if (!ag.valid) continue;
		const WGroupDef &g = kGenGroups[ag.groupIdx];
		for (int u = 0; u < g.unitCount && n < 64; u++) {
			int id = kGenFindEnemy(kGenUnits[g.unitOff + u].enemy);
			if (id >= 0) ids[n++] = id;
		}
	}
	if (n == 0) return -1;
	return ids[rand() % n];
}
