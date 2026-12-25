/*
 * exc_vector.S — stub de excepciones para diagnóstico de congelamientos.
 *
 * Se instala saltando desde el vector de excepciones de la PS1 (0x80000080).
 * Encadena al manejador ORIGINAL de PSn00bSDK las interrupciones (code0),
 * syscalls (code8) y breakpoints (code9); para el resto (fallo de memoria,
 * acceso desalineado, instrucción inválida, FPE...) salta a excPaintC(),
 * que pinta la pantalla de un color según el tipo de fallo y se detiene.
 *
 * Solo usa $k0/$k1 (los registros que el hardware ya deja libres al entrar
 * en una excepción), para no corromper el contexto interrumpido.
 */
.set noreorder
.set noat

.global exc_vector_stub
.ent exc_vector_stub
exc_vector_stub:
	mfc0	$k0, $13		/* Cause */
	nop
	andi	$k1, $k0, 0x7C		/* código de excepción << 2 */
	beqz	$k1, 1f			/* 0: interrupción → encadenar */
	nop
	ori	$k0, $zero, 0x20
	beq	$k1, $k0, 1f		/* 8: syscall → encadenar */
	nop
	ori	$k0, $zero, 0x24
	beq	$k1, $k0, 1f		/* 9: breakpoint → encadenar */
	nop

	/* Excepción real: pintar y detenerse (no vuelve nunca). */
	lui	$k0, %hi(excPaintC)
	ori	$k0, $k0, %lo(excPaintC)
	jr	$k0
	nop

1:
	/* Encadenar al manejador original: destino del "j" guardado. */
	lui	$k0, %hi(orig_vec0)
	lw	$k0, %lo(orig_vec0)($k0)
	nop
	lui	$k1, 0x03FF
	ori	$k1, $k1, 0xFFFF
	and	$k0, $k0, $k1		/* máscara de26 bits */
	sll	$k0, $k0, 2
	lui	$k1, 0x8000
	or	$k0, $k0, $k1		/* | 0x80000000 (KSEG0) */
	jr	$k0
	nop
.end exc_vector_stub
