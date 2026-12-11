	.text
	.globl _CheckTimerRegisters
_CheckTimerRegisters:
	movem.l d2-d7/a2-a6,-(sp)
	move.l 48(sp),a0
	move.l 52(sp),a2
	move.l 56(sp),a1
	move.l a1,-(sp)
	pea .Lreturned(pc)
	move.l a0,-(sp)
	move.l #0x5d000000,d0
	move.l #0x5d000001,d1
	move.l #0x5d000002,d2
	move.l #0x5d000003,d3
	move.l #0x5d000004,d4
	move.l #0x5d000005,d5
	move.l #0x5d000006,d6
	move.l #0x5d000007,d7
	move.l #0x5a000000,a0
	move.l #0x5a000001,a1
	move.l #0x5a000003,a3
	move.l #0x5a000004,a4
	move.l #0x5a000005,a5
	move.l #0x5a000006,a6
	rts
.Lreturned:
	movem.l d0-d7/a0-a6,-(sp)
	move.l 60(sp),a0
	move.l sp,a1
	moveq #14,d0
1:
	move.l (a1)+,(a0)+
	dbra d0,1b
	lea 64(sp),sp
	movem.l (sp)+,d2-d7/a2-a6
	rts

	.globl _FixtureReadEClock
_FixtureReadEClock:
	clr.l (a0)
	move.l _FixtureTick,4(a0)
	addq.l #1,_FixtureClockCalls
	move.l #0x1a000000,a0
	move.l #0x1a000001,a1
	move.l #0x1d000001,d1
	move.l #709379,d0
	rts
