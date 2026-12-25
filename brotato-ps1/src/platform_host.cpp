/*
 * platform_host: implementación de platform.h para PC (harness de prueba).
 *
 * Permite compilar el juego en la PC para verificar lógica y layout de las
 * pantallas antes de tocar la consola: los assets se leen de un directorio
 * (.bin crudos, sin comprimir) y las capturas se escriben como PPM.
 */
#include "platform.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static PadHeld g_pad;
static const char *g_assetDir = NULL;

void hostSetPad(const PadHeld *pad)
{
	g_pad = *pad;
}

void platformInit(void)
{
	const char *env = getenv("BROTATO_ASSETS");
	g_assetDir = env ? env : "build/assets_raw";
	memset(&g_pad, 0, sizeof(g_pad));
}

void platformShutdown(void)
{
}

void platformPollPad(PadHeld *out)
{
	*out = g_pad;
}

float platformPresent(void)
{
	return 1.0f / 60.0f;
}

int platformAssetLoad(const char *name, void *buf, int bufSize)
{
	char path[512];
	snprintf(path, sizeof(path), "%s/%s.bin", g_assetDir, name);

	FILE *f = fopen(path, "rb");
	if (!f) return -1;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (!buf) {
		fclose(f);
		return (int)size;
	}
	if (bufSize < size) {
		fclose(f);
		return -1;
	}
	size_t got = fread(buf, 1, (size_t)size, f);
	fclose(f);
	return (got == (size_t)size) ? (int)size : -1;
}

/* ---- Música (solo traza en PC) ---- */
void platformMusic(int id)
{
	printf("[music] track=%d\n", id);
}

void platformAudioFrame(void)
{
}

/* ---- Guardado en archivo local ---- */
static const char *savePath(void)
{
	return "brotato_save.dat";
}

int platformSaveWrite(const void *data, int size)
{
	FILE *f = fopen(savePath(), "wb");
	if (!f) return 0;
	size_t w = fwrite(data, 1, (size_t)size, f);
	fclose(f);
	return (w == (size_t)size) ? 1 : 0;
}

int platformSaveRead(void *data, int size)
{
	FILE *f = fopen(savePath(), "rb");
	if (!f) return 0;
	size_t r = fread(data, 1, (size_t)size, f);
	fclose(f);
	return (r == (size_t)size) ? 1 : 0;
}

void platformLog(const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vprintf(fmt, args);
	va_end(args);
}
