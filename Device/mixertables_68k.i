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

/* Fill the table with the low words of (sample * gain) >> 5, as the byte
   routines mix: entries 0-127 for samples 0 to 127, then -128 to -1.
   Write gain = 32q + r (0 <= r < 32).

   With r = 0 each entry is the exact product sample * q, as for every
   scale the 8-bit gains of earlier versions held exactly. Two entries
   per long then grow by 2q at once: adjacent low lanes cannot wrap
   within either signed-byte half when |q| <= 65535/127, and a negative
   step always carries into the high lane, so its increment is reduced
   by that carry. The final update is unused.

   Otherwise the next sample adds q to an entry, plus one when r more
   32nds carry. Those 32nds sit in the upper bits of d2, so the carry of
   add.w is the one addx.w needs. Both halves start at a multiple of 32
   (0 and -128), with no 32nds pending. */
	.globl	_BuildMixTable
_BuildMixTable:
	movem.l	d2-d4,-(sp)
	move.l	16(sp),a0
	move.l	a0,a1
	move.w	22(sp),d1
	move.w	d1,d3
	asr.w	#5,d3
	moveq	#31,d0
	and.w	d0,d1
	bne	.Lbuild_table_fraction
	move.w	d3,d1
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
	tst.w	d3
	bpl.b	1f
	sub.l	#0x10000,d1
1:
	lea	256(a0),a0
	bsr.b	.Lbuild_table_fast
	move.l	a1,a0
	moveq	#0,d0
	move.w	d3,d0
	bsr.b	.Lbuild_table_fast
	movem.l	(sp)+,d2-d4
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
	movem.l	(sp)+,d2-d4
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
.Lbuild_table_fraction:
	moveq	#11,d4
	lsl.w	d4,d1
	moveq	#0,d0
	bsr.b	.Lbuild_table_half
	move.w	22(sp),d0
	lsl.w	#2,d0
	neg.w	d0
	bsr.b	.Lbuild_table_half
	movem.l	(sp)+,d2-d4
	rts
.Lbuild_table_half:
	moveq	#0,d2
	moveq	#15,d4
