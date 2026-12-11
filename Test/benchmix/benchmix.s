/* Four-voice Paula profiling fixture, AmigaOS 3.x / AHI v4+.
 * GNU m68k syntax; position independent, no C runtime.
 * Measures the real driver path (including conversion), never a null sink.
 * All callbacks preserve registers. Capture stops at 8192 bytes and disk I/O
 * happens only after playback stops. PCM is native big-endian mixer format.
 * CASE: mode, voices, rate, idle batches, playing batches, callbacks,
 * nonzero callbacks, EClock Hz, first-output ticks, maximum-output-gap ticks.
 * PROF: pre calls, mixer calls, pre/post ticks, mixer ticks, callback ticks,
 * captured bytes, buffer type, buffer frames, timer-pair ticks, trials, flags.
 * Scratch-device fields (zero when absent): calls, Mix/master/output/channelinfo
 * ticks, selected add-routine, AddLofiByteStereo address, master volume.
 * Final field (index 19): nonzero returns from the original PreTimer (skips).
 * Pre/post includes player and Paula conversion, but excludes hardware ISR
 * entry/exit. Mixer includes master volume and output effect. Timer-pair cost
 * is calibrated; raw totals retain register-save and wrapper bookkeeping.
 */
.equ TAG,0x80000000
.text
.globl start
start:
    movem.l d2-d7/a2-a6,-(sp)
    lea state(pc),a4
    move.l 4.w,a6
    lea dos_name(pc),a1
    moveq #37,d0
    jsr -552(a6)
    move.l d0,0(a4)
    beq finished
    move.l d0,a6
    jsr -60(a6)                /* Output */
    move.l d0,4(a4)
    move.l 4.w,a6
    jsr -666(a6)               /* CreateMsgPort */
    move.l d0,8(a4)
    bne 1f
    lea fail_port(pc),a0
    bra report
1:  move.l d0,a0
    moveq #80,d0
    jsr -654(a6)               /* CreateIORequest */
    move.l d0,12(a4)
    bne 1f
    lea fail_io(pc),a0
    bra report
1:  move.l d0,a1
    move.w #4,48(a1)           /* ahi request version; IOStdReq is 48 bytes */
    lea ahi_name(pc),a0
    move.l #255,d0
    moveq #0,d1
    jsr -444(a6)               /* OpenDevice */
    tst.l d0
    beq 1f
    lea fail_open(pc),a0
    bra report
1:  move.l 12(a4),a0
    move.l 20(a0),16(a4)
    move.l 8(a4),a0
    moveq #40,d0
    jsr -654(a6)
    move.l d0,40(a4)
    beq bad_timer
    move.l d0,a1
    lea timer_name(pc),a0
    moveq #1,d0                /* UNIT_VBLANK */
    moveq #0,d1
    jsr -444(a6)
    tst.l d0
    bne bad_timer
    move.l 40(a4),a0
    move.l 20(a0),44(a4)
    lea sample(pc),a0
    lea sample_info(pc),a1
    move.l a0,4(a1)
    lea hook(pc),a0
    lea hook_entry(pc),a1
    move.l a1,8(a0)
    lea effect(pc),a1
    move.l a0,4(a1)
    lea cases(pc),a5
next_case:
    move.l (a5)+,d5
    beq all_done
    move.l (a5)+,d6
    lea alloc_tags(pc),a1
    move.l d5,4(a1)
    move.l d6,20(a1)
    move.l 16(a4),a6
    jsr -42(a6)                /* AHI_AllocAudioA */
    move.l d0,20(a4)
    bne 1f
    lea fail_alloc(pc),a0
    bra report
1:  move.l d0,a2
    lea sample_info(pc),a0
    moveq #0,d0
    moveq #0,d1
    jsr -90(a6)                /* AHI_LoadSound */
    tst.l d0
    beq 1f
    lea fail_load(pc),a0
    bra report
1:  lea actual_rate(pc),a0
    lea query_tags(pc),a1
    move.l a0,4(a1)
    jsr -60(a6)                /* AHI_ControlAudioA */
    tst.l d0
    bne bad_control
    move.l actual_rate(pc),d0
    beq bad_control
    lea play_tags(pc),a1
    move.l d0,12(a1)           /* 1 voice: match actual mix frequency */
    cmpi.l #1,d6
    beq 1f
    move.l #8000,12(a1)        /* 4 voices: exercise resampling */
