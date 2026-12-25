#include "assets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "data_gen.h"
#include "platform.h"

GameAssets gameAssets;

#define ARENA_SIZE (256 * 1024)

static uint8_t *g_arena = NULL;
static int g_arenaUsed = 0;
static int g_charBase = -1; /* inicio de la region de paginas de iconos */
static int g_arenaSize = ARENA_SIZE; /* tamano realmente reservado */
static const char *g_gameArenaKey = "arena";
static int g_diagFailCode = 0;
static char g_diagFailName[24] = "";
static void diagFail(const char *name, int code)
{
	g_diagFailCode = code;
	strncpy(g_diagFailName, name, sizeof(g_diagFailName) - 1);
	g_diagFailName[sizeof(g_diagFailName) - 1] = 0;
}
void assetsSetGameArena(const char *key) { g_gameArenaKey = key; }
/* Paginas de iconos de personaje: se rebobina a la misma base cada vez. */
static void loadOne(const char *name, TextureAsset *tex);
/* Sprites de enemigos (tras el aspecto del personaje, que es prioritario). */
static void loadEnemySprites(void);
void assetsLoadEnemies(void) { loadEnemySprites(); }
/* Carga una sola pantalla de arranque (1 o 2) en el arena. */
void assetsLoadSplash(int which)
{
	g_arenaUsed = 0;
	memset(&gameAssets.splash1, 0, sizeof(TextureAsset));
	memset(&gameAssets.splash2, 0, sizeof(TextureAsset));
	if (which == 1) loadOne("splash1", &gameAssets.splash1);
	else            loadOne("splash2", &gameAssets.splash2);
}
void assetsCharPageBegin(void)
{
	if (g_charBase < 0) g_charBase = g_arenaUsed;
	g_arenaUsed = g_charBase;
}
int assetsDiagArenaSize(void) { return g_arenaSize; }
int assetsDiagArenaUsed(void) { return g_arenaUsed; }
int assetsDiagFailCode(void) { return g_diagFailCode; }
const char *assetsDiagFailName(void) { return g_diagFailName; }
static int g_iconBase = -1;
static int g_currentScene = -1;

typedef struct Entry {
	const char *name;
	TextureAsset *dst;
} Entry;

/* Escena de menú: fondo + logo + botones. */
static const Entry MENU_ENTRIES[] = {
	{ "titlebg",   &gameAssets.titlebg },
	{ "logo",      &gameAssets.logo },
	{ "keycross",  &gameAssets.keycross },
	{ "keycircle", &gameAssets.keycircle },
};

/* Escena de juego: entorno + entidad del jugador + proyectiles + HUD.
 * Los sprites de enemigos se cargan aparte (son muchos). */
static const Entry GAME_ENTRIES[] = {
	{ "potato",    &gameAssets.potato },
	{ "legs",      &gameAssets.legs },
	{ "pistol",    &gameAssets.pistol },
	{ "bullet0",   &gameAssets.bullet[0] },
	{ "bullet1",   &gameAssets.bullet[1] },
	{ "matui",     &gameAssets.matui },
	{ "mat0",      &gameAssets.mat[0] },
	{ "mat1",      &gameAssets.mat[1] },
	{ "mat2",      &gameAssets.mat[2] },
	{ "mat3",      &gameAssets.mat[3] },
	{ "mat4",      &gameAssets.mat[4] },
	{ "mat5",      &gameAssets.mat[5] },
	{ "mat6",      &gameAssets.mat[6] },
	{ "mat7",      &gameAssets.mat[7] },
	{ "mat8",      &gameAssets.mat[8] },
	{ "mat9",      &gameAssets.mat[9] },
	{ "mat10",     &gameAssets.mat[10] },
	{ "keycross",  &gameAssets.keycross },
	{ "keycircle", &gameAssets.keycircle },
	/* Fase 3b-5: estructuras de la oleada y fruta */
	{ "tree_str",  &gameAssets.tree_str },
	{ "turret_str", &gameAssets.turret_str },
	{ "bot_str",   &gameAssets.bot_str },
	{ "wasp_str",  &gameAssets.wasp_str },
	{ "mine_str",  &gameAssets.mine_str },
	{ "fruit",     &gameAssets.fruit_tex },
};


/* Escena de shop: fondo + HUD (los íconos van por assetsLoadIcons). */
static const Entry SELECT_ENTRIES[] = {
	{ "keycross",  &gameAssets.keycross },
	{ "keycircle", &gameAssets.keycircle },
};

static const Entry WEAPONSEL_ENTRIES[] = {
	{ "keycross",  &gameAssets.keycross },
	{ "keycircle", &gameAssets.keycircle },
};

