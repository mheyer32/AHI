/* The real code of paula.audio, with stand-ins for the libraries it calls and
   with ordinary memory instead of the hardware.

   run.sh links this with test_paula.a and runs it under vamos. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <exec/types.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <graphics/gfxbase.h>
#include <hardware/cia.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <intuition/intuitionbase.h>
#include <libraries/ahi_sub.h>
#include <utility/tagitem.h>

#define REG(reg, arg) arg __asm(#reg)

extern const UWORD MinBufferLength, MixTaskPri, MixTask, PlaySoftInt, Input, Stereo[4]; /* offsets */
extern ULONG AllocAudio(REG(a1, struct TagItem *tags), REG(a2, struct AHIAudioCtrlDrv *ctrl),
                        REG(a6, void *base));
extern void  FreeAudio(REG(a2, struct AHIAudioCtrlDrv *ctrl), REG(a6, void *base));
extern void  DisableAudio(REG(a2, struct AHIAudioCtrlDrv *ctrl), REG(a6, void *base));
extern void  EnableAudio(REG(a2, struct AHIAudioCtrlDrv *ctrl), REG(a6, void *base));
extern ULONG Start(REG(d0, ULONG flags), REG(a2, struct AHIAudioCtrlDrv *ctrl), REG(a6, void *base));
extern void  Stop(REG(d0, ULONG flags), REG(a2, struct AHIAudioCtrlDrv *ctrl), REG(a6, void *base));
extern void  CreateTable(REG(a0, BYTE (*table)[2]), REG(a1, const UBYTE *calibration));
extern void  MixerTask(void);
extern void  Block(REG(d0, ULONG length), REG(d1, ULONG scale), REG(a0, const BYTE *sound),
                   REG(a1, void *paula), REG(a2, BYTE *buffer));

struct Custom chips;
struct CIA    cia;

#define VECTORS 160

struct library
{
  struct { UWORD jmp; void *func; } vectors[VECTORS];
  UBYTE base[sizeof(struct GfxBase)];                   /* the largest one */
};

static struct library sys, gfx, util, dos, intui, misc, driver;

static struct                                           /* paulaBase */
{
  struct Library library;
  ULONG flags;
  void *sys;
  ULONG seglist;
  void *gfx, *util, *dos, *intui, *timer, *misc, *card;
  ULONG audiofreq;
  void *lock;
} *const base = (void *) driver.base;

static const char      *name, *value;                   /* the only variable */
static struct ViewPort *asked;
static int              asks, locks, waits, forbids;
static struct Task      task;
static const char      *owners[4];                      /* of the parallel and serial port */
static int              bits14 = TRUE, dma;             /* the mode */
static struct AHIAudioCtrlDrv *ctrl;
static UBYTE           *paula;                          /* its struct paula */

static void missing(void)
{
  printf("    call of a function without a stand-in\n  FAIL\n");
  exit(20);
}

static void nothing(void)              { }
static ULONG zero(void)                { return 0; }
static ULONG one(void)                 { return 1; }

static void my_Forbid(void)            { forbids++; }
static void my_Permit(void)            { forbids--; }
static struct Task *my_FindTask(void)  { return &task; }

static void *my_AllocVec(REG(d0, ULONG size), REG(d1, ULONG flags))
{
  return flags & MEMF_CLEAR ? calloc(1, size) : memset(malloc(size), 0xaa, size);
}

static ULONG my_GetTagData(REG(d0, Tag tag), REG(d1, ULONG def), REG(a0, struct TagItem *tags))
{
  for(; tags->ti_Tag != TAG_DONE; tags++)
  {
    if(tags->ti_Tag == tag) return tags->ti_Data;
  }
  return def;
}

/* The quotient in d0, the remainder in d1 */
static unsigned long long my_UDivMod32(REG(d0, ULONG a), REG(d1, ULONG b))
{
  return (unsigned long long) (a / b) << 32 | a % b;
}

static LONG my_GetVar(REG(d1, const char *var), REG(d2, char *buffer), REG(d3, LONG size))
{
  if(!name || strcmp(var, name) != 0) return -1;
  strncpy(buffer, value, size - 1);
  buffer[size - 1] = '\0';
  return strlen(buffer);
}

static LONG my_StrToLong(REG(d1, char *string), REG(d2, LONG *number))
{
  char *end;

  *number = strtol(string, &end, 10);
  return end > string ? end - string : -1;
}

static void my_LockIBase(void)         { locks++; }
static void my_UnlockIBase(void)       { locks--; }

static ULONG my_GetVPModeID(REG(a0, struct ViewPort *vp))
{
  asked = vp;
  asks++;
  return 0x40000000;                                    /* a graphics card */
}

