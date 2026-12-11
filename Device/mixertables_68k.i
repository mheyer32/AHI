/* The byte sample in d7 selects a WORD table entry. The 68000/010 have no
   scaled index: double the index first, clearing bit 8 that the previous
   doubling left behind (MOVE.B only replaces the low byte). */
	.macro	table_index
 .if CPU < 68020
	and.w	#255,d7
	add.w	d7,d7
 .endif
	.endm

	.macro	table_word table, destination
 .if CPU < 68020
	move.w	(\table,d7.w),\destination
 .else
	move.w	(\table,d7.w*2),\destination
 .endif
	.endm

/* Fill the negative and positive byte halves with exact WORD products. */
	.globl	_BuildMixTable
_BuildMixTable:
	move.l	d2,-(sp)
	move.l	8(sp),a0
	move.l	a0,a1
	move.w	14(sp),d1
	/* Adjacent low lanes cannot wrap within either signed-byte half when
	   |gain| <= 65535/127. A negative step always carries into the high lane;
	   subtract that carry from its increment. The final update is unused. */
	move.w	d1,d2
	bpl.b	1f
	neg.w	d2
1:
	cmp.w	#65535/127,d2
	bhi.b	.Lbuild_table_word
	move.w	d1,d0
	lsl.w	#7,d0
	neg.w	d0
	move.w	d0,d2
	add.w	d1,d2
	swap	d0
	move.w	d2,d0
	add.w	d1,d1
	move.w	d1,d2
	swap	d1
	move.w	d2,d1
	tst.w	14(sp)
	bpl.b	1f
	sub.l	#0x10000,d1
1:
	lea	256(a0),a0
	bsr.b	.Lbuild_table_fast
	move.l	a1,a0
	moveq	#0,d0
	move.w	14(sp),d0
	bsr.b	.Lbuild_table_fast
	move.l	(sp)+,d2
	rts
.Lbuild_table_fast:
	moveq	#7,d2
.Lbuild_table_fast_loop:
	.rept	8
	move.l	d0,(a0)+
	add.l	d1,d0
	.endr
	dbra	d2,.Lbuild_table_fast_loop
	rts
.Lbuild_table_word:
	move.w	d1,d0
	lsl.w	#7,d0
	neg.w	d0
	lea	256(a0),a0
	bsr.b	.Lbuild_table_word_half
	move.l	a1,a0
	bsr.b	.Lbuild_table_word_half
	move.l	(sp)+,d2
	rts
.Lbuild_table_word_half:
	moveq	#15,d2
.Lbuild_table_word_loop:
	.rept	8
	move.w	d0,(a0)+
	add.w	d1,d0
	.endr
	dbra	d2,.Lbuild_table_word_loop
	rts

	.macro	table_sample channels, operation, integer=0
 .if \integer == 2
	rol.l	#8,d3
	move.b	d3,d7
 .elseif \integer == 1
	move.b	(a0),d7
 .else
	move.b	(a0,d3.l),d7
 .endif
	table_index
 .if \channels == 3
	table_word a2,d1
	\operation\().w	d1,(a1)+
	table_word a4,d1
	\operation\().w	d1,(a1)+
 .else
	table_word a2,d1
 .ifc \operation,move
 .if \channels == 1
	swap	d1
 .endif
	move.l	d1,(a1)+
 .if \channels == 1
	swap	d1
 .endif
 .else
	\operation\().w	d1,(a1)+
	addq.l	#2,a1
 .endif
 .endif
 .if \integer == 1
	add.l	d5,a0
 .elseif \integer == 0
	add.w	d6,d4
	addx.l	d5,d3
 .endif
	.endm

	.macro	table_loop channels, operation, integer=0
	tst.l	d0
	beq.b	3f
	subq.l	#1,d0
1:
 .if \integer == 2
	move.l	(a0)+,d3
 .endif
	.rept	4
	table_sample \channels,\operation,\integer
	.endr
	dbra	d0,1b
	/* Continue after the low-word counter wraps for very large segments. */
	sub.l	#0x10000,d0
	bcc.b	1b
3:
	tst.l	d2
	beq.b	5f
4:
 .if \integer == 2
	table_sample \channels,\operation,1
 .else
	table_sample \channels,\operation,\integer
 .endif
	subq.l	#1,d2
	bne.b	4b
5:
	.endm

	.macro	table_counted operation, integer
	move.l	d0,d2
	and.l	#3,d2
	lsr.l	#2,d0
	cmp.l	#1,72(sp)
	beq	60f
	cmp.l	#2,72(sp)
	beq	50f
	table_loop 3,\operation,\integer
	bra	70f
50:
	move.l	a4,a2
 .ifc \operation,move
	moveq	#0,d1
	table_loop 2,\operation,\integer
 .else
	addq.l	#2,a1
	table_loop 1,\operation,\integer
	subq.l	#2,a1
 .endif
	bra	70f
60:
 .ifc \operation,move
	moveq	#0,d1
 .endif
	table_loop 1,\operation,\integer
70:
	.endm

	.macro	table_cached_load channels, operation
	move.b	(a0),d7
	table_index
 .ifc \operation,move
 .if \channels != 3
	moveq	#0,d1
 .endif
 .endif
	table_word a2,d1
 .if \channels == 3
	table_word a4,d2
 .else
 .ifc \operation,move
 .if \channels == 1
	swap	d1
 .endif
 .endif
 .endif
	.endm

	.macro	table_cached_store channels, operation
 .if \channels == 3
 .ifc \operation,add
	/* One stereo read/write uses the 020's 32-bit bus; independent WORD
	   additions retain wraparound without carrying right into left. */
	move.l	(a1),d3
	add.w	d2,d3
	swap	d3
	add.w	d1,d3
	swap	d3
	move.l	d3,(a1)+
 .else
	\operation\().w	d1,(a1)+
	\operation\().w	d2,(a1)+
 .endif
 .else
 .ifc \operation,move
	move.l	d1,(a1)+
 .else
	\operation\().w	d1,(a1)+
	addq.l	#2,a1
 .endif
 .endif
	add.w	d6,d4
	.endm

