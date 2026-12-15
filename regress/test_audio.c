/* AHI_AllocAudio(), AHI_ControlAudio() and AHI_FreeAudio().

   The real audioctrl.c, effectinit.c, sound.c, mixer.c, dspecho.c and
   dspechofuncs.c run on the host. Here are the stand-ins for the mode database
   and a driver, whose buffer has exactly the size that AHI tells it. */

#include "ahi_def.h"
#include "audioctrl.h"
#include "header.h"
#include "mixer.h"
#include "sound.h"

#define RATE  44100
#define BLOCK 2048              /* frames of a driver without timing */

static struct AHIBase base;
struct AHIBase       *AHIBase = &base;
const char            DevName[] = "ahi.device";
const ULONG           DriverVersion = 2;
struct Library       *TimerBase;
enum MixBackend_t     MixBackend = MB_NATIVE;

static struct AHIPrivAudioCtrl *ctrl;
static LONG  *buffer;           /* the driver's; NULL: it doesn't play */
static ULONG  driver = AHISF_MIXING | AHISF_TIMING | AHISF_KNOWSTEREO | AHISF_KNOWHIFI;
static int    calls;            /* of player() */

/*** The system ***************************************************************/

ULONG HookEntry()                      { return 0; }
void  HookEntryPreserveAllRegs(void)   { }
void  PreTimerPreserveAllRegs(void)    { }
void  PostTimerPreserveAllRegs(void)   { }
void  ReadEClock()                     { }
int   EasyRequestArgs()                { return 0; }
void  KPrintFArgs()                    { }
void  Alert()                          { CHECK(!"Alert()"); }

void CallHookPkt(struct Hook *h, APTR object, APTR message)
{
  ((void (*)(struct Hook *, APTR, APTR)) h->h_SubEntry)(h, object, message);
}

struct Library *OpenLibrary(const char *name, ULONG version)
{
  static struct Library lib;

  CHECK(strcmp(name, "DEVS:AHI/test.audio") == 0);
  return got() ? live++, &lib : NULL;
}

void CloseLibrary()                    { live--; }

BOOL AddPart(char *dir, const char *file, ULONG size)
{
  strcat(strcat(dir, "/"), file);
  return TRUE;
}

ULONG PackBoolTags(ULONG flags, struct TagItem *tags, struct TagItem *map)
{
  for(; map->ti_Tag != TAG_DONE; map++)
  {
    if(GetTagData(map->ti_Tag, FALSE, tags)) flags |= map->ti_Data;
  }
  return flags;
}

/*** The mode database and the driver *****************************************/

struct AHI_AudioDatabase *LockDatabase(void)
{
  return got() ? live++, (struct AHI_AudioDatabase *) 1 : NULL;
}

void UnlockDatabase()                  { live--; }

struct TagItem *GetDBTagList(struct AHI_AudioDatabase *db, ULONG id)
{
  static struct TagItem mode[] =
  {
    { AHIDB_Volume, TRUE }, { AHIDB_Panning, TRUE }, { AHIDB_Stereo, TRUE },
    { AHIDB_HiFi, TRUE },   { AHIDB_Driver, (ULONG) "test" }, { TAG_DONE }
  };
  return mode;
}

ULONG AHIsub_AllocAudio(struct TagItem *tags, struct AHIAudioCtrlDrv *a)
{
  if(!got()) return AHISF_ERROR;
  if(!(driver & AHISF_TIMING)) a->ahiac_BuffSamples = BLOCK;
  return driver;
}

ULONG AHIsub_Start(ULONG flags, struct AHIAudioCtrlDrv *a)
{
  buffer = malloc(a->ahiac_BuffSize);
  return AHIE_OK;
}

void AHIsub_Stop()                     { free(buffer); buffer = NULL; }
void AHIsub_FreeAudio()                { }
void AHIsub_Update()                   { }
ULONG AHIsub_HardwareControl()         { return 0; }
void AHIsub_Disable()                  { }
void AHIsub_Enable()                   { }
ULONG AHIsub_SetVol()                  { return AHIS_UNKNOWN; }
ULONG AHIsub_SetFreq()                 { return AHIS_UNKNOWN; }
ULONG AHIsub_SetSound()                { return AHIS_UNKNOWN; }
ULONG AHIsub_SetEffect()               { return AHIS_UNKNOWN; }
ULONG AHIsub_LoadSound()               { return AHIS_UNKNOWN; }
ULONG AHIsub_UnloadSound()             { return AHIS_UNKNOWN; }

/*** AHI **********************************************************************/

struct AHIAudioCtrl *AHI_AllocAudioA(struct TagItem *t) { return _AHI_AllocAudioA(t, AHIBase); }
void  AHI_FreeAudio(APTR a)                       { _AHI_FreeAudio(a, AHIBase); }
ULONG AHI_ControlAudioA(APTR a, struct TagItem *t) { return _AHI_ControlAudioA(a, t, AHIBase); }
ULONG AHI_SetEffect(APTR effect, APTR a)          { return _AHI_SetEffect(effect, a, AHIBase); }
void  AHI_UnloadSound(UWORD sound, APTR a)        { _AHI_UnloadSound(sound, a, AHIBase); }
ULONG AHI_SampleFrameSize(ULONG type)             { return _AHI_SampleFrameSize(type, AHIBase); }