/* In AHIsub_Stop(): the task mixes once more before it ends */
static ULONG my_Wait(REG(d0, ULONG signals))
{
  waits++;
  chips.dmacon = DMAF_SETCLR | DMAF_AUDIO;
  chips.intreq = INTF_SETCLR | INTF_AUD0;
  return signals;
}

/* In the task: the first signal is from the interrupt */
static ULONG task_Wait(void)
{
  return waits++ ? SIGBREAKF_CTRL_C : SIGBREAKF_CTRL_D;
}

static const char *my_AllocMiscResource(REG(d0, ULONG unit), REG(a1, const char *who))
{
  const char *owner = owners[unit];

  if(!owner) owners[unit] = who;
  return owner;
}

static void make(struct library *lib)
{
  int i;

  for(i = 0; i < VECTORS; i++)
  {
    lib->vectors[i].jmp  = 0x4ef9;
    lib->vectors[i].func = missing;
  }
}

static void set(struct library *lib, int lvo, void *func)
{
  lib->vectors[VECTORS - lvo / 6].func = func;
}

/* A field of struct paula, as long as it is */
static LONG alloc(const char *var, const char *val, UWORD offset, int size)
{
  static struct TagItem tags[] = { { AHIDB_UserBase + 0 }, { AHIDB_UserBase + 2 }, { TAG_DONE } };

  ctrl = calloc(1, sizeof(struct AHIAudioCtrlDrv));
  tags[0].ti_Data = bits14;
  tags[1].ti_Data = dma;
  name = var;
  value = val;
  asked = NULL;
  asks = 0;
  base->lock = NULL;

  ctrl->ahiac_Flags    = AHIACF_STEREO;
  ctrl->ahiac_MixFreq  = 27429;
  ctrl->ahiac_Channels = 4;                             /* the most in a DMA mode */
  ctrl->ahiac_Sounds   = 1;
  if((AllocAudio(tags, ctrl, base) & AHISF_ERROR) || locks != 0) return -999;

  paula = ctrl->ahiac_DriverData;
  return size == 2 ? *(WORD *) (paula + offset) : *(LONG *) (paula + offset);
}

static LONG buffer(const char *val)
{
  return alloc("AHIpaulaBufferLength", val, MinBufferLength, 4);
}

static LONG priority(const char *val)
{
  return alloc("AHIpaulaMixTaskPri", val, MixTaskPri, 2);
}

/* AHI_ControlAudio() stops, and AHI_FreeAudio() again */
static int stop_twice(void)
{
  int off;

  if(priority("0") != 0) return 0;
  *(void **) (paula + MixTask) = &task;
  Stop(AHISF_PLAY, ctrl, base);
  off = chips.dmacon == DMAF_AUDIO && chips.intreq == INTF_AUD0;
  Stop(AHISF_PLAY | AHISF_RECORD, ctrl, base);
  return waits == 1 && off;
}

/* Between AHIsub_Disable() and AHIsub_Enable() the mixer may not run, nor may
   another task run while it mixes */
static int disabled(const char *pri)
{
  int inside;

  priority(pri);
  DisableAudio(ctrl, base);
  inside = forbids;
  EnableAudio(ctrl, base);
  return forbids == 0 ? inside : -1;
}

static int mixing;

static void mix(void)                  { mixing = forbids; }

static int mixes_alone(void)
{
  void **const execbase = (void **) 4, *real = *execbase;

  priority("0");
  ((struct Interrupt *) (paula + PlaySoftInt))->is_Code = mix;
  task.tc_UserData = paula;
  waits = 0;
  set(&sys, 318, task_Wait);
  *execbase = sys.base;
  MixerTask();
  *execbase = real;
  return waits == 2 && mixing == 1 && forbids == 1;     /* it ends under Forbid() */
}

static int record_twice(void)
{
  bits14 = FALSE;
  if(priority("128") != 128) return 0;
  *(UWORD *) (paula + Input) = 2;                       /* Clarity */
  if(Start(AHISF_RECORD, ctrl, base) != AHIE_OK) return 0;
  Stop(AHISF_RECORD, ctrl, base);
  return Start(AHISF_RECORD, ctrl, base) == AHIE_OK;
}

/* A DMA mode can't record: channel 3 plays */
static int record_off(void)
{
  bits14 = FALSE;
  dma = TRUE;
  if(priority("128") != 128) return 0;
  chips.aud[3].ac_vol = 33;
  Stop(AHISF_RECORD, ctrl, base);
  return chips.aud[3].ac_vol == 33;
}

/* Paula plays 65536 words if AUDxLEN is 0. Follows record_off(). */
static int short_blocks(void)
{
  static const BYTE sound[64];
  static BYTE       buffer[512];
  ULONG             length, scale;
  int               i;

  for(scale = 0; scale < 3; scale++)
  {
    for(length = 1; length < 16; length++)
    {
      memset(buffer, 0x55, sizeof buffer);
      Block(length, scale, sound, paula, buffer);
      if(chips.aud[1].ac_len == 0 || chips.aud[1].ac_len > 8) return 0;
      for(i = 0; i < chips.aud[1].ac_len * 2; i++) if(buffer[i] != 0) return 0;
    }
  }
  return 1;
}

