/*
     AHI - Hardware independent audio subsystem
     Copyright (C) 1996-2005 Martin Blom <martin@blom.org>
     
     This library is free software; you can redistribute it and/or
     modify it under the terms of the GNU Library General Public
     License as published by the Free Software Foundation; either
     version 2 of the License, or (at your option) any later version.
     
     This library is distributed in the hope that it will be useful,
     but WITHOUT ANY WARRANTY; without even the implied warranty of
     MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
     Library General Public License for more details.
     
     You should have received a copy of the GNU Library General Public
     License along with this library; if not, write to the
     Free Software Foundation, Inc., 59 Temple Place - Suite 330, Cambridge,
     MA 02139, USA.
*/

/******************************************************************************
** Add-Routines ***************************************************************
******************************************************************************/

/* m68k:

LONG	  Samples		 4(sp) long		Samples
LONG	  ScaleLeft		 8(sp) long		ScaleLeft
LONG	  ScaleRight		12(sp) long		ScaleRight
LONG	 *StartPointLeft	16(sp) long		StartPointLeft
LONG	 *StartPointRight	20(sp) long		StartPointRight
void	 *Src			24(sp) long		Src
void	**Dst			28(sp) long		Dst
LONG	  FirstOffsetI		32(sp) long		FirstOffsetI
Fixed64	  Add			36(sp) long long	Add
Fixed64	 *Offset		44(sp) long		Offset
BOOL	  StopAtZero		50(sp) word		StopAtZero

*/

.set	Samples,	11*4 + 4
.set	ScaleLeft,	11*4 + 8
.set	ScaleRight,	11*4 + 12
.set	StartPointLeft,	11*4 + 16
.set	StartPointRight,11*4 + 20
.set	Src,		11*4 + 24
.set	Dst,		11*4 + 28
.set	FirstOffsetI,	11*4 + 32
.set	AddI,		11*4 + 36
.set	AddF,		11*4 + 40
.set	Offset,		11*4 + 44
.set	StopAtZero,	11*4 + 50

/*

Register usage:

d0	counter
d1	scaleleft
d2	scaleright
d3	int offset
d4.w	fract offset
d5	int add
d6.w	fract offset
a0	src
a1	dst
a2	firstoffset
a5	left lastpoint
a6	right lastpoint

*/

	.text

	.globl	_AddByteMono
	.globl	_AddLofiByteMono
	.globl	_AddByteStereo
	.globl	_AddLofiByteStereo
	.globl	_AddBytesMono
	.globl	_AddLofiBytesMono
	.globl	_AddBytesStereo
	.globl	_AddLofiBytesStereo
	.globl	_AddWordMono
	.globl	_AddLofiWordMono
	.globl	_AddWordStereo
	.globl	_AddLofiWordStereo
	.globl	_AddWordsMono
	.globl	_AddLofiWordsMono
	.globl	_AddWordsStereo
	.globl	_AddLofiWordsStereo
	.globl	_AddByteMonoB
	.globl	_AddLofiByteMonoB
	.globl	_AddByteStereoB
	.globl	_AddLofiByteStereoB
	.globl	_AddBytesMonoB
	.globl	_AddLofiBytesMonoB
	.globl	_AddBytesStereoB
	.globl	_AddLofiBytesStereoB
	.globl	_AddWordMonoB
	.globl	_AddLofiWordMonoB
	.globl	_AddWordStereoB
	.globl	_AddLofiWordStereoB
	.globl	_AddWordsMonoB
	.globl	_AddLofiWordsMonoB
	.globl	_AddWordsStereoB
	.globl	_AddLofiWordsStereoB

/* LoFi uses half the HiFi destination stride. Reuse its phase advance,
   correcting the pointer without reading source or touching output. */
	.macro	lofi_silence name, target, shift
\name:
	move.l	d0,d7
	lsl.l	#\shift,d7
	sub.l	d7,a1
	bra	\target
	.endm

	lofi_silence AddSilenceLofiMono, AddSilenceMono, 1
	lofi_silence AddSilenceLofiStereo, AddSilenceStereo, 2
	lofi_silence AddSilenceLofiMonoB, AddSilenceMonoB, 1
	lofi_silence AddSilenceLofiStereoB, AddSilenceStereoB, 2