.Lbuild_table_loop:
	.rept	8
	move.w	d0,(a0)+
	add.w	d1,d2
	addx.w	d3,d0
	.endr
	dbra	d4,.Lbuild_table_loop
	rts

	/* Single-byte sources with WORD tables keep the original byte
	   displacements; wider frames and 16-bit sources need word branches. */
	.macro	table_branch condition, label, kind, pair
 .if \pair == 0
  .ifc \kind,word
	\condition\().b	\label
  .else
	\condition\().w	\label
  .endif
 .else
	\condition\().w	\label
 .endif
	.endm

	/* The 68000 has no scaled index: wider frames selected by the index in
	   d3 are addressed through a3, which the loops do not otherwise use. */
	.macro	table_frame size, integer
 .if \integer == 0
  .if \size != 1
   .if CPU < 68020
	move.l	a0,a3
    .if \size == 2
	add.l	d3,a3
	add.l	d3,a3
    .else
	add.l	d3,a3
	add.l	d3,a3
	add.l	d3,a3
	add.l	d3,a3
    .endif
   .endif
  .endif
 .endif
	.endm

	/* Byte \offset of the current frame into d7. \integer selects the frame
	   by the index in d3 (0), by the pointer in a0 (1), or reads it from the
	   LONG read-ahead in d3 (2, single-byte frames). */
	.macro	table_load offset, size, integer
 .if \integer == 2
	rol.l	#8,d3
	move.b	d3,d7
 .elseif \integer != 0
  .if \offset == 0
	move.b	(a0),d7
  .else
	move.b	\offset(a0),d7
  .endif
 .elseif \size == 1
	move.b	(a0,d3.l),d7
 .elseif CPU >= 68020
  .if \size == 2
   .if \offset == 0
	move.b	(a0,d3.l*2),d7
   .else
	move.b	\offset(a0,d3.l*2),d7
   .endif
  .else
   .if \offset == 0
	move.b	(a0,d3.l*4),d7
   .else
	move.b	\offset(a0,d3.l*4),d7
   .endif
  .endif
 .elseif \offset == 0
	move.b	(a3),d7
 .else
	move.b	\offset(a3),d7
 .endif
	.endm

	/* a0 advances by whole frames: add the frame index in d3. */
	.macro	table_skip size
 .if \size == 1
	add.l	d3,a0
 .else
	move.l	d3,d2
  .if \size == 4
	add.l	d2,d2
  .endif
	add.l	d2,d2
	add.l	d2,a0
 .endif
	.endm

	/* One 16-bit sample at byte \offset of the frame, times the gain that
	   \table addresses, as (gain * sample) >> 16. On the 68000 and 68010,
	   kind mul holds a WORD gain and mulhigh holds gain - 0x10000 for gains
	   from 0x8000, whose product needs the sample added to its upper word.
	   From the 68020, kind mull holds the LONG scale. */
	.macro	table_mul_product kind, table, destination, offset, size, integer
 .ifc \kind,mulhigh
	table_mul_load d7,\offset,\integer,\size
	move.w	d7,\destination
	muls.w	(\table),\destination
	swap	\destination
	add.w	d7,\destination
 .else
  .ifc \kind,mul
	table_mul_load \destination,\offset,\integer,\size
	muls.w	(\table),\destination
  .else
	table_mul_load \destination,\offset,\integer,\size
	ext.l	\destination
	muls.l	(\table),\destination
  .endif
	swap	\destination
 .endif
	.endm

	/* The 68000 and 68010 address wider frames through a3. */
	.macro	table_mul_load destination, offset, integer, size
 .if \integer != 0
  .if \offset == 0
	move.w	(a0),\destination
  .else
	move.w	\offset(a0),\destination
  .endif
 .elseif CPU >= 68020
  .if \offset == 0
	move.w	(a0,d3.l*\size),\destination
  .else
	move.w	\offset(a0,d3.l*\size),\destination
  .endif
 .elseif \offset == 0
	move.w	(a3),\destination
 .else
	move.w	\offset(a3),\destination
 .endif
	.endm

	/* The frame's left sample, bytes 0 (and 1), for \table. \reload skips
	   the load when d7 still holds the sample; \zero first clears the
	   destination's upper word for a Write that leaves a side empty. */
	.macro	table_left_product kind, table, destination, size, integer, reload=1, zero=0
 .ifc \kind,word
  .if \reload
	table_load 0,\size,\integer
	table_index
  .endif
  .if \zero
	moveq	#0,\destination
  .endif
	table_word \table,\destination
 .else
	table_mul_product \kind,\table,\destination,0,\size,\integer
 .endif
	.endm

	/* The frame's right sample: the same byte for single sources, the
	   second byte of a byte pair, bytes 2 and 3 of a word pair. */
	.macro	table_right_product kind, table, destination, size, pair, integer, zero=0
 .if \pair == 0
  .ifc \kind,word
   .if \zero
	moveq	#0,\destination
   .endif
	table_word \table,\destination
  .else
	table_mul_product \kind,\table,\destination,0,\size,\integer
  .endif
 .elseif \size == 4
	table_mul_product \kind,\table,\destination,2,\size,\integer
 .else
	table_load 1,\size,\integer
	table_index
  .if \zero
	moveq	#0,\destination
  .endif
	table_word \table,\destination
 .endif
	.endm

	/* \mono output frames hold one word: the products of a frame add up.
	   After the swap, a muls.w product keeps its low word in the upper
	   half, which a Write clears. */
	.macro	table_store_one channels, operation, kind, mono=0
 .if \mono
	\operation\().w	d1,(a1)+
 .else
 .ifc \operation,move
  .ifc \kind,word
   .if \channels == 1
	swap	d1
   .endif
	move.l	d1,(a1)+
   .if \channels == 1
	swap	d1
   .endif
  .else
   .if \channels == 1
	swap	d1
	clr.w	d1
	move.l	d1,(a1)+
   .else
	move.w	d1,d7
	moveq	#0,d1
	move.w	d7,d1
	move.l	d1,(a1)+
   .endif
  .endif
 .else
	\operation\().w	d1,(a1)+
	addq.l	#2,a1
 .endif
 .endif
	.endm
	.macro	table_sample channels, operation, integer=0, size=1, pair=0, kind=word, mono=0
	table_frame \size,\integer
 .if \channels == 3
	table_left_product \kind,a2,d1,\size,\integer
  .if \mono
	\operation\().w	d1,(a1)
  .else
	\operation\().w	d1,(a1)+
  .endif
	table_right_product \kind,a4,d1,\size,\pair,\integer
  .if \mono
	add.w	d1,(a1)+
  .else
	\operation\().w	d1,(a1)+
  .endif
 .else
  .if \pair == 1
   .if \channels == 2
	table_right_product \kind,a2,d1,\size,\pair,\integer
   .else
	table_left_product \kind,a2,d1,\size,\integer
   .endif
  .else
	table_left_product \kind,a2,d1,\size,\integer
  .endif
	table_store_one \channels,\operation,\kind,\mono
 .endif
 .if \integer == 1
	add.l	d5,a0
 .elseif \integer == 0
	add.w	d6,d4
	addx.l	d5,d3
 .endif
	.endm

	.macro	table_loop channels, operation, integer=0, size=1, pair=0, kind=word, mono=0
	tst.l	d0
	table_branch beq,3f,\kind,\pair
	subq.l	#1,d0