/* Even channels are on the left, and play the left half of a stereo sound.
   Follows record_off(), too. */
static int sides(const char *swap)
{
  int i;

  if(alloc("AHIpaulaSwapChannels", swap, Stereo[0], 2) != 0) return 0;
  for(i = 1; i < 4; i++) if(*(WORD *) (paula + Stereo[i]) != (i & 1)) return 0;
  return 1;
}

/* Channels 0 and 1 play the high byte, 64 times as loud as 2 and 3 the low one */
static int calibration(void)
{
  static UBYTE steps[3 * 256];
  static BYTE  table[65536][2];
  int          i, error, worst = 0;

  memset(steps, 0x81, sizeof steps);                    /* what is around the array */
  memset(steps + 256, 0x40, 256);
  CreateTable(table, steps + 256);
  for(i = -32768; i < 32768; i++)
  {
    error = abs(table[(UWORD) i][0] * 64 + table[(UWORD) i][1] - i / 4);
    if(error > worst) worst = error;
  }
  if(worst > 1) printf("    wrong by %d of 8192\n", worst);
  return worst <= 1;
}

/* AHI_AllocAudio() calls AHIsub_FreeAudio() when it fails */
static int same_filter(UBYTE state)
{
  cia.ciapra = state;
  if(priority("128") != -999) return 0;
  FreeAudio(ctrl, base);
  return cia.ciapra == state;
}

static int rc = 0;

static void report(const char *test, int ok)
{
  printf("%s\n  %s\n", test, ok ? "PASS" : "FAIL");
  if(!ok) rc = 20;
}

int main(void)
{
  static struct Screen screen;

  make(&sys);
  set(&sys, 96, one);                                   /* FindResident: skip audio.device */
  set(&sys, 120, nothing);                              /* Disable */
  set(&sys, 126, nothing);                              /* Enable */
  set(&sys, 132, my_Forbid);
  set(&sys, 138, my_Permit);
  set(&sys, 162, nothing);                              /* SetIntVector */
  set(&sys, 294, my_FindTask);
  set(&sys, 306, nothing);                              /* SetSignal */
  set(&sys, 318, my_Wait);
  set(&sys, 324, nothing);                              /* Signal */
  set(&sys, 684, my_AllocVec);
  set(&sys, 690, nothing);                              /* FreeVec */
  make(&util);
  set(&util, 36, my_GetTagData);
  set(&util, 156, my_UDivMod32);
  make(&dos);
  set(&dos, 816, my_StrToLong);
  set(&dos, 906, my_GetVar);
  make(&intui);
  set(&intui, 414, my_LockIBase);
  set(&intui, 420, my_UnlockIBase);
  make(&gfx);
  set(&gfx, 792, my_GetVPModeID);
  ((struct GfxBase *) gfx.base)->ChipRevBits0 = 0xff;   /* AGA */
  make(&misc);
  set(&misc, 6, my_AllocMiscResource);
  make(&driver);
  set(&driver, 66, Stop);                               /* called by AHIsub_Start() */

  base->sys       = sys.base;
  base->gfx       = gfx.base;
  base->util      = util.base;
  base->dos       = dos.base;
  base->intui     = intui.base;
  base->misc      = misc.base;
  base->audiofreq = 3546895;

  report("no screen is open", buffer("0") == 0 && asks == 0);

  ((struct IntuitionBase *) intui.base)->FirstScreen = &screen;
  report("the first screen is asked", buffer("0") == 0 && asks > 0 && asked == &screen.ViewPort);

  report("AHIpaulaBufferLength too small or large", buffer("-1") == 0 && buffer("70000") == 0
                                                    && buffer("65535") == 65535 && buffer("800") == 800);
  report("variable without a number", priority("abc") == 128 && priority("") == 128
                                      && priority("-5") == -5 && priority("0") == 0);
  report("the mixer task ends once, then the sound", stop_twice());
  report("the mixer task stops for changes", disabled("0") == 1 && disabled("128") == 0);
  report("the mixer task isn't interrupted", mixes_alone());
  report("Clarity records again", record_twice());
  report("a DMA mode plays on after AHIC_Record FALSE", record_off());
  report("the end of a sound in a DMA mode", short_blocks());
  report("the sides of stereo sounds in a DMA mode", sides("0") && sides("1"));
  report("calibrated 14 bit", calibration());

  set(&sys, 96, zero);                                  /* now with audio.device, */
  set(&sys, 666, zero);                                 /* but without a port */
  report("the audio filter stays as it was", same_filter(0) && same_filter(CIAF_LED));
  return rc;
}