AddSilenceMono:
 .if	CPU < 68060
	move.w	d5,d1			/* AddI<65535 */
	swap.w	d1
	move.w	d6,d1			/* d1=Add<<16  */
	mulu.l	d0,d2:d1
	add.w	d1,d4			/* New OffsetF (X) */
	move.w	d2,d1
	swap.w	d1			/* d1=d2:d1>>16 */
	addx.l	d1,d3			/* New OffsetI */
 .else
	move.l	d5,d1
	mulu.l	d0,d1			/* OffsI*Samples */
	move.l	d6,d2
	add.l	d1,d3			/* New OffsetI (1) */
	mulu.l	d0,d2			/* OffsF*Samples... */
	add.w	d2,d4			/* New OffsetF (X) */
	clr.w	d2
	swap.w	d2			/* ...>>16 */
	addx.l	d2,d3			/* New OffsetI (2) */
 .endif
	lsl.l	#2,d0
	add.l	d0,a1			/* Update dst pointer */
	moveq	#0,d0
	rts

AddSilenceStereo:
 .if	CPU < 68060
	move.w	d5,d1			/* AddI<65535 */
	swap.w	d1
	move.w	d6,d1			/* d1=Add<<16  */
	mulu.l	d0,d2:d1
	add.w	d1,d4			/* New OffsetF (X) */
	move.w	d2,d1
	swap.w	d1			/* d1=d2:d1>>16 */
	addx.l	d1,d3			/* New OffsetI */
 .else
	move.l	d5,d1
	mulu.l	d0,d1			/* OffsI*Samples */
	move.l	d6,d2
	add.l	d1,d3			/* New OffsetI (1) */
	mulu.l	d0,d2			/* OffsF*Samples... */
	add.w	d2,d4			/* New OffsetF (X) */
	clr.w	d2
	swap.w	d2			/* ...>>16 */
	addx.l	d2,d3			/* New OffsetI (2) */
 .endif
	lsl.l	#3,d0
	add.l	d0,a1			/* Update dst pointer */
	moveq	#0,d0
	rts

AddSilenceMonoB:
 .if	CPU < 68060
	move.w	d5,d1			/* AddI<65535 */
	swap.w	d1
	move.w	d6,d1			/* d1=Add<<16  */
	mulu.l	d0,d2:d1
	sub.w	d1,d4			/* New OffsetF (X) */
	move.w	d2,d1
	swap.w	d1			/* d1=d2:d1>>16 */
	subx.l	d1,d3			/* New OffsetI */
 .else
	move.l	d5,d1
	mulu.l	d0,d1			/* OffsI*Samples */
	move.l	d6,d2
	sub.l	d1,d3			/* New OffsetI (1) */
	mulu.l	d0,d2			/* OffsF*Samples... */
	sub.w	d2,d4			/* New OffsetF (X) */
	clr.w	d2
	swap.w	d2			/* ...>>16 */
	subx.l	d2,d3			/* New OffsetI (2) */
 .endif
	lsl.l	#2,d0
	add.l	d0,a1			/* Update dst pointer */
	moveq	#0,d0
	rts

AddSilenceStereoB:
 .if	CPU < 68060
	move.w	d5,d1			/* AddI<65535 */
	swap.w	d1
	move.w	d6,d1			/* d1=Add<<16  */
	mulu.l	d0,d2:d1
	sub.w	d1,d4			/* New OffsetF (X) */
	move.w	d2,d1
	swap.w	d1			/* d1=d2:d1>>16 */
	subx.l	d1,d3			/* New OffsetI */
 .else
	move.l	d5,d1
	mulu.l	d0,d1			/* OffsI*Samples */
	move.l	d6,d2
	sub.l	d1,d3			/* New OffsetI (1) */
	mulu.l	d0,d2			/* OffsF*Samples... */
	sub.w	d2,d4			/* New OffsetF (X) */
	clr.w	d2
	swap.w	d2			/* ...>>16 */
	subx.l	d2,d3			/* New OffsetI (2) */
 .endif
	lsl.l	#3,d0
	add.l	d0,a1			/* Update dst pointer */
	moveq	#0,d0
	rts

	.macro	prelude

	movem.l	d2-d7/a2-a6,-(sp)
	move.l	(Samples,sp),d0			/* counter */
	move.l	(ScaleLeft,sp),d1
 	move.l	(ScaleRight,sp),d2
	move.l	(Src,sp),a0
	move.l	([Dst,sp]),a1
	move.l	(FirstOffsetI,sp),a2
	move.l	(AddI,sp),d5			/* Integer add */
	moveq	#0,d6
	move.w	(AddF,sp),d6			/* Fraction add (upper 16 bits) */
	move.l	([Offset,sp],0),d3		/* Integer offset */
	moveq	#0,d4
	move.w	([Offset,sp],4),d4		/* Fraction offset (upper 16 bits) */
	suba.l	a5,a5
	suba.l	a6,a6

	.endm

	.macro	postlude

	sub.l	(Samples,sp),d0
	neg.l	d0				/* Return Samples - d0 */
	movem.l	(sp)+,d2-d7/a2-a6

	.endm