1:
 .if \integer == 2
	move.l	(a0)+,d3
 .endif
	.rept	4
	table_sample \channels,\operation,\integer,\size,\pair,\kind,\mono
	.endr
	dbra	d0,1b
	/* Continue after the low-word counter wraps for very large segments. */
	sub.l	#0x10000,d0
	table_branch bcc,1b,\kind,\pair
3:
	tst.l	d2
	table_branch beq,5f,\kind,\pair
4:
 .if \integer == 2
	table_sample \channels,\operation,1,\size,\pair,\kind,\mono
 .else
	table_sample \channels,\operation,\integer,\size,\pair,\kind,\mono
 .endif
	subq.l	#1,d2
	bne.b	4b
5:
	.endm

	.macro	table_counted operation, integer, size=1, pair=0, kind=word, mono=0
	move.l	d0,d2
	and.l	#3,d2
	lsr.l	#2,d0
	cmp.l	#1,72(sp)
	beq	60f
	cmp.l	#2,72(sp)
	beq	50f
	table_loop 3,\operation,\integer,\size,\pair,\kind,\mono
	bra	70f
50:
	move.l	a4,a2
 .ifc \operation,move
	moveq	#0,d1
	table_loop 2,\operation,\integer,\size,\pair,\kind,\mono
 .elseif \mono
	table_loop 2,\operation,\integer,\size,\pair,\kind,\mono
 .else
	addq.l	#2,a1
	table_loop 2,\operation,\integer,\size,\pair,\kind
	subq.l	#2,a1
 .endif
	bra	70f
60:
 .ifc \operation,move
	moveq	#0,d1
 .endif
	table_loop 1,\operation,\integer,\size,\pair,\kind,\mono
70:
	.endm

	/* The 68040 and 68060 byte-table entries load each frame's bytes one
	   load ahead: a table index loaded by the instruction before stalls
	   the 68060's address stage. d3 (and d7 for byte pairs) holds the
	   current frame's bytes; d5 counts the loads ahead the call may make,
	   so it reads only frames the call mixes. */
	.macro	table_preload_check kind, mono
	.set	TABLE_PRELOAD,0
 .if TABLE_WORD_STORES
  .ifc \kind,word
   .if \mono == 0
	.set	TABLE_PRELOAD,1
   .endif
  .endif
 .endif
	.endm

	.macro	table_preload_load channels, size, pair
 .if \channels == 3
	move.w	(a2,d3.w*2),d1
  .if \pair
	move.w	(a4,d7.w*2),d2
  .else
	move.w	(a4,d3.w*2),d2
  .endif
 .elseif \pair && \channels == 2
	move.w	(a2,d7.w*2),d1
 .else
	move.w	(a2,d3.w*2),d1
 .endif
	subq.l	#1,d5
	bmi.b	.Ltable_preload\@
	move.b	\size(a0),d3
 .if \pair
	move.b	\size+1(a0),d7
 .endif