static const Entry PETSEL_ENTRIES[] = {
	{ "keycross",  &gameAssets.keycross },
	{ "keycircle", &gameAssets.keycircle },
};

static const Entry SHOP_ENTRIES[] = {
	{ "shopbg",    &gameAssets.shopbg },
	{ "matui",     &gameAssets.matui },
	{ "keycross",  &gameAssets.keycross },
	{ "keycircle", &gameAssets.keycircle },
};

int assetsInit(void)
{
	/* El heap de la PS1 es lo que queda tras el ejecutable: si no
	 * alcanza para el arena ideal, se reserva uno mas chico (las
	 * escenas ocupan como mucho ~340 KB) en vez de quedarse sin
	 * texturas. */
	/* Heap PS1 real tras la imagen (~288 KB): el stack crece desde el tope,
	 * asi que se deja margen (tamanos que caben con holgura). */
	static const int arenaSizes[] = {
		256 * 1024, 240 * 1024, 224 * 1024, 200 * 1024,
	};
	for (size_t i = 0; i < sizeof(arenaSizes) / sizeof(arenaSizes[0]); ++i) {
		g_arena = (uint8_t *)malloc((size_t)arenaSizes[i]);
		if (g_arena) {
			g_arenaSize = arenaSizes[i];
			break;
		}
	}
	if (!g_arena) {
		platformLog("assets: sin memoria para el arena (heap agotado)\n");
		return 0;
	}
	platformLog("assets: arena reservado (%d bytes)\n", g_arenaSize);
	g_arenaUsed = 0;
	g_iconBase = -1;
	g_currentScene = -1;
	return 1;
}

/* Carga un .bin del paquete LZP al arena y llena un TextureAsset. */
/* Nombres LZP limitados a15 chars: >15 =>12 + hash djb2(8) hex.
 * Debe coincidir EXACTAMENTE con short_name() en tools/prepare_assets.py. */
static void assetShortName(char *out, const char *name)
{
	/* OJO: PSn00bSDK ignora la precisión "%.12s" de printf — NO usarla
	 * aquí: escribía el nombre completo en base[13] y desbordaba la pila
	 * (causa del freeze al iniciar partida). Copia manual en su lugar. */
	int len = 0;
	while (name[len]) len++;
	if (len <= 15) {
		for (int i = 0; i <= len; ++i) out[i] = name[i]; /* incluye '\0' */
		return;
	}
	unsigned h = 5381;
	for (int i = 0; i < len; ++i)
		h = ((h << 5) + h + (unsigned char)name[i]) & 0xFF;
	for (int i = 0; i < 12; ++i) out[i] = name[i];
	static const char hex[] = "0123456789abcdef";
	out[12] = hex[(h >> 4) & 0xF];
	out[13] = hex[h & 0xF];
	out[14] = '\0';
}

#if defined(__mips__) && defined(HAS_ARENA_RAW)
extern const unsigned char arena_raw[];
extern const unsigned int arena_raw_size;
#endif

static void loadOne(const char *name, TextureAsset *tex)
{
	memset(tex, 0, sizeof(*tex));

#if defined(__mips__) && defined(HAS_ARENA_RAW)
	if (!strcmp(name, "arena")) {
		/* Suelo en crudo (98 KB): evita la descompresion LZP en MIPS,
		 * que fallaba para esta textura (fondo de respaldo en pantalla). */
		int size = (int)arena_raw_size;
		while (g_arenaUsed & 3) g_arenaUsed++;
		if (g_arenaUsed + size > g_arenaSize) {
			platformLog("assets: arena lleno al cargar %s\n", name);
			return;
		}
		uint8_t *p = g_arena + g_arenaUsed;
		memcpy(p, arena_raw, (size_t)size);
		g_arenaUsed += size;
		uint16_t hdr[4];
		memcpy(hdr, p, 8);
		tex->w = hdr[0];
		tex->h = hdr[1];
		tex->fmt = hdr[2];
		tex->pixels = p + 8;
		return;
	}
#endif

	char sname[24];
	assetShortName(sname, name);
	int size = platformAssetLoad(sname, NULL, 0);
	if (size <= 0) {
		platformLog("assets: no encontrado: %s\n", sname);
		diagFail(name, 1);
		return;
	}
	while (g_arenaUsed & 3) g_arenaUsed++; /* alineación4 */
	if (g_arenaUsed + size > g_arenaSize) {
		platformLog("assets: arena lleno al cargar %s\n", name);
		diagFail(name, 2);
		return;
	}
	uint8_t *p = g_arena + g_arenaUsed;
	int got = platformAssetLoad(sname, p, size);
	if (got != size) {
		platformLog("assets: lectura incompleta de %s\n", name);
		diagFail(name, 3);
		return;
	}
	g_arenaUsed += size;

	uint16_t hdr[4];
	memcpy(hdr, p, 8);
	tex->w = hdr[0];
	tex->h = hdr[1];
	tex->fmt = hdr[2];
	tex->pixels = p + 8;
}

