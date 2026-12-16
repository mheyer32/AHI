/* AHI_AllocAudio(), AHI_ControlAudio(), AHI_SetEffect() and delayed changes.

   The real audioctrl.c, effectinit.c, sound.c, mixer.c, dspecho.c and
   dspechofuncs.c run on the host. Here are the stand-ins for the mode database
   and a driver, whose buffer has exactly the size that AHI tells it. */

#include "ahi_def.h"
#include "addroutines.h"
#include "audioctrl.h"
#include "dsp.h"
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

  if(strcmp(name, "DEVS:AHI/test.audio") != 0) return NULL;
  return got() ? live++, &lib : NULL;
}

void CloseLibrary()                    { live--; }

BOOL AddPart(char *dir, const char *file, ULONG size)
{
  if(strlen(dir) + 1 + strlen(file) >= size) return FALSE;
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

static const char *driver_name = "test";

struct TagItem *GetDBTagList(struct AHI_AudioDatabase *db, ULONG id)
{
  static struct TagItem mode[] =
  {
    { AHIDB_Volume, TRUE }, { AHIDB_Panning, TRUE }, { AHIDB_Stereo, TRUE },
    { AHIDB_HiFi, TRUE },   { AHIDB_Driver },         { TAG_DONE }
  };
  mode[4].ti_Data = (ULONG) driver_name;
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

static int updates, on_disable;

void AHIsub_Update()                   { updates++; }
ULONG AHIsub_HardwareControl()         { return 0; }

/* What the mixer had if it ran right before this: every channel */
void AHIsub_Disable()
{
  struct AHIChannelData *cd;
  int i = 0;

  if(!on_disable) return;
  for(cd = ctrl->ahiac_WetList; cd; cd = cd->cd_Succ) i++;
  for(cd = ctrl->ahiac_DryList; cd; cd = cd->cd_Succ) i++;
  CHECK(i == ctrl->ac.ahiac_Channels);
}

void AHIsub_Enable()                   { }
ULONG AHIsub_SetVol()                  { return AHIS_UNKNOWN; }
ULONG AHIsub_SetFreq()                 { return AHIS_UNKNOWN; }
ULONG AHIsub_SetSound()                { return AHIS_UNKNOWN; }
ULONG AHIsub_SetEffect()               { return AHIS_UNKNOWN; }
ULONG AHIsub_LoadSound()               { return AHIS_UNKNOWN; }
ULONG AHIsub_UnloadSound()             { return AHIS_UNKNOWN; }

/* Drivers use the arguments as indexes without a check. This one has no inputs, and
   like paula.audio it can return the index of a frequency that is too high. */
LONG AHIsub_GetAttr(ULONG attribute, LONG arg, LONG def)
{
  static const ULONG frequencies[] = { 8000, 22050, 44100 };
  static const char *outputs[] = { "Line", "Speaker" };

  switch(attribute)
  {
    case AHIDB_Frequencies: return 3;
    case AHIDB_Frequency:   return frequencies[arg];
    case AHIDB_Index:       return arg / 10000;
    case AHIDB_Outputs:     return 2;
    case AHIDB_Output:      return (LONG) outputs[arg];
  }
  return def;
}

struct Library *LocaleBase;
STRPTR GetCatalogStr()                 { return NULL; }

struct TagItem *FindTagItem(Tag tag, struct TagItem *tags)
{
  struct TagItem *t;

  while((t = NextTagItem(&tags)) && t->ti_Tag != tag);
  return t;
}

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

static struct AHIEffDSPEcho echo = { AHIET_DSPECHO, 0, 0x8000, 0x8000, 0x4000 };

static ULONG set_echo(ULONG delay)
{
  echo.ahiede_Delay = delay;
  return AHI_SetEffect(&echo, ctrl);
}

static ULONG cancel(ULONG effect)
{
  effect |= AHIET_CANCEL;
  return AHI_SetEffect(&effect, ctrl);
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
  CHECK(ctrl->ac.ahiac_MaxBuffSamples == BLOCK);        /* for the driver */
  play_with_echo(BLOCK);
}

static void echo_twice(void)
{
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  CHECK(set_echo(1000) == AHIE_OK);
  CHECK(set_echo(500) == AHIE_OK);

  left = 0;
  CHECK(set_echo(2000) == AHIE_NOMEM);
  left = -1;
  CHECK(ctrl->ahiac_EffDSPEchoStruct->ahiecho_Delay == 500);

  control(AHIC_Play, TRUE);
  play(5);
  CHECK(cancel(AHIET_DSPECHO) == AHIE_OK);
  AHI_FreeAudio(ctrl);
  CHECK(live == 0);
}

/* Silence stays silent, and full scale doesn't change its sign */
static void full_feedback(void)
{
  WORD *delayed;
  int   i, n;

  echo.ahiede_Feedback = echo.ahiede_Mix = 0x10000;
  echo.ahiede_Cross = 0;
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  set_echo(1000);
  control(AHIC_Play, TRUE);
  play(40);
  n = ctrl->ac.ahiac_BuffSamples * 2;
  for(i = 0; i < n && buffer[i] == 0; i++);
  CHECK(i == n);

  delayed = (WORD *) ctrl->ahiac_EffDSPEchoStruct->ahiecho_Buffer;
  for(i = ctrl->ahiac_EffDSPEchoStruct->ahiecho_BufferSize / 2; i > 0; i--) *delayed++ = 32767;
  play(5);
  for(i = 0; i < n && buffer[i] > 0; i++);
  CHECK(i == n);
}

static void effect_errors(void)
{
  struct AHIEffMasterVolume volume = { AHIET_MASTERVOLUME, 0x20000 };
  struct { ULONG effect; UWORD channels; UBYTE mask[4]; } mask =
      { AHIET_DSPMASK, 4, { AHIEDM_WET, AHIEDM_DRY, AHIEDM_WET, AHIEDM_DRY } };
  ULONG unknown = 999;
  int   i;

  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);

  for(i = 0; i < 2; i++)        /* the second time, nothing is new */
  {
    CHECK(AHI_SetEffect(&volume, ctrl) == AHIE_OK);
    CHECK(ctrl->ahiac_SetMasterVolume == 0x20000);
  }
  for(i = 0; i < 2; i++)
  {
    CHECK(cancel(AHIET_MASTERVOLUME) == AHIE_OK);
    CHECK(ctrl->ahiac_SetMasterVolume == 0x10000);
  }

  CHECK(AHI_SetEffect(&mask, ctrl) == AHIE_OK);
  mask.channels = 3;
  CHECK(AHI_SetEffect(&mask, ctrl) == AHIE_UNKNOWN);
  CHECK(cancel(AHIET_DSPMASK) == AHIE_OK);

  CHECK(AHI_SetEffect(&unknown, ctrl) == AHIS_UNKNOWN);
}

/* Channel 0 changes at a zero-crossing or after 32 samples. These sounds never
   cross zero, and their memory ends where they end. */

static APTR load(UWORD sound, ULONG type, ULONG length)
{
  struct AHISampleInfo info = { type, NULL, length };
  ULONG size = length * AHI_SampleFrameSize(type);

  info.ahisi_Address = memset(malloc(size), 1, size);
  CHECK(_AHI_LoadSound(sound, AHIST_SAMPLE, &info, ctrl, AHIBase) == AHIE_OK);
  return info.ahisi_Address;
}

static void set_sound(UWORD sound, ULONG flags)
{
  _AHI_SetSound(0, sound, 0, 0, ctrl, flags, AHIBase);
}

static void set_freq(ULONG freq, ULONG flags)
{
  _AHI_SetFreq(0, freq, ctrl, flags, AHIBase);
}

static void set_vol(Fixed volume, ULONG flags)
{
  _AHI_SetVol(0, volume, 0x8000, ctrl, flags, AHIBase);
}

static struct AHIChannelData *cd;

/* Sound 0 plays */
static void start(void)
{
  cd = ctrl->ahiac_ChannelDatas;
  set_freq(RATE, AHISF_IMM);
  set_vol(0x10000, AHISF_IMM);
  set_sound(0, AHISF_IMM);
  control(AHIC_Play, TRUE);
  play(1);
}

static int nothing_waits(void)
{
  return !cd->cd_VolDelayed && !cd->cd_FreqDelayed && !cd->cd_SoundDelayed;
}

/* Sound 1 waits, is stopped, starts again, ends and is freed. It must not come
   back with the next change. */
static void stop_waiting(void)
{
  APTR data[2];

  alloc(AHIA_AntiClickSamples, 32, TAG_IGNORE, 0);
  data[0] = load(0, AHIST_M16S, 5000);
  data[1] = load(1, AHIST_M16S, 5000);
  start();

  set_sound(1, AHISF_IMM);
  CHECK(cd->cd_SoundDelayed);
  set_sound(AHI_NOSOUND, AHISF_IMM);
  set_sound(1, AHISF_IMM);
  set_sound(0, AHISF_NONE);
  play(6);
  CHECK(cd->cd_DataStart == data[0]);
  _AHI_UnloadSound(1, ctrl, AHIBase);
  free(data[1]);

  set_vol(0x8000, AHISF_IMM);
  play(1);
  CHECK(cd->cd_DataStart == data[0]);
}

/* A sound starts at once while a lower frequency waits */
static void freq_waits(void)
{
  int i;

  for(i = 0; i < 2; i++)
  {
    alloc(AHIA_AntiClickSamples, 32, TAG_IGNORE, 0);
    load(0, AHIST_M16S, 600);
    load(1, AHIST_M16S, 600);
    start();

    set_freq(RATE / 4, AHISF_IMM);
    set_vol(0x8000, AHISF_IMM);
    CHECK(cd->cd_FreqDelayed && cd->cd_VolDelayed);
    if(i) set_sound(AHI_NOSOUND, AHISF_IMM);
    set_sound(1, i ? AHISF_IMM : AHISF_IMM | AHISF_NODELAY);
    CHECK(nothing_waits());
    play(3);
    CHECK(cd->cd_Add == (Fixed64) 0x4000 << 16);
  }

  set_freq(0, AHISF_IMM);
  set_sound(0, AHISF_IMM | AHISF_NODELAY);
  CHECK(!cd->cd_FreqOK);
}

/* The volume or the frequency changes at once while a sound of another type
   waits */
static void sound_waits(void)
{
  APTR data[2], routine;

  alloc(AHIA_AntiClickSamples, 32, TAG_IGNORE, 0);
  data[0] = load(0, AHIST_M8S, 5000);
  data[1] = load(1, AHIST_M16S, 5000);
  start();
  routine = cd->cd_AddRoutine;

  set_vol(0x4000, AHISF_IMM);
  set_sound(1, AHISF_IMM);
  set_vol(0x8000, AHISF_IMM | AHISF_NODELAY);
  CHECK(cd->cd_AddRoutine == routine && !cd->cd_VolDelayed);
  play(1);
  CHECK(cd->cd_DataStart == data[1] && cd->cd_AddRoutine != routine && nothing_waits());

  set_freq(RATE / 4, AHISF_IMM);
  set_sound(0, AHISF_IMM);
  set_freq(RATE / 2, AHISF_IMM | AHISF_NODELAY);
  CHECK(!cd->cd_FreqDelayed);
  play(1);
  CHECK(cd->cd_DataStart == data[0] && cd->cd_AddRoutine == routine && nothing_waits());
}

static ULONG attr(Tag arg, ULONG index, Tag tag, APTR result)
{
  return _AHI_GetAudioAttrsA(AHI_INVALID_ID, ctrl, TAGS(AHIDB_BufferLen, 16, arg, index,
                                                        tag, (ULONG) result, TAG_DONE), AHIBase);
}

/* What can't be found is not touched */
static void indexes(void)
{
  char  text[16] = "old";
  ULONG freq = 1;

  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  CHECK(attr(AHIDB_FrequencyArg, 3, AHIDB_Frequency, &freq) && freq == 1);
  CHECK(attr(AHIDB_FrequencyArg, ~0, AHIDB_Frequency, &freq) && freq == 1);
  CHECK(attr(AHIDB_FrequencyArg, 2, AHIDB_Frequency, &freq) && freq == 44100);
  CHECK(attr(AHIDB_IndexArg, 10000, AHIDB_Index, &freq) && freq == 1);
  CHECK(attr(AHIDB_IndexArg, 48000, AHIDB_Index, &freq) && freq == 2);
  CHECK(attr(AHIDB_OutputArg, 2, AHIDB_Output, text) && strcmp(text, "old") == 0);
  CHECK(attr(AHIDB_OutputArg, 1, AHIDB_Output, text) && strcmp(text, "Speaker") == 0);
  CHECK(attr(AHIDB_InputArg, 1, AHIDB_Input, text) && strcmp(text, "Speaker") == 0);
  CHECK(attr(AHIDB_InputArg, 0, AHIDB_Input, text) && strcmp(text, "Default") == 0);
}

/* The sound that follows continues from the last sample of this one */
static void last_sample(void)
{
  APTR  data;
  LONG *l;
  int   i;

  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  cd = ctrl->ahiac_ChannelDatas;
  data = load(0, AHIST_S16S, 100);
  for(i = 0; i < 200; i++) ((WORD *) data)[i] = i + 1;
  l = load(1, AHIST_L7_1, 100);
  for(i = 0; i < 800; i++) l[i] = (i + 1) << 16;
  set_freq(RATE, AHISF_IMM);
  control(AHIC_Play, TRUE);

  /* Frames 99 to 50 */
  _AHI_SetSound(0, 0, 99, -50, ctrl, AHISF_IMM, AHIBase);
  CHECK(cd->cd_Offset == ((Fixed64) 100 << 32) - 1 && cd->cd_Samples == 50);
  set_sound(AHI_NOSOUND, AHISF_NONE);
  play(1);
  CHECK(cd->cd_StartPointL == 101 && cd->cd_StartPointR == 102);

  set_sound(1, AHISF_IMM);
  set_sound(AHI_NOSOUND, AHISF_NONE);
  play(1);
  CHECK(cd->cd_StartPointL == 793 && cd->cd_StartPointR == 794);
  CHECK(cd->cd_StartPointRL == 795 && cd->cd_StartPointLFE == 800);

  /* But one that starts at once doesn't */
  set_sound(1, AHISF_IMM);
  CHECK(cd->cd_StartPointL == 0 && cd->cd_StartPointLFE == 0);

  alloc(AHIA_AntiClickSamples, 32, TAG_IGNORE, 0);
  load(0, AHIST_L7_1, 5000);
  load(1, AHIST_L7_1, 5000);
  start();
  for(i = 0; i < 16; i++) (&cd->cd_StartPointL)[i] = 1;
  set_sound(1, AHISF_IMM);
  play(1);
  CHECK(nothing_waits() && cd->cd_StartPointL == 0 && cd->cd_StartPointLFE == 0);
}

/* Halfway between the lowest and the highest sample is 0, in both directions */
static void far_apart(void)
{
  static ADDFUNC **const forward[] =
  {
    &AddLongMonoPtr, &AddLongStereoPtr, &AddLongsMonoPtr, &AddLongsStereoPtr,
    &Add71MonoPtr, &Add71StereoPtr, &AddLong71Ptr, &AddLongs71Ptr, &Add7171Ptr, NULL
  };
  static ADDFUNC **const backward[] =
  {
    &AddLongMonoBPtr, &AddLongStereoBPtr, &AddLongsMonoBPtr, &AddLongsStereoBPtr,
    &Add71MonoBPtr, &Add71StereoBPtr, &AddLong71BPtr, &AddLongs71BPtr, &Add7171BPtr, NULL
  };
  int i, j, b;

  for(b = 0; b < 2; b++)
  {
    for(i = 0; (b ? backward : forward)[i]; i++)
    {
      LONG    src[16 * 8], dst[16 * 8] = { 0 }, points[16] = { 0 };
      LONG   *end = dst;
      Fixed64 offset = b ? 0x900000000LL : 0;

      /* All the channels of a frame are the same, also if it has 1 or 2 */
      for(j = 0; j < 16 * 8; j++)
      {
        int frame = i < 2 || i == 6 ? j : i < 4 || i == 7 ? j / 2 : j / 8;
        src[j] = frame & 1 ? 0x7fffffff : 0x80000000;
      }

      (*(b ? backward : forward)[i])(8, 0x4000, 0x4000, &points[0], &points[2], src, (void **) &end,
                                     b ? 9 : 0, 0x40000000LL, &offset, FALSE);
      j = (end - dst) / 8;                                      /* of one output frame */
      CHECK(j == 1 || j == 2 || j == 8);
      CHECK(dst[4 * j] < -0x1fff0000 && abs(dst[6 * j]) < 4);
      CHECK(abs(dst[5 * j] - dst[4 * j] / 2) < 4);
    }
  }
}

/* Compares with 64 bit numbers */
static void wide_products(void)
{
  static const LONG samples[] =
      { 0, 1, -1, 3, -4, 0xffff, 0x10000, -0x10001, 0x12345678, -0x12345678, 0x7fffffff, 0x80000000 };
  static const LONG scales[] = { 0, 1, -1, 0x3fff, 0x4000, 0xb505, -0xb505, 0x10000, -0xffff };
  static const LONG fractions[] = { 0, 1, 0x3fff, 0x4000, 0x7fff, 0x8000 };
  int i, j;

  for(i = 0; i < 12; i++)
  {
    long long start = samples[i];

    for(j = 0; j < 9; j++)
      CHECK(llabs((start * scales[j] >> 16) - Scale(scales[j], start)) <= 4);

    for(j = 0; j < 12 * 6; j++)
    {
      long long diff = samples[j / 6] - start;

      CHECK(llabs(start + (diff * fractions[j % 6] >> 15) - Interpolate(start, samples[j / 6], fractions[j % 6])) <= 4);
    }
  }

  CHECK(abs(Scale(0x1ffff, 0x3fffffff) - 0x7fffbffd) <= 8);             /* almost 2.0 */
}

static void leave_mask(void)
{
  struct { ULONG effect; UWORD channels; UBYTE mask[4]; } mask =
      { AHIET_DSPMASK, 4, { AHIEDM_WET, AHIEDM_DRY, AHIEDM_WET, AHIEDM_DRY } };

  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  on_disable = TRUE;
  AHI_SetEffect(&mask, ctrl);
  cancel(AHIET_DSPMASK);
  AHIsub_Disable();
  CHECK(ctrl->ahiac_DryList == NULL);
}

static void record_too(void)
{
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  control(AHIC_Play, TRUE);
  CHECK(updates == 0);
  AHI_ControlAudio(ctrl, AHIA_PlayerFreq, 60, AHIC_Record, TRUE, TAG_DONE);
  CHECK(updates == 1);
}

/* A driver that adds its own effects to the first half of the buffer. Both
   halves have the master volume. */
static void wet_and_dry(void)
{
  struct { ULONG effect; UWORD channels; UBYTE mask[4]; } mask =
      { AHIET_DSPMASK, 4, { AHIEDM_WET, AHIEDM_DRY, AHIEDM_DRY, AHIEDM_DRY } };
  struct AHIEffMasterVolume volume = { AHIET_MASTERVOLUME, 0x8000 };
  LONG loud[2];
  int  i, n;

  driver |= AHISF_CANPOSTPROCESS;
  alloc(TAG_IGNORE, 0, TAG_IGNORE, 0);
  load(0, AHIST_M16S, 5000);
  AHI_SetEffect(&mask, ctrl);
  n = ctrl->ac.ahiac_BuffSamples * 2;

  for(i = 0; i < 2; i++)
  {
    _AHI_SetFreq(i, RATE, ctrl, AHISF_IMM, AHIBase);
    _AHI_SetVol(i, 0x10000, 0x8000, ctrl, AHISF_IMM, AHIBase);
    _AHI_SetSound(i, 0, 0, 0, ctrl, AHISF_IMM, AHIBase);
  }
  control(AHIC_Play, TRUE);
  play(1);
  loud[0] = buffer[n - 1];
  loud[1] = buffer[2 * n - 1];
  CHECK(loud[0] > 0x10000 && loud[0] == loud[1]);

  AHI_SetEffect(&volume, ctrl);
  play(1);
  CHECK(abs(buffer[n - 1] - loud[0] / 2) < 0x1000);
  CHECK(abs(buffer[2 * n - 1] - loud[1] / 2) < 0x1000);
}

/* Compares with 64 bit numbers. What doesn't fit ends less than one step below
   the limit, and 1.0 changes nothing. */
static void master_volume(void)
{
  static const struct { ULONG type; int channels; } types[] =
      { { AHIST_M16S, 1 }, { AHIST_S16S, 2 }, { AHIST_M32S, 1 }, { AHIST_S32S, 2 }, { AHIST_L7_1, 8 } };
  static const LONG volumes[] =
      { 0, 0x100, 0x8000, 0x10000, 0x18000, 0x10000 * 32, 0xB505 * 32, 0x10000 * 255 };
  static const LONG samples[] =
      { 1, 0, -1, 1023, 1024, -1024, -1025, 32767, -32768,          /* 32 voices: 1024 is full */
        0x03ffffff, 0x04000000, -0x04000000, 0x12345678, -0x12345678, 0x7fffffff, 0x80000000 };
  static struct AHIPrivAudioCtrl c;
  LONG l[17];
  WORD w[17];
  int  t, v, i;

  for(t = 0; t < 5; t++)
  {
    for(v = 0; v < 8; v++)
    {
      int       wide = types[t].type != AHIST_M16S && types[t].type != AHIST_S16S;
      long long max = wide ? 0x7fffffff : 0x7fff;
      LONG      step = (volumes[v] >> (wide ? 8 : 16)) + 1;

      for(i = 0; i < 17; i++) w[i] = l[i] = samples[i % 16];
      c.ac.ahiac_BuffSamples = 16 / types[t].channels;
      c.ac.ahiac_BuffType = types[t].type;
      c.ahiac_SetMasterVolume = volumes[v];
      DoMasterVolume(wide ? (void *) l : w, &c);

      for(i = 0; i < 17; i++)
      {
        LONG      in = wide ? samples[i % 16] : (WORD) samples[i % 16];
        LONG      out = wide ? l[i] : w[i];
        long long exact = wide ? (long long) (in >> 8) * (volumes[v] >> 8) : (long long) in * volumes[v] >> 16;

        if(volumes[v] == 0x10000 || i == 16) exact = in;
        if(exact > max ? out <= max - step : exact < -max - 1 ? out >= -max - 1 + step : out != exact)
        {
          printf("    type %x: %d * %x is %d\n", types[t].type, in, volumes[v], out);
          failed = 1;
        }
      }
    }
  }
}

static void long_name(void)
{
  char name[300] = "";

  driver_name = memset(name, 'x', sizeof(name) - 1);
  CHECK(alloc(TAG_IGNORE, 0, TAG_IGNORE, 0) == NULL);
  CHECK(live == 0);
}

const struct Test tests[] =
{
  { "AHI_AllocAudio() fails and cleans up",   no_memory },
  { "AHIA_PlayerFreq below the lowest",       player_freq },
  { "AHIA_PlayerFunc is taken away",          no_player },
  { "the latest AHIAudioCtrl",                latest },
  { "a driver that decides the buffer size",  no_timing },
  { "AHIET_DSPECHO replaces AHIET_DSPECHO",   echo_twice },
  { "AHIET_DSPECHO with full feedback",       full_feedback },
  { "errors of AHI_SetEffect()",              effect_errors },
  { "a sound is stopped while it waits",      stop_waiting },
  { "a sound starts before the frequency changes", freq_waits },
  { "the volume changes before a sound starts", sound_waits },
  { "AHI_GetAudioAttrs() with any index",     indexes },
  { "the next sound starts at the last sample", last_sample },
  { "32 bit samples far apart",               far_apart },
  { "32 bit samples without 64 bit products", wide_products },
  { "channels leave the DSP mask",            leave_mask },
  { "AHIC_Record after a change",             record_too },
  { "wet and dry data in two buffers",        wet_and_dry },
  { "the master volume",                      master_volume },
  { "a driver with a long name",              long_name },
  { NULL }
};