.Ltable_preload\@:
	.endm

	/* From the 68020, the 16-bit loads of a two-sided frame advance the
	   source as they read it: the cached loop then needs no separate
	   advance when the phase carries, and a0 stays one frame ahead while
	   the products are held. */
	.macro	table_postinc_check channels, kind
	.set	TABLE_POSTINC,0
 .if CPU >= 68020
  .if \channels == 3
   .ifc \kind,mul
	.set	TABLE_POSTINC,1
   .endif
   .ifc \kind,mull
	.set	TABLE_POSTINC,1
   .endif
  .endif
 .endif
	.endm

	.macro	table_cached_load channels, operation, size=1, pair=0, kind=word, mono=0
	table_preload_check \kind,\mono
	table_postinc_check \channels,\kind
 .if TABLE_PRELOAD
	table_preload_load \channels,\size,\pair
 .elseif \channels == 3
	/* From the 68020, the two 16-bit products form independent chains,
	   interleaved for the 68060's pipelines. */
  .set	TABLE_INTERLEAVE,0
  .ifc \kind,mull
  .set	TABLE_INTERLEAVE,1
  .endif
  .ifc \kind,mul
  .if CPU >= 68020
  .set	TABLE_INTERLEAVE,1
  .endif
  .endif
  .if TABLE_INTERLEAVE
   .if TABLE_POSTINC
    .if \pair
	move.w	(a0)+,d1
	move.w	(a0)+,d2
    .else
	move.w	(a0),d2
	move.w	(a0)+,d1
    .endif
   .else
	table_mul_load d1,0,1,\size
	table_mul_load d2,2*\pair,1,\size
   .endif
   .ifc \kind,mull
	ext.l	d1
	ext.l	d2
	muls.l	(a2),d1
	muls.l	(a4),d2
   .else
	muls.w	(a2),d1
	muls.w	(a4),d2
   .endif
	swap	d1
	swap	d2
  .else
	table_left_product \kind,a2,d1,\size,1
	table_right_product \kind,a4,d2,\size,\pair,1
  .endif
  .if \mono
	add.w	d2,d1
  .endif
 .else
 .ifc \operation,move
  .if \pair == 1
   .if \channels == 2
	table_right_product \kind,a2,d1,\size,\pair,1,1
   .else
	table_left_product \kind,a2,d1,\size,1,1,1
   .endif
  .else
	table_left_product \kind,a2,d1,\size,1,1,1
  .endif
  .if \mono == 0
   .if \channels == 1
	swap	d1
   .endif
   .ifnc \kind,word
    .if \channels == 1
	clr.w	d1
    .else
	move.w	d1,d7
	moveq	#0,d1
	move.w	d7,d1
    .endif
   .endif
  .endif
 .else
  .if \pair == 1
   .if \channels == 2
	table_right_product \kind,a2,d1,\size,\pair,1
   .else
	table_left_product \kind,a2,d1,\size,1
   .endif
  .else
	table_left_product \kind,a2,d1,\size,1
  .endif
 .endif
 .endif
	.endm

	/* Entries assembled with TABLE_WORD_STORES set, for the 68040 and
	   68060, add each word in place: their caches make that cheaper than
	   the 32-bit read and write. */
	.macro	table_cached_store channels, operation, mono=0
 .if \mono
	\operation\().w	d1,(a1)+
 .elseif \channels == 3
 .ifc \operation,add
  .if TABLE_WORD_STORES
	add.w	d1,(a1)+
	add.w	d2,(a1)+
  .else
	/* One stereo read/write uses the 020's 32-bit bus; independent WORD
	   additions retain wraparound without carrying right into left. */
	move.l	(a1),d3
	add.w	d2,d3
	swap	d3
	add.w	d1,d3
	swap	d3
	move.l	d3,(a1)+
  .endif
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

	/* The source advance when the phase carries; postincrement loads
	   have made it already. */
	.macro	table_cached_advance size
 .if TABLE_POSTINC == 0
	addq.l	#\size,a0
 .endif
	.endm

