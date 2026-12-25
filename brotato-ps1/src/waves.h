/*
 * waves: timeline de grupos de spawn por oleada (port del WaveManager
 * real de Brotato: groups_data_in_all_waves + groups_data de la oleada).
 *
 * Cada grupo tiene un primer disparo (spawn_timing) y repite cada
 * intervalo (repeating_interval, que decrece reduce_repeating_interval
 * por repetición hasta min_repeating_interval), un máximo de `repeating`
 * veces. En cada disparo se generan los eventos de spawn de sus unidades.
 */
#pragma once

#define WAVES_MAX_GROUPS 24
#define WAVES_MAX_EVENTS 24

struct WaveSpawnEvent {
	int enemyId;
	int count;
	int isBoss; /* grupo con flag de jefe (escala de boss.gd) */
};

/* Prepara los grupos activos para la oleada N (1..20). */
void wavesInit(int wave, int zone);

/*
 * Avanza el timeline dt segundos (desde el inicio de la oleada) y
 * escribe eventos de spawn en out. Devuelve cuántos puso.
 */
int wavesTick(float dt, WaveSpawnEvent *out, int maxOut);

/* Solo para debug/UI: cuántos grupos están activos. */
int wavesGroupCount(void);

/* Lote 3: en oleadas de horda/elite se omiten los grupos con
 * prevent_if_horde / prevent_if_elite (wave_manager.gd). Fijar antes
 * de wavesInit. */
void wavesSetPreventFlags(int hordeWave, int eliteWave);

/* ¿La oleada actual pide agujeros de terreno (spawn_holes)? */
int wavesSpawnHoles(void);

/* Enemigo aleatorio de los grupos de la oleada (extras de tienda). */
int wavesRandomWaveEnemy(void);