1:  clr.l 64(a1)               /* End list after the first voice for 1ch. */
    cmpi.l #1,d6
    beq 1f
    move.l #TAG+40,64(a1)
1:  move.l 20(a4),a2
    jsr -138(a6)               /* AHI_PlayA */
    lea profile(pc),a0
    moveq #31,d0
9:  clr.l (a0)+
    dbra d0,9b
    move.l 20(a4),a2
    move.l 4(a2),profile+40
    lea profile(pc),a0
    move.l a0,(a2)             /* Optional scratch instrumentation counters. */
    move.l 40(a2),a0
    move.l 8(a0),old_mix
    lea mix_wrapper(pc),a1
    move.l a1,8(a0)
    move.l 72(a2),old_pre
    lea pre_wrapper(pc),a1
    move.l a1,72(a2)
    move.l 76(a2),old_post
    lea post_wrapper(pc),a1
    move.l a1,76(a2)
    bsr calibrate
    bsr measure
    move.l d0,24(a4)
    clr.l 28(a4)
    clr.l 32(a4)
    lea effect(pc),a0
    move.l 20(a4),a2
    jsr -84(a6)                /* AHI_SetEffect */
    tst.l d0
    bne bad_control
    clr.l 52(a4)
    clr.l 60(a4)
    move.l 44(a4),a6
    lea eclock(pc),a0
    jsr -60(a6)
    tst.l d0
    beq bad_timer
    lea eclock_rate(pc),a0
    move.l d0,(a0)
    move.l eclock+4(pc),48(a4)
    move.l 16(a4),a6
    move.l 20(a4),a2
 
    lea enable_tags(pc),a1
    jsr -60(a6)                /* start playback */
    tst.l d0
    bne bad_control
    bsr measure
    move.l d0,36(a4)
    lea disable_tags(pc),a1
    jsr -60(a6)                /* stop playback */
    tst.l d0
    bne bad_control
    bsr save_pcm
    tst.b capture_ok
    bne 1f
    lea fail_capture(pc),a0
    bra report
1:
    move.l 20(a4),a2
    move.l 40(a2),a0
    move.l old_mix(pc),8(a0)
    move.l old_pre(pc),72(a2)
    move.l old_post(pc),76(a2)
    jsr -48(a6)                /* AHI_FreeAudio */
    clr.l 20(a4)
    lea result(pc),a3
    addq.l #5,a3
    move.l d5,d0
    bsr hex
    move.l d6,d0
    bsr hex
    move.l actual_rate(pc),d0
    bsr hex
    move.l 24(a4),d0
    bsr hex
    move.l 36(a4),d0
    bsr hex
    move.l 28(a4),d0
    bsr hex
    move.l 32(a4),d0
    bsr hex
    move.l eclock_rate(pc),d0
    bsr hex
    move.l 52(a4),d0
    bsr hex
    move.l 60(a4),d0
    bsr hex
 
    lea result(pc),a0
    bsr output
    lea prof_line(pc),a3
    addq.l #5,a3
    lea profile(pc),a2
    moveq #19,d7
8:  move.l (a2)+,d0
    bsr hex
    dbra d7,8b
    lea prof_line(pc),a0
    bsr output
    tst.l 32(a4)
    bne next_case
    lea fail_silent(pc),a0
    bra report
bad_timer:
    lea fail_timer(pc),a0
    bra report
bad_control:
 
    lea fail_control(pc),a0
    bra report
all_done:
    clr.l exit_code
    lea done(pc),a0
report:
    bsr output
    move.l 16(a4),a6
    move.l 20(a4),d0
    beq 1f
    move.l d0,a2
    jsr -48(a6)
1:  move.l 4.w,a6
    tst.l 16(a4)
    beq 1f
    move.l 12(a4),a1
    jsr -450(a6)               /* CloseDevice */
1:  move.l 12(a4),d0
    beq 1f
    move.l d0,a0
    jsr -660(a6)
1:  tst.l 44(a4)
    beq 1f
    move.l 40(a4),a1
    jsr -450(a6)
1:  move.l 40(a4),d0
    beq 1f
    move.l d0,a0
    jsr -660(a6)
1:  move.l 8(a4),d0
 
    beq 1f
    move.l d0,a0
    jsr -672(a6)
1:  move.l 0(a4),a1
    jsr -414(a6)               /* CloseLibrary */
