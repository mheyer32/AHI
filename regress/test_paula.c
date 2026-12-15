/* The real AHIsub_AllocAudio() of paula.audio, in a 14 bit mode, with stand-ins
   for the libraries it calls.

   run.sh links this with test_paula.a and runs it under vamos, which ignores
   the writes to the hardware. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <libraries/ahi_sub.h>
#include <utility/tagitem.h>

#define REG(reg, arg) arg __asm(#reg)

extern const UWORD MinBufferLength, MixTaskPri;         /* offsets */
extern ULONG AllocAudio(REG(a1, struct TagItem *tags), REG(a2, struct AHIAudioCtrlDrv *ctrl),
                        REG(a6, void *base));

#define VECTORS 160

struct library
{
  struct { UWORD jmp; void *func; } vectors[VECTORS];
  UBYTE base[sizeof(struct GfxBase)];                   /* the largest one */
};

static struct library sys, gfx, util, dos, intui;

static struct                                           /* paulaBase */
{
  struct Library library;
  ULONG flags;
  void *sys;
  ULONG seglist;
  void *gfx, *util, *dos, *intui, *timer, *misc, *card;
  ULONG audiofreq;
  void *lock;
} base;

static const char      *name, *value;                   /* the only variable */
static struct ViewPort *asked;
static int              asks, locks;

static void missing(void)
{
  printf("    call of a function without a stand-in\n  FAIL\n");
  exit(20);
}

static void nothing(void)              { }
static ULONG one(void)                 { return 1; }

static void *my_AllocVec(REG(d0, ULONG size)) { return calloc(1, size); }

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
  static struct TagItem tags[] = { { AHIDB_UserBase + 0, TRUE }, { TAG_DONE } };  /* 14 bit */
  struct AHIAudioCtrlDrv *ctrl = calloc(1, sizeof(struct AHIAudioCtrlDrv));
  UBYTE *paula;

  name = var;
  value = val;
  asked = NULL;
  asks = 0;
  base.lock = NULL;

  ctrl->ahiac_Flags    = AHIACF_STEREO;
  ctrl->ahiac_MixFreq  = 27429;
  ctrl->ahiac_Channels = 32;
  if((AllocAudio(tags, ctrl, &base) & AHISF_ERROR) || locks != 0) return -999;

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
  set(&sys, 132, nothing);                              /* Forbid */
  set(&sys, 138, nothing);                              /* Permit */
  set(&sys, 162, nothing);                              /* SetIntVector */
  set(&sys, 294, one);                                  /* FindTask */
  set(&sys, 684, my_AllocVec);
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

  base.sys       = sys.base;
  base.gfx       = gfx.base;
  base.util      = util.base;
  base.dos       = dos.base;
  base.intui     = intui.base;
  base.audiofreq = 3546895;

  report("no screen is open", buffer("0") == 0 && asks == 0);

  ((struct IntuitionBase *) intui.base)->FirstScreen = &screen;
  report("the first screen is asked", buffer("0") == 0 && asks > 0 && asked == &screen.ViewPort);

  report("AHIpaulaBufferLength too small or large", buffer("-1") == 0 && buffer("70000") == 0
                                                    && buffer("65535") == 65535 && buffer("800") == 800);
  report("variable without a number", priority("abc") == 128 && priority("") == 128
                                      && priority("-5") == -5 && priority("0") == 0);
  return rc;
}