/* Four output frames per counter branch, retaining products between source
   advances. Carry handlers load only when another output frame needs data. */
	.macro	table_cached channels, operation, size=1, pair=0, kind=word, mono=0
	table_preload_check \kind,\mono
	table_postinc_check \channels,\kind
 .if TABLE_PRELOAD
	/* d5: the source frames after the first that the call reads. The
	   remainder of the count waits in a3. */
	move.l	d0,d5
	subq.l	#1,d5
	mulu.w	d6,d5
	moveq	#0,d1
	move.w	d4,d1
	add.l	d1,d5
	clr.w	d5
	swap	d5
	moveq	#0,d3
	move.b	(a0),d3
  .if \pair
	move.b	1(a0),d7
  .endif
	move.l	d0,d1
	and.l	#3,d1
	move.l	d1,a3
 .else
	move.l	d0,d5
	and.l	#3,d5
 .endif
	lsr.l	#2,d0
	beq	20f
	subq.l	#1,d0
10:
	table_cached_load \channels,\operation,\size,\pair,\kind,\mono
1:
	table_cached_store \channels,\operation,\mono
	table_branch bcc,2f,\kind,\pair
	table_cached_advance \size
	table_cached_load \channels,\operation,\size,\pair,\kind,\mono
2:
	table_cached_store \channels,\operation,\mono
	table_branch bcc,3f,\kind,\pair
	table_cached_advance \size
	table_cached_load \channels,\operation,\size,\pair,\kind,\mono
3:
	table_cached_store \channels,\operation,\mono
	table_branch bcc,4f,\kind,\pair
	table_cached_advance \size
	table_cached_load \channels,\operation,\size,\pair,\kind,\mono
4:
	table_cached_store \channels,\operation,\mono
	table_branch bcs,14f,\kind,\pair
	dbra	d0,1b
 .if TABLE_PRELOAD
	/* No carry: the products still hold, and d3 already holds the next
	   frame, so the remainder starts with a store. */
	move.l	a3,d0
	table_branch beq,24f,\kind,\pair
	subq.l	#1,d0
	bra.b	22f
 .elseif TABLE_POSTINC
	/* No carry: the products still hold, and a0 is a frame ahead. */
	move.l	d5,d0
	table_branch beq,25f,\kind,\pair
	subq.l	#1,d0
	bra.b	22f
 .else
	bra.b	20f
 .endif
14:
	table_cached_advance \size
	dbra	d0,10b
20:
 .if TABLE_PRELOAD
	move.l	a3,d0
 .else
	move.l	d5,d0
 .endif
	table_branch beq,24f,\kind,\pair
	subq.l	#1,d0
21:
	table_cached_load \channels,\operation,\size,\pair,\kind,\mono
22:
	table_cached_store \channels,\operation,\mono
	bcs.b	23f
	dbra	d0,22b
 .if TABLE_POSTINC
25:
	subq.l	#\size,a0
 .endif
	bra.b	24f
23:
	table_cached_advance \size
	dbra	d0,21b
24:
	.endm

/* Explicit-table helper; the common ADDFUNC ABI remains unchanged.
   Stack: count, left table, right table, source, destination**, Add (64),
   Offset*, channels, loop*. \size is the source frame size in bytes,
   \pair marks a frame with separate left and right samples, \kind the
   table entries, \mono an output frame of one word. Only forward active
   segments are dispatched here.

   A struct TableLoop (mixertables.h) repeats the sound: count runs past
   the end of sound, and each time it is reached the source pointer moves
   back to the start, as Mix() does between calls. Mix() passes one only
   for steps below one, counts up to 65536 and output apart from the
   sound, so the cached loop mixes every round. */
