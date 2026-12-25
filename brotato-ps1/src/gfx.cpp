#include "gfx.h"

#include <string.h>

uint16_t g_fb[SCREEN_W * SCREEN_H];
int g_camX = 0, g_camY = 0; /* cámara de la partida (px de pantalla) */

/* 0xRRGGBB -> pixel PS1 RGB555 (rojo en los bits 0-4). */
static inline uint16_t to555(uint32_t c)
{
	return (uint16_t)(((c >> 19) & 0x1F) | (((c >> 11) & 0x1F) << 5) | (((c >> 3) & 0x1F) << 10));
}

static inline uint32_t expand5(uint32_t v5)
{
	return (v5 << 3) | (v5 >> 2);
}

/* Raíz cuadrada entera de un u32 (Newton). */
static uint32_t isqrt32(uint32_t n)
{
	if (n == 0) return 0;
	uint32_t x = n, y = (x + 1) >> 1;
	while (y < x) {
		x = y;
		y = (x + n / x) >> 1;
	}
	return x;
}

static void fillRow(int y, int x0, int x1, uint16_t c)
{
	if (y < 0 || y >= SCREEN_H) return;
	if (x0 < 0) x0 = 0;
	if (x1 > SCREEN_W) x1 = SCREEN_W;
	if (x0 >= x1) return;
	uint16_t *dst = &g_fb[y * SCREEN_W + x0];
	for (int i = x0; i < x1; i++) *dst++ = c;
}

void gfxClear(uint32_t color)
{
	uint16_t c = to555(color);
	/* Relleno de a dos píxeles (palabra de32 bits) para ir más rápido. */
	uint32_t pair = (uint32_t)c | ((uint32_t)c << 16);
	uint32_t *dst = (uint32_t *)g_fb;
	for (int i = 0; i < (SCREEN_W * SCREEN_H) / 2; i++) dst[i] = pair;
}

void gfxFillRect(int x, int y, int w, int h, uint32_t color)
{
	if (w <= 0 || h <= 0) return;
	uint16_t c = to555(color);
	int x1 = x + w, y1 = y + h;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x1 > SCREEN_W) x1 = SCREEN_W;
	if (y1 > SCREEN_H) y1 = SCREEN_H;
	for (int yy = y; yy < y1; yy++) fillRow(yy, x, x1, c);
}

void gfxEllipse(int cx, int cy, int rx, int ry, uint32_t color)
{
	if (rx < 1 || ry < 1) return;
	uint16_t c = to555(color);
	uint32_t rx2 = (uint32_t)rx * (uint32_t)rx;
	uint32_t ry2 = (uint32_t)ry * (uint32_t)ry;
	for (int dy = -ry; dy <= ry; dy++) {
		uint32_t ad = (uint32_t)(dy < 0 ? -dy : dy);
		uint32_t numer = rx2 * (ry2 - ad * ad);
		uint32_t span = isqrt32(numer) / (uint32_t)ry;
		fillRow(cy + dy, cx - (int)span, cx + (int)span + 1, c);
	}
}

void gfxBar(int x, int y, int w, int h, float fraction, uint32_t fill, uint32_t back)
{
	if (fraction < 0.0f) fraction = 0.0f;
	if (fraction > 1.0f) fraction = 1.0f;
	if (w < 3 || h < 2) return;
	gfxFillRect(x, y, w, h, 0x03070C);
	gfxFillRect(x + 1, y + 1, w - 2, h - 2, back);
	int fw = (int)((float)(w - 2) * fraction);
	if (fw > 0) gfxFillRect(x + 1, y + 1, fw, h - 2, fill);
}