/*** Tests ********************************************************************/

void setup(void) { }

static void player(void) { calls++; }

static struct Hook player_hook = { { NULL }, NULL, (HOOKFUNC) player };

/* Four channels and two sounds, two more tags */
static struct AHIPrivAudioCtrl *alloc(Tag tag1, ULONG data1, Tag tag2, ULONG data2)
{
  return ctrl = (struct AHIPrivAudioCtrl *) AHI_AllocAudio(
      AHIA_AudioID, 1,  AHIA_MixFreq, RATE,  AHIA_Channels, 4,  AHIA_Sounds, 2,
      AHIA_PlayerFunc, (ULONG) &player_hook,  tag1, data1,  tag2, data2,  TAG_DONE);
}

static void control(Tag tag, ULONG data)
{
  AHI_ControlAudio(ctrl, tag, data, TAG_DONE);
}

static void set_echo(ULONG delay)
{
  static struct AHIEffDSPEcho echo;

  echo.ahie_Effect     = AHIET_DSPECHO;
  echo.ahiede_Delay    = delay;
  echo.ahiede_Feedback = 0x8000;
  echo.ahiede_Mix      = 0x8000;
  echo.ahiede_Cross    = 0x4000;
  AHI_SetEffect(&echo, ctrl);
}

static void cancel(ULONG effect)
{
  effect |= AHIET_CANCEL;
  AHI_SetEffect(&effect, ctrl);
}

/* What the driver does, over and over */
static void play(int passes)
{
  while(passes-- > 0)
  {
    CallHookPkt(ctrl->ac.ahiac_PlayerFunc, ctrl, NULL);
    CallHookPkt(ctrl->ac.ahiac_MixerFunc, ctrl, buffer);
  }
}

/* Everything that AHI_AllocAudio() needs is missing once */
static void no_memory(void)
{
  int i;

  for(i = 0; ; i++)
  {
    left = i;
    if(alloc(TAG_IGNORE, 0, TAG_IGNORE, 0)) break;
    CHECK(live == 0);
    CHECK(base.ahib_AudioCtrl == NULL);
  }
  CHECK(i == 11);
  left = -1;

  control(AHIC_Play, TRUE);
  play(1);
  AHI_FreeAudio(ctrl);
  CHECK(live == 0);
}

/* Enough for buffers of delays and passes that don't divide each other */
static void play_with_echo(ULONG samples)
{
  CHECK(ctrl->ac.ahiac_BuffSamples == samples);
  set_echo(1000);
  control(AHIC_Play, TRUE);
  play(5);
  cancel(AHIET_DSPECHO);
  AHI_FreeAudio(ctrl);
  CHECK(live == 0);
}

static void player_freq(void)
{
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  play_with_echo(RATE / 50);

  alloc(AHIA_PlayerFreq, 25 << 16, TAG_IGNORE, 0);
  play_with_echo(RATE / 25);

  alloc(AHIA_PlayerFreq, 25, TAG_IGNORE, 0);
  play_with_echo(RATE / 25);

  alloc(AHIA_MinPlayerFreq, 100 << 16, AHIA_MaxPlayerFreq, 100 << 16);
  play_with_echo(RATE / 50);

  alloc(AHIA_PlayerFreq, 200 << 16, AHIA_MinPlayerFreq, 100 << 16);
  control(AHIA_PlayerFreq, 125 << 16);
  play_with_echo(RATE / 125);

  /* 32 BPM; the buffers are for 50 Hz */
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  control(AHIA_PlayerFreq, 0x000ccccc);
  play_with_echo(RATE / 50);
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  control(AHIA_PlayerFreq, 12);
  play_with_echo(RATE / 50);

  /* Above AHIA_MaxPlayerFreq, and nothing new */
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  control(AHIA_PlayerFreq, 100 << 16);
  play_with_echo(RATE / 100);
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  control(AHIA_PlayerFreq, 0);
  play_with_echo(RATE / 50);
}

static void no_player(void)
{
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  control(AHIC_Play, TRUE);
  play(2);
  CHECK(calls == 2);
  control(AHIA_PlayerFunc, 0);
  play(2);
  CHECK(calls == 2);
  control(AHIA_PlayerFunc, (ULONG) &player_hook);
  play(2);
  CHECK(calls == 4);
}

/* AHI_KillAudio() frees the latest one, if it is still there */
static void latest(void)
{
  struct AHIPrivAudioCtrl *first = alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  struct AHIPrivAudioCtrl *second = alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);

  AHI_FreeAudio(first);
  CHECK(base.ahib_AudioCtrl == second);
  AHI_FreeAudio(second);
  CHECK(base.ahib_AudioCtrl == NULL);
}

static void no_timing(void)
{
  driver &= ~AHISF_TIMING;
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  play_with_echo(BLOCK);
}

const struct Test tests[] =
{
  { "AHI_AllocAudio() fails and cleans up",   no_memory },
  { "AHIA_PlayerFreq below the lowest",       player_freq },
  { "AHIA_PlayerFunc is taken away",          no_player },
  { "the latest AHIAudioCtrl",                latest },
  { "a driver that decides the buffer size",  no_timing },
  { NULL }
};
