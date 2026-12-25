/*
 * Implementación de sqrtf/fabsf/fmodf para PS1 (sin libm).
 *
 * sqrtf: estimación inicial por truco de bits +4 iteraciones de
 * Newton-Raphson (precisión completa para float de24 bits).
 * fabsf: trivial. fmodf: resto por truncamiento hacia cero.
 */
#include <math.h>

#include <stdint.h>

float fabsf(float x)
{
	return x < 0.0f ? -x : x;
}

float sqrtf(float x)
{
	if (x <= 0.0f) return 0.0f;

	union { float f; uint32_t i; } u;
	u.f = x;
	u.i = (u.i >> 1) + 0x1FC00000u; /* estimación inicial ~sqrt(x) */

	float y = u.f;
	y = 0.5f * (y + x / y);
	y = 0.5f * (y + x / y);
	y = 0.5f * (y + x / y);
	y = 0.5f * (y + x / y);
	return y;
}

float fmodf(float x, float y)
{
	if (y == 0.0f) return 0.0f;
	float q = x / y;
	/* truncar hacia cero */
	if (q >= 0.0f)
		q = (float)(int32_t)q;
	else
		q = (float)(int32_t)q;
	return x - q * y;
}
