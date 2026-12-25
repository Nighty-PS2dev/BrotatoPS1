/*
 * math.h mínimo para PSn00bSDK.
 *
 * El toolchain de PS1 no incluye libm ni <math.h>. El juego solo usa
 * sqrtf/fabsf/fmodf, así que este archivo los declara y mymath.cpp los
 * implementa. En el build de PC se usa el <math.h> del sistema (este
 * archivo solo se compila en la build de PS1).
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

float sqrtf(float x);
float fabsf(float x);
float fmodf(float x, float y);

#ifdef __cplusplus
}
#endif