/* Four output frames per counter branch, retaining products between source
   advances. Carry handlers load only when another output frame needs data. */
	.macro	table_cached channels, operation
	move.l	d0,d5
	and.l	#3,d5
	lsr.l	#2,d0
	beq	20f
	subq.l	#1,d0
10:
	table_cached_load \channels,\operation
1:
	table_cached_store \channels,\operation
	bcc.b	2f
	addq.l	#1,a0
	table_cached_load \channels,\operation
2:
	table_cached_store \channels,\operation
	bcc.b	3f
	addq.l	#1,a0
	table_cached_load \channels,\operation
3:
	table_cached_store \channels,\operation
	bcc.b	4f
	addq.l	#1,a0
	table_cached_load \channels,\operation
4:
	table_cached_store \channels,\operation
	bcs.b	14f
	dbra	d0,1b
	bra.b	20f
14:
	addq.l	#1,a0
	dbra	d0,10b
20:
	move.l	d5,d0
	beq.b	24f
	subq.l	#1,d0
21:
	table_cached_load \channels,\operation
22:
	table_cached_store \channels,\operation
	bcs.b	23f
	dbra	d0,22b
	bra.b	24f
23:
	addq.l	#1,a0
	dbra	d0,21b
24:
	.endm

/* Explicit-table helper; the common ADDFUNC ABI remains unchanged.
   Stack: count, left table, right table, source, destination**, Add (64),
   Offset*, channels.
   Only forward active segments are dispatched here. */
	.macro	table_entry name, operation
	.globl	\name
\name:
	movem.l	d2-d7/a2-a4,-(sp)
	move.l	40(sp),d0
	ble	9f
	move.l	44(sp),a2
	move.l	48(sp),a4
	move.l	52(sp),a0
	move.l	56(sp),a3
	move.l	(a3),a1
	move.l	60(sp),d5
	move.w	64(sp),d6
	move.l	68(sp),a3
	move.l	(a3),d3
	move.w	4(a3),d4
	moveq	#0,d7
	/* At low rates the same source frame repeats. Keep its exact table
	   value in registers until the fractional phase carries. DBRA is
	   bounded here; larger counts use the general loop below. */
	tst.l	d5
	bne	.Ltable_regular\@
	cmp.l	#65536,d0
	bhi	.Ltable_regular\@
	/* Re-reading is observable if the output overlaps its source. Use the
	   ordinary loop then; samples bounds the sub-unity source span. */
	move.l	a0,d2
	add.l	d3,d2
	cmp.l	a1,d2
	bcs.b	.Ltable_source_before\@
	sub.l	a1,d2
	move.l	d0,d1
	lsl.l	#2,d1
	cmp.l	d1,d2
	bcs	.Ltable_regular\@
	bra.b	.Ltable_cache_source\@
.Ltable_source_before\@:
	move.l	a1,d1
	sub.l	d2,d1
	cmp.l	d0,d1
	bcs	.Ltable_regular\@
.Ltable_cache_source\@:
	add.l	d3,a0
	cmp.l	#3,72(sp)
	bne	40f
	table_cached 3,\operation
	bra	.Ltable_cached_end\@
40:
	cmp.l	#1,72(sp)
	beq	42f
	move.l	a4,a2
 .ifc \operation,move
	table_cached 2,\operation
 .else
	addq.l	#2,a1
	table_cached 1,\operation
	subq.l	#2,a1
 .endif
	bra	.Ltable_cached_end\@
42:
	table_cached 1,\operation
.Ltable_cached_end\@:
	move.l	a0,d3
	sub.l	52(sp),d3
	bra	6f
.Ltable_regular\@:
	tst.w	d6
	beq	.Ltable_integer\@
	table_counted \operation,0
	bra	6f
.Ltable_integer\@:
	/* An integral step leaves the fractional phase unchanged. */
	add.l	d3,a0
	cmp.l	#1,d5
	bne	.Ltable_stride\@
	cmp.l	#65536,d0
	bhi	.Ltable_stride\@
	/* Read-ahead is safe only when source and destination do not overlap. */
	move.l	a0,d2
 .if CPU < 68020
	/* Byte samples can start at odd addresses; LONG read-ahead cannot. */
	btst	#0,d2
	bne	.Ltable_stride\@
 .endif
	cmp.l	a1,d2
	bcs.b	.Ltable_unit_before\@
	sub.l	a1,d2
	move.l	d0,d1
	lsl.l	#2,d1
	cmp.l	d1,d2
	bcs	.Ltable_stride\@
	bra.b	.Ltable_unit\@
.Ltable_unit_before\@:
	move.l	a1,d1
	sub.l	d2,d1
	cmp.l	d0,d1
	bcs	.Ltable_stride\@
.Ltable_unit\@:
	table_counted \operation,2
	bra	.Ltable_pointer_end\@
.Ltable_stride\@:
	table_counted \operation,1
.Ltable_pointer_end\@:
	move.l	a0,d3
	sub.l	52(sp),d3
6:
	move.l	d3,(a3)
	move.w	d4,4(a3)
	move.l	56(sp),a3
	move.l	a1,(a3)
	move.l	40(sp),d0
9:
	movem.l	(sp)+,d2-d7/a2-a4
	rts
	.endm

	table_entry _AddLofiByteStereoTable, add
	table_entry _WriteLofiByteStereoTable, move
