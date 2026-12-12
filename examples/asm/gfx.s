@ Graphics from assembly: fk_gfx_open(320, 240, 8), lines in a fan, a key, fk_gfx_close()
	.code	16
	.text
	.align	2
	.global	main
	.thumb_func
main:
	push	{r4, r5, lr}
	sub	sp, #8			@ the fifth argument of fk_gfx_line goes on the stack
	ldr	r0, .L320
	mov	r1, #240
	mov	r2, #8
	bl	fk_gfx_open
	mov	r4, #0			@ for r4 = 0 .. 255 step 2: line(160, 239, r4 + 32, 0, r4)
.Lfan:
	str	r4, [sp]		@ colour
	mov	r0, #160
	mov	r1, #239
	mov	r2, r4
	add	r2, #32
	mov	r3, #0
	bl	fk_gfx_line
	add	r4, #2
	cmp	r4, #255
	ble	.Lfan
	add	r0, sp, #0		@ fk_key_wait(&key) on the stack
	bl	fk_key_wait
	bl	fk_gfx_close
	add	sp, #8
	mov	r0, #0
	pop	{r4, r5, pc}
	.align	2
.L320:	.word	320