TL_LEFT		= 0
TL_ROUND	= 4
TL_SAMPLES	= 8
TL_COMPARE	= 12
TL_BYTES	= 16
TL_WRAPS	= 20
TL_REST		= 24
	.macro	table_entry name, operation, size=1, pair=0, kind=word, mono=0
	/* Hunks load 8-byte aligned. Aligning each helper keeps its loops
	   where the 68060 fetches them best, whatever comes before. */
	.balignw 8,0x4e71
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
	move.l	76(sp),d1
	bne	.Ltable_loop_first\@
 .if \size == 1
	/* Re-reading is observable if the output overlaps its source. Use the
	   ordinary loop then; samples bounds the sub-unity source span. Wider
	   frames never overlap: the mixer keeps the routine for those. */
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
 .endif
.Ltable_cache_source\@:
	table_skip \size
.Ltable_round\@:
	cmp.l	#3,72(sp)
	bne	40f
	table_cached 3,\operation,\size,\pair,\kind,\mono
	bra	.Ltable_cached_end\@
40:
	cmp.l	#1,72(sp)
	beq	42f
	move.l	a4,a2
 .ifc \operation,move
	table_cached 2,\operation,\size,\pair,\kind,\mono
 .elseif \mono
	table_cached 2,\operation,\size,\pair,\kind,\mono
 .else
	addq.l	#2,a1
	table_cached 2,\operation,\size,\pair,\kind
	subq.l	#2,a1
 .endif
	bra	.Ltable_cached_end\@
42:
	table_cached 1,\operation,\size,\pair,\kind,\mono
.Ltable_cached_end\@:
	move.l	76(sp),d1
	bne.b	.Ltable_loop_next\@
.Ltable_cached_done\@:
	move.l	a0,d3
	sub.l	52(sp),d3
 .if \size == 2
	lsr.l	#1,d3
 .elseif \size == 4
	lsr.l	#2,d3
 .endif
	bra	6f
.Ltable_loop_first\@:
	move.l	d1,a3
	clr.l	TL_WRAPS(a3)
	move.l	TL_ROUND(a3),d1
	table_skip \size
	bra.b	.Ltable_loop_count\@
.Ltable_loop_next\@:
	/* The end of sound: back to the start, then the frames to the next
	   end, one fewer when the phase is past the remainder. */
	move.l	d1,a3
	move.l	TL_LEFT(a3),d0
	beq.b	.Ltable_cached_done\@
	sub.l	TL_BYTES(a3),a0
	addq.l	#1,TL_WRAPS(a3)
	move.l	TL_SAMPLES(a3),d1
	moveq	#0,d2
	move.w	d4,d2
	cmp.l	TL_COMPARE(a3),d2
	ble.b	.Ltable_loop_round\@
	subq.l	#1,d1
.Ltable_loop_round\@:
	move.l	d1,TL_ROUND(a3)
.Ltable_loop_count\@:
	/* d0 frames still to mix, d1 to the end of sound. */
	sub.l	d1,d0
	bls.b	.Ltable_loop_last\@
	move.l	d0,TL_LEFT(a3)
	move.l	d1,d0
	bra	.Ltable_round\@
.Ltable_loop_last\@:
	add.l	d1,d0
	sub.l	d0,d1
	move.l	d1,TL_REST(a3)
	clr.l	TL_LEFT(a3)
	bra	.Ltable_round\@
.Ltable_regular\@:
	tst.w	d6
	beq	.Ltable_integer\@
	table_counted \operation,0,\size,\pair,\kind,\mono
	bra	6f
.Ltable_integer\@:
	/* An integral step leaves the fractional phase unchanged. */
	table_skip \size
 .if \size == 1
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
	table_counted \operation,2,1,0,\kind,\mono
	bra	.Ltable_pointer_end\@
 .else
	/* Wider frames walk a pointer that advances by whole frames. */
	add.l	d5,d5
  .if \size == 4
	add.l	d5,d5
  .endif
 .endif
