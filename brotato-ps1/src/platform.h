/*
 * platform: interfaz entre el juego y la plataforma (PS1 o PC).
 */
#pragma once

#include <stdint.h>

/* Estado de los botones mantenidos esta frame. */
typedef struct PadHeld {
	uint8_t cross, circle, start, select, square, triangle;
	uint8_t up, down, left, right;
	int8_t stickX, stickY; /* -127..127;0 si no hay stick analógico */
} PadHeld;

void platformInit(void);
void platformShutdown(void);
void platformPollPad(PadHeld *out);

/* Sube el framebuffer de gfx a la pantalla y espera al siguiente vblank.
 * Devuelve el tiempo transcurrido desde la llamada anterior en segundos. */
float platformPresent(void);

/* Carga un asset crudo (archivo .bin con cabecera) en buf.
 * buf == NULL => devuelve el tamaño en bytes (-1 si no existe).
 * En caso contrario carga hasta bufSize bytes y devuelve los leídos. */
int platformAssetLoad(const char *name, void *buf, int bufSize);

void platformLog(const char *fmt, ...);

/* Música (SPU en PS1):0 menú,1 tienda,2 batalla, -1 parar. Con fade. */
void platformMusic(int id);
/* Llamado cada frame para los ramps de volumen. */
void platformAudioFrame(void);

/* Guardado de partida: memcard (PS1) / archivo (PC).
 * Devuelve1 si la operación tuvo éxito. */
int platformSaveWrite(const void *data, int size);
int platformSaveRead(void *data, int size);
