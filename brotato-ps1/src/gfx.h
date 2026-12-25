/*
 * gfx: renderizador por software para PS1.
 *
 * Dibuja en un framebuffer de320x240 píxeles RGB555 (formato VRAM de PS1:
 * 0bbbbbgggggrrrrr) residente en RAM principal. El buffer se sube a la VRAM
 * con LoadImage() en cada frame (ver platform_ps1.cpp).
 *
 * Coordenadas del mundo: la lógica del juego usa el espacio original de
 * Brotato/PS3 (1280x720). Se mapea a pantalla con:
 *   - posiciones: x/4 (320/1280) e y/3 (240/720)
 *   - tamaños de sprites: /4 uniforme (los artefactos quedan redondos)
 * Las pantallas de menú/UI se dibujan directamente en coordenadas de
 * pantalla (320x240).
 */
#pragma once

#include <stdint.h>

#define SCREEN_W 320
#define SCREEN_H 240

enum { TEX_RGBA8888 = 0, TEX_RGB555 = 1, TEX_RGB555K = 2 /* 0 = transparente */ };

typedef struct TextureAsset {
	const void *pixels; /* RGBA8888 (u32) o RGB555 (u16) según fmt */
	uint16_t w, h, fmt;
} TextureAsset;

/* Framebuffer de video (se declara en gfx.cpp). */
extern uint16_t g_fb[SCREEN_W * SCREEN_H];

/* Mapeo mundo (1280x720) -> pantalla con CÁMARA y zoom 2x:
 * el área visible es 640x480 unidades del mundo, centrada en el jugador
 * (g_camX/g_camY en px de pantalla, definidos en gfx.cpp). */
extern int g_camX, g_camY;
static inline int WX(int x) { return (x >> 1) - g_camX; }
static inline int WY(int y) { return (y >> 1) - g_camY; }
static inline int WS(int s) { return (s + 1) >> 1; }

void gfxClear(uint32_t color);                       /* color 0xRRGGBB */
void gfxFillRect(int x, int y, int w, int h, uint32_t color);
void gfxEllipse(int cx, int cy, int rx, int ry, uint32_t color);
void gfxBar(int x, int y, int w, int h, float fraction, uint32_t fill, uint32_t back);

/* Blit con escala (vecino más próximo) y alfa por píxel. Coordenadas de pantalla. */
void gfxBlit(const TextureAsset *t, int x, int y, int w, int h, int flipX);
void gfxBlitRegion(const TextureAsset *t, int srcX, int srcY, int srcW, int srcH,
	int x, int y, int w, int h, int flipX);

/* Fuente5x7 (misma tabla que el port PS3). scale = píxeles por celda. */
void gfxText(int x, int y, const char *text, int scale, uint32_t color);
int gfxTextWidth(const char *text, int scale);
void gfxTextCentered(int y, const char *text, int scale, uint32_t color);
/* Fundido: multiplica todo el framebuffer por alpha/255 (0=negro, 255=normal). */
void gfxFade(int alpha);