void gfxBlit(const TextureAsset *t, int x, int y, int w, int h, int flipX)
{
	if (!t->pixels || t->w == 0 || t->h == 0 || w <= 0 || h <= 0) return;

	int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > SCREEN_W) x1 = SCREEN_W;
	if (y1 > SCREEN_H) y1 = SCREEN_H;
	if (x0 >= x1 || y0 >= y1) return;

	int32_t stepX = ((int32_t)t->w << 16) / w;
	int32_t stepY = ((int32_t)t->h << 16) / h;
	int32_t accY = (int32_t)(y0 - y) * stepY;

	if (t->fmt == TEX_RGB555 || t->fmt == TEX_RGB555K) {
		const uint16_t *src = (const uint16_t *)t->pixels;
		for (int py = y0; py < y1; py++, accY += stepY) {
			int sy = accY >> 16;
			if (sy >= t->h) sy = t->h - 1;
			const uint16_t *row = src + (size_t)sy * t->w;
			int32_t accX = (int32_t)(x0 - x) * stepX;
			uint16_t *dst = &g_fb[py * SCREEN_W + x0];
			for (int px = x0; px < x1; px++, accX += stepX, dst++) {
				int sx = accX >> 16;
				if (sx >= t->w) sx = t->w - 1;
				if (flipX) sx = t->w - 1 - sx;
				uint16_t v = row[sx];
				if (v || t->fmt == TEX_RGB555) *dst = v; /* RGB555K: 0 = transparente */
			}
		}
		return;
	}

	const uint32_t *src = (const uint32_t *)t->pixels;
	for (int py = y0; py < y1; py++, accY += stepY) {
		int sy = accY >> 16;
		if (sy >= t->h) sy = t->h - 1;
		const uint32_t *row = src + (size_t)sy * t->w;
		int32_t accX = (int32_t)(x0 - x) * stepX;
		uint16_t *dst = &g_fb[py * SCREEN_W + x0];
		for (int px = x0; px < x1; px++, accX += stepX, dst++) {
			int sx = accX >> 16;
			if (sx >= t->w) sx = t->w - 1;
			if (flipX) sx = t->w - 1 - sx;
			uint32_t p = row[sx];
			uint32_t a = p >> 24;
			if (a == 0) continue;
			if (a == 255) {
				*dst = to555(p);
				continue;
			}
			uint32_t r = (p >> 16) & 0xFF;
			uint32_t g = (p >> 8) & 0xFF;
			uint32_t b = p & 0xFF;
			uint16_t d = *dst;
			uint32_t ia = 255 - a;
			uint32_t dr = expand5(d & 31);
			uint32_t dg = expand5((d >> 5) & 31);
			uint32_t db = expand5((d >> 10) & 31);
			r = (r * a + dr * ia + 127) / 255;
			g = (g * a + dg * ia + 127) / 255;
			b = (b * a + db * ia + 127) / 255;
			*dst = (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
		}
	}
}

void gfxBlitRegion(const TextureAsset *t, int srcX, int srcY, int srcW, int srcH,
	int x, int y, int w, int h, int flipX)
{
	if (!t->pixels || t->w == 0 || t->h == 0) return;
	if (w <= 0 || h <= 0 || srcW <= 0 || srcH <= 0) return;
	if (srcX < 0 || srcY < 0 || srcX + srcW > (int)t->w || srcY + srcH > (int)t->h) return;

	int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > SCREEN_W) x1 = SCREEN_W;
	if (y1 > SCREEN_H) y1 = SCREEN_H;
	if (x0 >= x1 || y0 >= y1) return;

	int32_t stepX = ((int32_t)srcW << 16) / w;
	int32_t stepY = ((int32_t)srcH << 16) / h;
	int32_t accY = (int32_t)(y0 - y) * stepY;

	if (t->fmt == TEX_RGB555 || t->fmt == TEX_RGB555K) {
		const uint16_t *src = (const uint16_t *)t->pixels;
		for (int py = y0; py < y1; py++, accY += stepY) {
			int sy = accY >> 16;
			if (sy >= srcH) sy = srcH - 1;
			const uint16_t *row = src + (size_t)(srcY + sy) * t->w;
			int32_t accX = (int32_t)(x0 - x) * stepX;
			uint16_t *dst = &g_fb[py * SCREEN_W + x0];
			for (int px = x0; px < x1; px++, accX += stepX, dst++) {
				int sx = accX >> 16;
				if (sx >= srcW) sx = srcW - 1;
				if (flipX) sx = srcW - 1 - sx;
				uint16_t v = row[srcX + sx];
				if (v || t->fmt == TEX_RGB555) *dst = v; /* RGB555K: 0 = transparente */
			}
		}
		return;
	}

	const uint32_t *src = (const uint32_t *)t->pixels;
	for (int py = y0; py < y1; py++, accY += stepY) {
		int sy = accY >> 16;
		if (sy >= srcH) sy = srcH - 1;
		const uint32_t *row = src + (size_t)(srcY + sy) * t->w;
		int32_t accX = (int32_t)(x0 - x) * stepX;
		uint16_t *dst = &g_fb[py * SCREEN_W + x0];
		for (int px = x0; px < x1; px++, accX += stepX, dst++) {
			int sx = accX >> 16;
			if (sx >= srcW) sx = srcW - 1;
			if (flipX) sx = srcW - 1 - sx;
			uint32_t p = row[srcX + sx];
			uint32_t a = p >> 24;
			if (a == 0) continue;
			if (a == 255) {
				*dst = to555(p);
				continue;
			}
			uint32_t r = (p >> 16) & 0xFF;
			uint32_t g = (p >> 8) & 0xFF;
			uint32_t b = p & 0xFF;
			uint16_t d = *dst;
			uint32_t ia = 255 - a;
			uint32_t dr = expand5(d & 31);
			uint32_t dg = expand5((d >> 5) & 31);
			uint32_t db = expand5((d >> 10) & 31);
			r = (r * a + dr * ia + 127) / 255;
			g = (g * a + dg * ia + 127) / 255;
			b = (b * a + db * ia + 127) / 255;
			*dst = (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
		}
	}
}

