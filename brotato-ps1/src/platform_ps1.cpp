/*
 * platform_ps1: implementación de platform.h para la PS1 con PSn00bSDK.
 *
 * Video: framebuffer por software de320x240 RGB555 en RAM, subido a la VRAM
 * con LoadImage() cada frame. Doble buffer en VRAM:
 *   buffer0 = (0,0)-(320,240), buffer1 = (0,240)-(320,240).
 * Secuencia anti-tearing: VSync -> DMA -> DrawSync -> PutDispEnv (el display
 * pasa al buffer recién cargado en el siguiente frame).
 *
 * Assets: archivo LZP embebido en el .exe (psn00bsdk_target_incbin) con todos
 * los gráficos comprimidos; cada escena descomprime solo lo que necesita.
 */
#include "platform.h"
#include "assets.h"

#include <psxgpu.h>
#include <psxapi.h>
#include <psxpad.h>
#include <psxspu.h>
#include <lzp/lzp.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "gfx.h"

extern "C" {
extern const unsigned char assets_lzp[];
extern const unsigned int assets_lzp_size;
#ifdef HAS_WEAPONS_LZP
extern const unsigned char weapons_lzp[];
extern const unsigned int weapons_lzp_size;
#endif
#ifdef HAS_EXTRA_LZP
extern const unsigned char extra_lzp[];
extern const unsigned int extra_lzp_size;
#endif
#ifdef HAS_CHARS_LZP
extern const unsigned char chars_lzp[];
extern const unsigned int chars_lzp_size;
#endif
#ifdef HAS_MUSIC_PACK
extern const unsigned char music_pack[];
extern const unsigned int music_pack_size;
#endif
}

static DISPENV dispEnv[2];
static int drawIdx = 1; /* el primer DMA va al buffer que NO está en display */
static uint8_t padBuff[2][34];
static volatile int vblankCount = 0;
static int prevVblanks = -1;

/* ---- Diagnóstico de congelamientos ---------------------------------
 *1) exc_vector.S + excPaintC: si hay una excepción REAL (fallo de
 *    memoria, desalineado, instrucción inválida...), se pinta la
 *    pantalla de un color según el tipo y se detiene el programa.
 *2) Si el bucle principal deja de presentar frames durante ~4 s
 *    (bucle infinito), el vblank parpadea la pantalla en gris.      */
/* ---- Diagnóstico: detector de bucle principal colgado -------------
 * Si el bucle deja de presentar frames ~4 s, el vblank hace parpadear
 * la pantalla en gris (sin tocar el vector de excepciones).        */
static volatile int lastPresentVB = 0;
static volatile int hangBlink = 0;
static volatile int hangPhase = 0;
static volatile int hangDiv = 0;
/* Tile 32x32 repetido por LoadImage: antes era un frame completo
 * (153600 B de BSS) y empujaba _end fuera de la RAM de 2 MB. */
static uint16_t hangPattern[32 * 32];

static void onVBlank(void)
{
	vblankCount++;
	if (hangBlink) {
		/* Parpadeo gris ↔ último frame: el bucle principal está muerto. */
		if (++hangDiv >= 30) {
			hangDiv = 0;
			hangPhase ^= 1;
			PutDispEnv(&dispEnv[hangPhase]);
		}
		return;
	}
	if (vblankCount - lastPresentVB > 240) {
		/* ~4 s sin presentar: colgar el bucle principal. */
		for (int i = 0; i < 32 * 32; i++)
			hangPattern[i] = 0x4210; /* gris RGB555 */
		for (int y = 0; y < SCREEN_H; y += 32) {
			for (int x = 0; x < SCREEN_W; x += 32) {
				RECT r;
				r.x = (short)x; r.y = (short)y; r.w = 32; r.h = 32;
				LoadImage(&r, (const uint32_t *)hangPattern);
			}
		}
		DrawSync(0);
		PutDispEnv(&dispEnv[0]);
		hangBlink = 1;
		hangPhase = 0;
		hangDiv = 0;
	}
}

/* ---- Música SPU (VAG/ADPCM a11025 Hz, estilo PS1) ---- */
static int g_musicAddr[3];
static int g_musicRate[3];
static int g_musicCur = -1;     /* pista sonando (-1 ninguna) */
static int g_musicNext = -1;    /* pista solicitada */
static int g_musicFade = 0;     /* volumen actual0..127 */
static int g_musicTarget = 0;   /* volumen objetivo */
static int g_audioUp = 0;

static void musicKeyOn(int i)
{
	SpuSetKey(0, 1 << 0);
	SPU_CH_FREQ(0) = (uint16_t)getSPUSampleRate(g_musicRate[i]);
	SPU_CH_ADDR(0) = (uint32_t)getSPUAddr(g_musicAddr[i]);
	SPU_CH_VOL_L(0) = 0;
	SPU_CH_VOL_R(0) = 0;
	SPU_CH_ADSR1(0) = 0x00ff; /* sin envelope: volumen manual */
	SPU_CH_ADSR2(0) = 0x0000;
	SpuSetKey(1, 1 << 0);
}