static void loadEntries(const Entry *entries, int count)
{
	for (int i = 0; i < count; i++)
		loadOne(entries[i].name, entries[i].dst);
}

static void loadEnemySprites(void)
{
	for (int i = 0; i < kGenEnemyCount && i < MAX_ENEMY_SPRITES; i++) {
		if (!kGenEnemies[i].sprite || !kGenEnemies[i].sprite[0]) continue;
		const char *key = kGenEnemies[i].key;
		unsigned kp = (unsigned)(size_t)key;
		platformLog("TRACE key %d %08x\n", i, kp);
#if defined(__mips__)
		/* En PS1 un puntero fuera de la RAM (2 MB) es basura: no imprimirlo. */
		if (kp < 0x80000000u || kp >= 0x80200000u) {
			platformLog("TRACE key MALO %d\n", i);
			continue;
		}
#endif
		char name[64];
		snprintf(name, sizeof(name), "enemy_%s", key);
		platformLog("TRACE enemySpr %d %s\n", i, name);
		loadOne(name, &gameAssets.enemy[i]);
	}
}

int assetsEnterScene(int scene)
{
	if (scene == g_currentScene || !g_arena) return 0;
	platformLog("TRACE enterScene %d\n", scene);
	g_currentScene = scene;

	/* Descarga: liberar todo el contenido de la escena anterior. */
	g_arenaUsed = 0;
	g_iconBase = -1;
	g_charBase = -1;
	memset(&gameAssets, 0, sizeof(gameAssets));

	switch (scene) {
		case SCENE_MENU:
			loadEntries(MENU_ENTRIES, (int)(sizeof(MENU_ENTRIES) / sizeof(Entry)));
			break;
		case SCENE_SPLASH:
			/* Cada splash se carga sola (assetsLoadSplash): las dos juntas
			 * (~307 KB) no caben en el arena. */
			break;
		case SCENE_GAME:
			loadOne(g_gameArenaKey, &gameAssets.arena);
			loadEntries(GAME_ENTRIES, (int)(sizeof(GAME_ENTRIES) / sizeof(Entry)));
			/* enemigos: los carga assetsLoadEnemies() despues de armas y aspecto */
			break;
		case SCENE_SHOP:
			loadEntries(SHOP_ENTRIES, (int)(sizeof(SHOP_ENTRIES) / sizeof(Entry)));
			break;
		case SCENE_SELECT:
			loadEntries(SELECT_ENTRIES, (int)(sizeof(SELECT_ENTRIES) / sizeof(Entry)));
			break;
		case SCENE_WEAPONS:
			loadEntries(WEAPONSEL_ENTRIES, (int)(sizeof(WEAPONSEL_ENTRIES) / sizeof(Entry)));
			break;
		case SCENE_PET:
			loadEntries(PETSEL_ENTRIES, (int)(sizeof(PETSEL_ENTRIES) / sizeof(Entry)));
			break;
		default:
			break;
	}
	platformLog("assets: escena %d cargada (%d bytes en arena)\n", scene, g_arenaUsed);
	return 1;
}

void assetsLoadIcons(const char *const *ids, int count)
{
	if (!g_arena || g_currentScene != SCENE_SHOP) return;
	if (count > 4) count = 4;

	/* Los íconos viven al final de la escena: al recargar, se rebobina. */
	if (g_iconBase < 0) g_iconBase = g_arenaUsed;
	g_arenaUsed = g_iconBase;

	for (int i = 0; i < 4; i++) {
		if (i < count && ids[i] && ids[i][0]) {
			loadOne(ids[i], &gameAssets.icon[i]);
		} else {
			memset(&gameAssets.icon[i], 0, sizeof(TextureAsset));
		}
	}
	platformLog("assets: %d íconos de shop cargados (%d bytes)\n", count, g_arenaUsed);
}

void assetsLoadNamed(const char *name, TextureAsset *tex)
{
	memset(tex, 0, sizeof(TextureAsset));
	if (!g_arena || !name || !name[0]) return;
	loadOne(name, tex);
}

void assetsShutdown(void)
{
	if (g_arena) free(g_arena);
	g_arena = NULL;
	g_arenaUsed = 0;
	g_iconBase = -1;
	g_charBase = -1;
	g_currentScene = -1;
}