/* Tabla de fuente idéntica al port PS3 (5x7, A-Z y 0-9). */
static const uint32_t FONT[36][7] = {
	{14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
	{30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
	{14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
	{7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
	{17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
	{30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
	{15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
	{17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
	{17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
	{14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
	{30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
	{14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
	{14,17,17,15,1,1,14},
};

static void drawGlyph(int x, int y, char c, int scale, uint32_t color)
{
	int index = -1;
	if (c >= 'A' && c <= 'Z') index = c - 'A';
	else if (c >= '0' && c <= '9') index = 26 + c - '0';
	if (index >= 0) {
		for (int row = 0; row < 7; row++)
			for (int col = 0; col < 5; col++)
				if (FONT[index][row] & (1 << (4 - col)))
					gfxFillRect(x + col * scale, y + row * scale, scale, scale, color);
		return;
	}
	if (c == ':') {
		gfxFillRect(x + scale, y + 2 * scale, scale, scale, color);
		gfxFillRect(x + scale, y + 5 * scale, scale, scale, color);
	} else if (c == '.') {
		gfxFillRect(x + 2 * scale, y + 6 * scale, scale, scale, color);
	} else if (c == '!') {
		gfxFillRect(x + 2 * scale, y, scale, 5 * scale, color);
		gfxFillRect(x + 2 * scale, y + 6 * scale, scale, scale, color);
	} else if (c == '?') {
		gfxFillRect(x + scale, y, 3 * scale, scale, color);
		gfxFillRect(x + 3 * scale, y + scale, 2 * scale, scale, color);
		gfxFillRect(x + 3 * scale, y + 2 * scale, scale, 2 * scale, color);
		gfxFillRect(x + 2 * scale, y + 5 * scale, scale, scale, color);
	} else if (c == '+') {
		gfxFillRect(x + 2 * scale, y + scale, scale, 5 * scale, color);
		gfxFillRect(x, y + 3 * scale, 5 * scale, scale, color);
	} else if (c == '-') {
		gfxFillRect(x, y + 3 * scale, 5 * scale, scale, color);
	} else if (c == '/') {
		for (int i = 0; i < 7; i++)
			gfxFillRect(x + (4 - i / 2) * scale, y + i * scale, scale, scale, color);
	}
}

void gfxText(int x, int y, const char *text, int scale, uint32_t color)
{
	for (int i = 0; text[i]; i++) {
		char c = text[i];
		if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
		drawGlyph(x, y, c, scale, color);
		x += 6 * scale;
	}
}

int gfxTextWidth(const char *text, int scale)
{
	return text && text[0] ? ((int)strlen(text) * 6 - 1) * scale : 0;
}

void gfxTextCentered(int y, const char *text, int scale, uint32_t color)
{
	gfxText((SCREEN_W - gfxTextWidth(text, scale)) / 2, y, text, scale, color);
}

void gfxFade(int alpha)
{
	if (alpha < 0) alpha = 0;
	if (alpha > 255) alpha = 255;
	if (alpha == 255) return;
	for (int i = 0; i < SCREEN_W * SCREEN_H; ++i) {
		uint32_t p = g_fb[i];
		uint32_t r = ((p & 31) * alpha) >> 8;
		uint32_t g = (((p >> 5) & 31) * alpha) >> 8;
		uint32_t b = (((p >> 10) & 31) * alpha) >> 8;
		g_fb[i] = (uint16_t)(r | (g << 5) | (b << 10));
	}
}