###############################################################################

_AddByteMono:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(-1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.b	(-1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l),d7			/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts


_AddLofiByteMono:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceLofiMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l),d7
	extb.l	d7

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	d7
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	d7
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	d7,a5				/* update lastsample */

	muls.w	d1,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	move.b	(0,a0,d3.l),d7
	ext.w	d7

	muls.w	d1,d7
 	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts
	
###############################################################################

_AddBytesMono:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	tst.l	d2
	bne	2f
	bsr	AddSilenceMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(-2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(-1,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.b	(-2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(-1,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.b	(1,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiBytesMono:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	d7
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	d7
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	d7,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddByteStereo:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(-1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.b	(-1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l),d7			/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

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
 .if \channels == 3
	move.w	(a2,d7.w*2),d1
	\operation\().w	d1,(a1)+
	move.w	(a4,d7.w*2),d1
	\operation\().w	d1,(a1)+
 .else
	move.w	(a2,d7.w*2),d1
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
 .ifc \operation,move
 .if \channels != 3
	moveq	#0,d1
 .endif
 .endif
	move.w	(a2,d7.w*2),d1
 .if \channels == 3
	move.w	(a4,d7.w*2),d2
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

_AddLofiByteStereo:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.w	d2,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
4:	/* .got_sample */
	move.b	(0,a0,d3.l),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.w	d2,d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts
	
###############################################################################

_AddBytesStereo:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	tst.l	d2
	bne	2f
	bsr	AddSilenceStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(-2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(-1,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.b	(-2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(-1,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.b	(1,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiBytesStereo:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts
	
###############################################################################

_AddWordMono:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(-2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.w	(-2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordMono:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceLofiMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	d7
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	d7
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	d7,a5				/* update lastsample */

	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7

	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddWordsMono:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	tst.l	d2
	bne	2f
	bsr	AddSilenceMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(-4,a0,d3.l*4),a3		/* sign extend */
	move.w	(-2,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.w	(-4,a0,d3.l*4),a3		/* sign extend */
	move.w	(-2,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.w	(2,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordsMono:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiMono
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddWordStereo:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(-2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.w	(-2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordStereo:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*2),a3		/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*2),a3		/* sign extend */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddWordsStereo:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	tst.l	d2
	bne	2f
	bsr	AddSilenceStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(-4,a0,d3.l*4),a3		/* sign extend */
	move.w	(-2,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.w	(-4,a0,d3.l*4),a3		/* sign extend */
	move.w	(-2,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.w	(2,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordsStereo:
	prelude

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereo
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	addx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	addx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	addx.l	d5,d3

	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts
	
###############################################################################

_AddByteMonoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.b	(1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l),d7			/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiByteMonoB:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceLofiMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l),d7
	extb.l	d7

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	d7
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	d7
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	d7,a5				/* update lastsample */

	muls.w	d1,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.b	(0,a0,d3.l),d7
	ext.w	d7

	muls.w	d1,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddBytesMonoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	bsr	AddSilenceMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(3,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.b	(2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(3,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.b	(1,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiBytesMonoB:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceLofiMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddByteStereoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.b	(1,a0,d3.l),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l),d7			/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiByteStereoB:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.w	d2,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.b	(0,a0,d3.l),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.w	d2,d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddBytesStereoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	tst.l	d2
	bne	2f
	bsr	AddSilenceStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.b	(2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(3,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.b	(2,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a3				/* sign extend */
	move.b	(3,a0,d3.l*2),d7
	lsl.w	#8,d7
	move.w	d7,a4				/* sign extend */
4:	/* .got_sample */
	move.b	(0,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.b	(1,a0,d3.l*2),d7
	lsl.w	#8,d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.b	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.b	(1,a0,d3.l*2),d7		/* Fetch last endpoint */
	lsl.w	#8,d7
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiBytesStereoB:
	prelude
	asr.l	#8,d1
	asr.l	#8,d2
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.b	(0,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a3				/* sign extend */

	move.b	(1,a0,d3.l*2),d7
	ext.w	d7
	move.w	d7,a4				/* sign extend */

	move.l	a3,d7
	muls.w	d1,d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.w	d2,d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddWordMonoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.w	(2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordMonoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	bsr	AddSilenceLofiMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*2),a3		/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*2),a3		/* sign extend */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddWordsMonoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	tst.l	d2
	bne	2f
	bsr	AddSilenceMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(4,a0,d3.l*4),a3		/* sign extend */
	move.w	(6,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.w	(4,a0,d3.l*4),a3		/* sign extend */
	move.w	(6,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.w	(2,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordsMonoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiMonoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.w	d2,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	move.l	a3,d7
	muls.w	d1,d7
	swap.w	d7
	add.w	d7,(a1)
	move.l	a4,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddWordStereoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	bra.b	4f
3:	/* .not_first */
	move.w	(2,a0,d3.l*2),a3		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*2),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*2),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordStereoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*2),a3		/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*2),a3		/* sign extend */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a3,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

###############################################################################

_AddWordsStereoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne	2f
	tst.l	d2
	bne	2f
	bsr	AddSilenceStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_firstZ */
	move.w	(4,a0,d3.l*4),a3		/* sign extend */
	move.w	(6,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sampleZ */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+

	subq.l	#1,d0
	bne	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	cmp.l	a2,d3
	bne.b	3f
	move.l	([StartPointLeft,sp]),a3
	move.l	([StartPointRight,sp]),a4
	bra.b	4f
3:	/* .not_first */
	move.w	(4,a0,d3.l*4),a3		/* sign extend */
	move.w	(6,a0,d3.l*4),a4		/* sign extend */
4:	/* .got_sample */
	move.w	(0,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a3,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a3

	move.w	(2,a0,d3.l*4),d7
	ext.l	d7
	sub.l	a4,d7
	asr.l	#1,d7
	muls.l	d4,d7
	asr.l	#7,d7
	asr.l	#8,d7
	add.l	d7,a4

	move.l	a3,d7
	muls.l	d1,d7
	add.l	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	add.l	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	move.w	(0,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointLeft,sp])

	move.w	(2,a0,d3.l*4),d7		/* Fetch last endpoint */
	ext.l	d7
	move.l	d7,([StartPointRight,sp])

	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

_AddLofiWordsStereoB:
	prelude
	neg.w	d4

	tst.w	(StopAtZero,sp)
	bne.b	1f
	tst.l	d1
	bne.b	2f
	tst.l	d2
	bne.b	2f
	bsr	AddSilenceLofiStereoB
	bra	7f

0:	/* .next_sampleZ */
	add.w	d6,d4
	subx.l	d5,d3
1:	/* .first_sampleZ */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	tst.l	a5
	bgt.b	5f
	beq.b	6f
	tst.l	a3
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a3
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a3,a5				/* update lastsample */

	tst.l	a6
	bgt.b	5f
	beq.b	6f
	tst.l	a4
	bge.b	7f
	bra.b	6f
5:	/* .lastpoint_gtZ */
	tst.l	a4
	ble.b	7f
6:	/* .lastpoint_checkedZ */
	move.l	a4,a6				/* update lastsample */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+

	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

0:	/* .next_sample */
	add.w	d6,d4
	subx.l	d5,d3
2:	/* .first_sample */
	move.w	(0,a0,d3.l*4),a3		/* sign extend */

	move.w	(2,a0,d3.l*4),a4		/* sign extend */

	move.l	a3,d7
	muls.l	d1,d7
	swap.w	d7
	add.w	d7,(a1)+
	move.l	a4,d7
	muls.l	d2,d7
	swap.w	d7
	add.w	d7,(a1)+
	
	subq.l	#1,d0
	bne.b	0b
	bra.b	8f

7:	/* .abort */
	moveq	#0,d5				/* Prevent the last add */
	moveq	#0,d6
8:	/* .exit */
	add.w	d6,d4
	subx.l	d5,d3

	neg.w	d4
	move.l	d3,([Offset,sp],0)		/* Integer offset */
	move.w	d4,([Offset,sp],4)		/* Fraction offset (16 bit) */

	move.l	a1,([Dst,sp])

	postlude
	rts

	.end