static void audioInit(void)
{
	SpuInit();
#ifdef HAS_MUSIC_PACK
	/* Pack crudo: cabecera de 4 offsets u32 LE + 3 VAG completos.
	 * El ADPCM no comprime en LZP, así que se sube directo desde ROM
	 * (sin buffer temporal en BSS: eso empujaba _end fuera de RAM). */
	const uint32_t *offs = (const uint32_t *)music_pack;
	int addr = 0x1010;
	for (int i = 0; i < 3; ++i) {
		uint32_t off = offs[i];
		uint32_t trackSize = offs[i + 1] - off;
		if (trackSize < 64 || off + trackSize > music_pack_size) continue;
		/* cabecera VAGp48B: tamaño BE@12, rate BE@16 */
		const uint8_t *vag = music_pack + off;
		uint32_t vsize = ((uint32_t)vag[12] << 24) | ((uint32_t)vag[13] << 16) |
			((uint32_t)vag[14] << 8) | vag[15];
		uint32_t vrate = ((uint32_t)vag[16] << 24) | ((uint32_t)vag[17] << 16) |
			((uint32_t)vag[18] << 8) | vag[19];
		if (48 + vsize > trackSize) vsize = trackSize - 48;
		if (vsize == 0) continue;
		int alen = ((int)vsize + 63) & ~63;
		SpuSetTransferMode(SPU_TRANSFER_BY_DMA);
		SpuSetTransferStartAddr((uint32_t)addr);
		SpuWrite((const uint32_t *)(vag + 48), (size_t)alen);
		SpuIsTransferCompleted(SPU_TRANSFER_WAIT);
		g_musicAddr[i] = addr;
		g_musicRate[i] = (int)vrate;
		addr += alen;
	}
	g_audioUp = 1;
#endif
}

void platformMusic(int id)
{
	if (id == g_musicNext) return;
	g_musicNext = id;
	g_musicTarget = (id >= 0 && g_audioUp) ? 127 : 0;
}

void platformAudioFrame(void)
{
	if (!g_audioUp) return;
	if (g_musicFade > g_musicTarget) {
		g_musicFade -= 6;
		if (g_musicFade <= g_musicTarget) {
			g_musicFade = g_musicTarget;
			if (g_musicNext != g_musicCur) {
				SpuSetKey(0, 1 << 0);
				if (g_musicNext >= 0 && g_musicAddr[g_musicNext]) {
					musicKeyOn(g_musicNext);
					g_musicCur = g_musicNext;
				} else {
					g_musicCur = -1;
				}
			}
		}
	} else if (g_musicFade < g_musicTarget) {
		g_musicFade += 4;
		if (g_musicFade > 127) g_musicFade = 127;
	}
	int v = (g_musicFade * 0x3fff) / 127;
	SPU_CH_VOL_L(0) = (uint16_t)v;
	SPU_CH_VOL_R(0) = (uint16_t)v;
}

/* ---- Guardado en la memcard (BIOS file API, "bu00:") ---- */
int platformSaveWrite(const void *data, int size)
{
	if (size <= 0 || size > 7680) return 0;
	/* crear con: acceso escritura (2) | bit9 crear |1 bloque<<16 */
	int fd = open("bu00:BROTATO1", 0x0002 | 0x0200 | (1 << 16));
	if (fd < 0) return 0;
	uint8_t blk[128];
	memset(blk, 0, sizeof(blk));
	lseek(fd, 0, 0);
	/* cabecera del save: título + icono (formato estándar PS1) */
	/* ya está relleno de ceros; copiar los datos del juego tras512 B */
	int written = 0;
	const uint8_t *p = (const uint8_t *)data;
	/* primeros128 B: cabecera "SC"... se rellena igual que el resto:
	 * los datos del juego van a partir de512; la cabecera se escribe
	 * desde el propio buffer del llamante (saveBuf incluye header). */
	while (written < size) {
		int chunk = size - written;
		if (chunk > 128) chunk = 128;
		if (write(fd, p + written, (size_t)chunk) != chunk) { close(fd); return 0; }
		written += chunk;
	}
	close(fd);
	return 1;
}

int platformSaveRead(void *data, int size)
{
	int fd = open("bu00:BROTATO1", 0x0001); /* solo lectura */
	if (fd < 0) return 0;
	lseek(fd, 0, 0);
	int got = read(fd, data, (size_t)size);
	close(fd);
	return (got == size) ? 1 : 0;
}

void platformInit(void)
{
	ResetGraph(0);
	SetVideoMode(MODE_NTSC);
	SetDefDispEnv(&dispEnv[0], 0, 0, SCREEN_W, SCREEN_H);
	SetDefDispEnv(&dispEnv[1], 0, SCREEN_H, SCREEN_W, SCREEN_H);
	PutDispEnv(&dispEnv[0]);
	SetDispMask(1);
	VSyncCallback(onVBlank);

	InitPAD(padBuff[0], 34, padBuff[1], 34);
	StartPAD();
	ChangeClearPAD(0);
	_bu_init(); /* necesario antes de leer/escribir la memcard */

	audioInit();
}