finished:
    movem.l (sp)+,d2-d7/a2-a6
    move.l exit_code(pc),d0
    rts
output:
    move.l a6,-(sp)
    move.l a0,d2
    moveq #0,d3
1:  tst.b (a0)+
    beq 1f
    addq.l #1,d3
    bra 1b
1:  move.l 0(a4),a6
    move.l 4(a4),d1
    jsr -48(a6)                /* Write */
    move.l (sp)+,a6
    rts
hex:
    moveq #7,d1
1:  rol.l #4,d0
    moveq #15,d2
    and.b d0,d2
    cmpi.b #9,d2
    bls 2f
    addq.b #7,d2
2:  addi.b #48,d2
    move.b d2,(a3)+
    dbra d1,1b
    addq.l #1,a3
    rts
/* Count equal batches of guest work over 25 PAL frames; no host clocks. */
measure:
    lea 0xbfe801,a0            /* CIA-A TOD increments at VBlank. */
    move.b (a0),d2
1:  cmp.b (a0),d2
    beq 1b
    move.b (a0),d2
    moveq #0,d0
2:  moveq #31,d1
1:  dbra d1,1b
    addq.l #1,d0
    move.b (a0),d1
    sub.b d2,d1                /* Modulo 256, even if a VBlank is missed. */
    cmpi.b #25,d1
    blo 2b
    rts
hook_observe:
    lea state(pc),a0
    addq.l #1,28(a0)           /* mixed buffers */
    move.l 12(a1),a1
    moveq #7,d0
1:  tst.l (a1)+                /* Inspect eight initial stereo frames. */
    dbne d0,1b
    beq 2f
    addq.l #1,32(a0)
    movem.l d2-d3/a6,-(sp)
    move.l a0,a1
    lea eclock(pc),a0
    move.l 44(a1),a6
    jsr -60(a6)                /* timer.device/ReadEClock */
    lea state(pc),a0
    move.l eclock+4(pc),d2
    cmpi.l #1,32(a0)
    bne 1f
    move.l d2,d3
    sub.l 48(a0),d3
    move.l d3,52(a0)
    bra 3f
1:  move.l d2,d3
    sub.l 56(a0),d3
    cmp.l 60(a0),d3
    bls 3f
    move.l d3,60(a0)
3:  move.l d2,56(a0)
    movem.l (sp)+,d2-d3/a6
2:  moveq #0,d0
 
    rts
/* ReadEClock into a private slot, preserving everything but D0. */
clock:
    movem.l d1-d3/a0-a1/a6,-(sp)
    lea stamp(pc),a0
    move.l state+44(pc),a6
    jsr -60(a6)
    move.l stamp+4(pc),d0
    movem.l (sp)+,d1-d3/a0-a1/a6
    rts
pre_wrapper:
    movem.l d0-d7/a0-a6,-(sp)
    bsr clock
    move.l d0,pre_start
    addq.l #1,profile
    movem.l (sp)+,d0-d7/a0-a6
    pea pre_return(pc)
    move.l old_pre(pc),-(sp)
    rts
pre_return:
    tst.l d0                  /* Original BOOL return; preserve D0 and ABI Z. */
    beq 1f
    addq.l #1,profile+76       /* Index 19, after all scratch-device fields. */
    tst.l d0                  /* Counter arithmetic must not decide skip. */
1:  rts
post_wrapper:
    movem.l d0-d7/a0-a6,-(sp)
    bsr clock
    sub.l pre_start(pc),d0
    add.l d0,profile+8
    movem.l (sp)+,d0-d7/a0-a6
    move.l old_post(pc),-(sp)
    rts
mix_wrapper:
    movem.l d0-d7/a0-a6,-(sp)
    bsr clock
    move.l d0,mix_start
    addq.l #1,profile+4
    movem.l (sp)+,d0-d7/a0-a6
    pea mix_return(pc)
    move.l old_mix(pc),-(sp)
    rts
mix_return:
    movem.l d0-d7/a0-a6,-(sp)
    bsr clock
    sub.l mix_start(pc),d0
    add.l d0,profile+12
    movem.l (sp)+,d0-d7/a0-a6
    rts