.Ltable_stride\@:
	table_counted \operation,1,\size,\pair,\kind,\mono
.Ltable_pointer_end\@:
	move.l	a0,d3
	sub.l	52(sp),d3
 .if \size == 2
	lsr.l	#1,d3
 .elseif \size == 4
	lsr.l	#2,d3
 .endif
6:
	move.l	68(sp),a3
	move.l	d3,(a3)
	move.w	d4,4(a3)
	move.l	56(sp),a3
	move.l	a1,(a3)
	move.l	40(sp),d0
9:
	movem.l	(sp)+,d2-d7/a2-a4
	rts
	.endm

	.set	TABLE_WORD_STORES,0
	table_entry _AddLofiByteStereoTable, add
	table_entry _WriteLofiByteStereoTable, move
	table_entry _AddLofiBytesStereoTable, add, 2, 1
	table_entry _WriteLofiBytesStereoTable, move, 2, 1

/* 16-bit sources take one muls.w per sample at gains that fit a WORD. */
	table_entry _AddLofiWordStereoMul, add, 2, 0, mul
	table_entry _WriteLofiWordStereoMul, move, 2, 0, mul
	table_entry _AddLofiWordsStereoMul, add, 4, 1, mul
	table_entry _WriteLofiWordsStereoMul, move, 4, 1, mul

 .if CPU >= 68020
/* From the 68020, other gains take one muls.l per sample, by the scale. */
	table_entry _AddLofiWordStereoMulL, add, 2, 0, mull
	table_entry _WriteLofiWordStereoMulL, move, 2, 0, mull
	table_entry _AddLofiWordsStereoMulL, add, 4, 1, mull
	table_entry _WriteLofiWordsStereoMulL, move, 4, 1, mull

/* Additions for the 68040 and 68060. Writes store the same way on every
   CPU and keep the entries above. */
	.set	TABLE_WORD_STORES,1
	table_entry _AddLofiByteStereoTable040, add
	table_entry _AddLofiBytesStereoTable040, add, 2, 1
	table_entry _AddLofiWordStereoMul040, add, 2, 0, mul
	table_entry _AddLofiWordsStereoMul040, add, 4, 1, mul
	table_entry _AddLofiWordStereoMulL040, add, 2, 0, mull
	table_entry _AddLofiWordsStereoMulL040, add, 4, 1, mull
	.set	TABLE_WORD_STORES,0
 .else
/* Mono output: one word per frame. */
	table_entry _AddLofiByteMonoTable, add, 1, 0, word, 1
	table_entry _WriteLofiByteMonoTable, move, 1, 0, word, 1
	table_entry _AddLofiBytesMonoTable, add, 2, 1, word, 1
	table_entry _WriteLofiBytesMonoTable, move, 2, 1, word, 1

/* The 68000 and 68010 also take gains from 0x8000 to 0x17fff on each
   audible side, such as full volume and the centred position ahi.device
   plays at by default. */
	table_entry _AddLofiWordMonoMul, add, 2, 0, mul, 1
	table_entry _WriteLofiWordMonoMul, move, 2, 0, mul, 1
	table_entry _AddLofiWordsMonoMul, add, 4, 1, mul, 1
	table_entry _WriteLofiWordsMonoMul, move, 4, 1, mul, 1
	table_entry _AddLofiWordStereoMulHigh, add, 2, 0, mulhigh
	table_entry _WriteLofiWordStereoMulHigh, move, 2, 0, mulhigh
	table_entry _AddLofiWordsStereoMulHigh, add, 4, 1, mulhigh
	table_entry _WriteLofiWordsStereoMulHigh, move, 4, 1, mulhigh
	table_entry _AddLofiWordMonoMulHigh, add, 2, 0, mulhigh, 1
	table_entry _WriteLofiWordMonoMulHigh, move, 2, 0, mulhigh, 1
	table_entry _AddLofiWordsMonoMulHigh, add, 4, 1, mulhigh, 1
	table_entry _WriteLofiWordsMonoMulHigh, move, 4, 1, mulhigh, 1
 .endif