void platformShutdown(void)
{
	StopPAD();
}

void platformPollPad(PadHeld *out)
{
	memset(out, 0, sizeof(*out));
	PADTYPE *pad = (PADTYPE *)padBuff[0];
	if (pad->stat != 0) return;

	/* Los botones vienen en activo bajo (bit en0 = presionado). */
	uint16_t btn = pad->btn;
	out->cross  = (btn & PAD_CROSS) ? 0 : 1;
	out->circle = (btn & PAD_CIRCLE) ? 0 : 1;
	out->start  = (btn & PAD_START) ? 0 : 1;
	out->select = (btn & PAD_SELECT) ? 0 : 1;
	out->square = (btn & PAD_SQUARE) ? 0 : 1;
	out->triangle = (btn & PAD_TRIANGLE) ? 0 : 1;
	out->up     = (btn & PAD_UP) ? 0 : 1;
	out->down   = (btn & PAD_DOWN) ? 0 : 1;
	out->left   = (btn & PAD_LEFT) ? 0 : 1;
	out->right  = (btn & PAD_RIGHT) ? 0 : 1;

	/* Stick analógico solo si el pad está en modo analógico (DualShock). */
	if (pad->type == PAD_ID_ANALOG) {
		int sx = (int)pad->ls_x - 128;
		int sy = (int)pad->ls_y - 128;
		if (sx < -127) sx = -127;
		if (sy < -127) sy = -127;
		out->stickX = (int8_t)sx;
		out->stickY = (int8_t)sy;
	}
}

float platformPresent(void)
{
	/* Esperar al vblank: el display cambia al buffer puesto la vez anterior. */
	VSync(0);

	/* Subir el framebuffer a la VRAM (DMA del GPU). */
	RECT rect;
	rect.x = 0;
	rect.y = (short)(drawIdx * SCREEN_H);
	rect.w = SCREEN_W;
	rect.h = SCREEN_H;
	LoadImage(&rect, (const uint32_t *)g_fb);
	DrawSync(0);

	/* Programar el display del buffer recién cargado (aplica el frame siguiente). */
	PutDispEnv(&dispEnv[drawIdx]);
	drawIdx ^= 1;

	int now = vblankCount;
	lastPresentVB = now;
	float dt;
	if (prevVblanks < 0) {
		dt = 1.0f / 60.0f;
	} else {
		dt = (float)(now - prevVblanks) / 60.0f;
		if (dt <= 0.0f) dt = 1.0f / 60.0f;
		if (dt > 0.1f) dt = 0.1f;
	}
	prevVblanks = now;
	return dt;
}

int platformAssetLoad(const char *name, void *buf, int bufSize)
{
	/* Dos archivos LZP embebidos (limite de255 archivos por LZP del SDK):
	 * assets_lzp = escenas/base; weapons_lzp = sprites e iconos de armas. */
	const LZP_HEAD *archives[4];
	int nArch = 0;
	archives[nArch++] = (const LZP_HEAD *)assets_lzp;
#ifdef HAS_WEAPONS_LZP
	archives[nArch++] = (const LZP_HEAD *)weapons_lzp;
#endif
#ifdef HAS_EXTRA_LZP
	archives[nArch++] = (const LZP_HEAD *)extra_lzp;
#endif
#ifdef HAS_CHARS_LZP
	archives[nArch++] = (const LZP_HEAD *)chars_lzp;
#endif

	for (int a = 0; a < nArch; ++a) {
		const LZP_HEAD *lzp = archives[a];
		if (strncmp(lzp->id, "LZP", 3) != 0) continue;
		int idx = lzpSearchFile(name, lzp);
		if (idx < 0) continue;
		int size = lzpFileSize(lzp, idx);
		if (size <= 0) return -1;
		if (!buf) return size;
		if (bufSize < size) return -1;
		int unpacked = lzpUnpackFile(buf, lzp, idx);
		return (unpacked == size) ? size : -1;
	}
	return -1;
}

void platformLog(const char *fmt, ...)
{
	/* Salida por TTY (se ve en el log del emulador). */
	char buf[256];
	va_list args;
	va_start(args, fmt);
	vsprintf(buf, fmt, args);
	va_end(args);
	printf("%s", buf);
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
	(void)argc; (void)argv;

	platformLog("TRACE boot\n");
	platformInit();
	assetsInit();
	gameInit();

	float dt = 1.0f / 60.0f;
	while (!gameWantsExit()) {
		PadHeld pad;
		platformPollPad(&pad);
		gameUpdate(dt, &pad);
		gameRender();
		{
			static int once = 0;
			if (!once) { once = 1; platformLog("TRACE present1\n"); }
		}
		dt = platformPresent();
	}

	platformShutdown();
	/* "EXIT" en el menú: reinicia a la BIOS (vuelve al shell del emulador). */
	((void (*)(void))0xBFC00000)();
	for (;;) { /* por si el salto no vuelve */ }
	return 0;
}