hook_entry:
    movem.l d0-d7/a0-a6,-(sp)
    bsr clock
    move.l d0,output_start
    move.l a1,a3
    bsr hook_observe
    move.l 8(a3),profile+24
    move.l 16(a3),profile+28
    move.l profile+20(pc),d0
    cmpi.l #8192,d0
    bhs 3f
    move.l 16(a3),d1
    lsl.l #2,d1
    cmpi.l #10,8(a3)
    bne 1f
    add.l d1,d1
1:  move.l #8192,d2
    sub.l d0,d2
    cmp.l d2,d1
    bls 2f
    move.l d2,d1
2:  lea pcm(pc),a0
    adda.l d0,a0
    add.l d1,profile+20
    move.l 12(a3),a1
    lsr.l #2,d1
    subq.l #1,d1
2:  move.l (a1)+,(a0)+
    dbra d1,2b
3:  bsr clock
    sub.l output_start(pc),d0
    add.l d0,profile+16
    movem.l (sp)+,d0-d7/a0-a6
    moveq #0,d0
    rts
calibrate:
    movem.l d0-d7/a0-a6,-(sp)
    moveq #63,d7
1:  bsr clock
    move.l d0,d6
    bsr clock
    sub.l d6,d0
    add.l d0,profile+32
    addq.l #1,profile+36
    dbra d7,1b
    movem.l (sp)+,d0-d7/a0-a6
    rts
save_pcm:
    clr.b capture_ok
    movem.l d0-d7/a0-a6,-(sp)
    lea pcm_name(pc),a0
    move.l d5,d0
    andi.b #15,d0
    addi.b #48,d0
    move.b d0,12(a0)
    move.l a0,d1
    move.l #1006,d2
    move.l state(pc),a6
    jsr -30(a6)
    move.l d0,d7
    beq 1f
    move.l d0,d1
    lea pcm(pc),a0
    move.l a0,d2
    move.l profile+20(pc),d3
    jsr -48(a6)
    cmp.l profile+20(pc),d0
    seq capture_ok
    move.l d7,d1
    jsr -36(a6)
1:  movem.l (sp)+,d0-d7/a0-a6
    rts
.align 2
old_mix: .long 0
old_pre: .long 0
old_post: .long 0
pre_start: .long 0
mix_start: .long 0
output_start: .long 0
stamp: .space 8
capture_ok: .long 0
exit_code: .long 20
profile: .space 128
pcm_name: .asciz "SYS:benchmix7.pcm"
prof_line: .asciz "PROF 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000\n"
.align 2
state: .space 64
/* Extra state: timer request/base, start tick, first delay, last tick, max gap. */
.align 2
eclock: .space 8
eclock_rate: .long 0
actual_rate: .long 0
cases: .long 0x20007,4,0x20008,4,0
alloc_tags: .long TAG+1,0,TAG+2,22050,TAG+3,0,TAG+4,1
            .long TAG+7,50<<16,TAG+8,50<<16,TAG+9,50<<16,0,0
 
query_tags: .long TAG+84,0,0,0
enable_tags: .long TAG+80,1,0,0
disable_tags: .long TAG+80,0,0,0
sample_info: .long 0,0,256
hook: .space 20
effect: .long 2,0,0,0,0
.macro channel number,rate,pan
    .long TAG+40,\number,TAG+50,\rate,TAG+51,0x2000,TAG+52,\pan
    .long TAG+53,0,TAG+63,0,TAG+65,256,TAG+41,\number
.endm
play_tags:
    channel 0,8000,0
    channel 1,11025,16384
    channel 2,16000,49152
    channel 3,20000,65536
    .long 0,0
sample:
.rept 16
    .byte 0,24,45,59,64,59,45,24,0,-24,-45,-59,-64,-59,-45,-24
.endr
dos_name: .asciz "dos.library"
ahi_name: .asciz "ahi.device"
fail_port: .asciz "FAIL port\n"
fail_io: .asciz "FAIL request\n"
fail_open: .asciz "FAIL open\n"
fail_alloc: .asciz "FAIL allocate\n"
fail_load: .asciz "FAIL load\n"
fail_control: .asciz "FAIL control or output hook\n"
fail_silent: .asciz "FAIL silent output buffers\n"
timer_name: .asciz "timer.device"
fail_timer: .asciz "FAIL timer.device or EClock\n"
fail_capture: .asciz "FAIL writing PCM capture\n"
result: .asciz "CASE 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000\n"
done: .asciz "PASS probe\n"

.align 2
pcm: .space 8192
