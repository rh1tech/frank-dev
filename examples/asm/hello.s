@ ARM Thumb assembly on frank-dev: assembled by fkas (the firmware's), linked
@ by TinyCC to the C library and fk_*, run. Thumb-1 instructions, "divided"
@ syntax (as gcc 2.95 writes it): a literal pool for addresses.
	.code	16
	.text
	.align	2
	.global	main
	.thumb_func
main:
	push	{r4, r5, lr}
	ldr	r0, .Lhello		@ puts("Hello...")
	bl	puts
	mov	r4, #1			@ for r4 = 1 .. 10: printf("%d squared is %d\n", r4, r4 * r4)
.Lloop:
	mov	r2, r4
	mul	r2, r4
	mov	r1, r4
	ldr	r0, .Lfmt
	bl	printf
	add	r4, #1
	cmp	r4, #10
	ble	.Lloop
	ldr	r0, .Lhz		@ fk_beep(660, 80)
	mov	r1, #80
	bl	fk_beep
	mov	r0, #0
	pop	{r4, r5, pc}
	.align	2
.Lhello:	.word	hello
.Lfmt:	.word	fmt
.Lhz:	.word	660
	.data
hello:	.asciz	"Hello from Thumb assembly on frank-dev!"
fmt:	.asciz	"%2d squared is %3d\n"
