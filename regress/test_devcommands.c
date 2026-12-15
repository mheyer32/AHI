/* CMD_FLUSH, CMD_RESET, AbortIO(), CMD_STOP/CMD_START and CMD_READ on one unit,
   OpenDevice() when something is missing, sounds that could stop the mixer, and
   more CMD_WRITEs than channels.

   The real device.c, devcommands.c, misc.c, devsupp.c, sound.c and mixer.c run
   on the host. Here are the stand-ins for exec, dos, iffparse, the rest of AHI
   and a driver, a unit process that runs when pump() is called, and the tests. */

#include <sanitizer/asan_interface.h>
#include <ucontext.h>

#include "ahi_def.h"
#include "device.h"
#include "devcommands.h"
#include "gateway.h"
#include "header.h"
#include "misc.h"
#include "mixer.h"
#include "sound.h"

#define FRAMES 8                /* size of the driver's record buffer */
#define PASS   3                /* frames that the mixer makes in one call */

struct Io
{
  struct AHIRequest r;          /* must be first */
  int               replies;
  int               nest;       /* Lock nesting when it was replied */
  WORD              buf[FRAMES * 4];
};

struct Hw                       /* what AHI_AllocAudio() returns */
{
  struct AHIPrivAudioCtrl a;
  struct AHIChannelData   cd[8];
  struct AHISoundData     sd[MAXSOUNDS];
  int   channels, recording;
  WORD *rec;
  char  eos[8], loaded[MAXSOUNDS];
};

static struct AHIBase base;
struct AHIBase      *AHIBase = &base;
const char           DevName[] = "ahi.device";
enum MixBackend_t    MixBackend = MB_NATIVE;

static int                plays, play_disabled, disabled;
static int                fail_alloc, fail_effect, forbidden, port_reads;
static char               order[64];    /* F: FreeAudio, R: read prefs, A: AllocAudio */
static struct Hw         *hw;           /* the only one; NULL: not allocated */
static struct AHIUnitPrefs prefs;
static struct AHIDevUnit *unit, *opened;
static struct Task        client, *me = &client;
static struct Process     process;
static struct List        replied;
static ULONG              signals;

/*** exec *********************************************************************/

BYTE AllocSignal(LONG n)               { return got() ? 16 + (live++ & 7) : -1; }
void FreeSignal(LONG n)                { if(n != -1) live--; }

struct Task *FindTask(APTR name)       { return me; }
int  SetTaskPri()                      { return 0; }
void Disable()                         { disabled++; }
void Enable()                          { disabled--; }
void Forbid()                          { forbidden = 1; }
void ObtainSemaphore()                 { }
void ReleaseSemaphore()                { }
void Signal(struct Task *t, ULONG s)   { signals |= s; }
ULONG SetSignal()                      { return 0; }
void Alert() { printf("    semaphore corrupt\n"); fflush(stdout); abort(); }

/* Nobody else runs: a semaphore would never come, other signals all come at
   once. DevProc() gets them twice, so that its loop runs and then ends. */
ULONG Wait(ULONG mask)
{
  static int calls;

  if(mask != SIGF_SINGLE) return calls++ & 1 ? mask : mask & ~SIGBREAKF_CTRL_F;
  printf("    blocked on the semaphore\n");
  fflush(stdout);
  abort();
}

void PutMsg(struct MsgPort *p, struct Message *m)
{
  m->mn_Node.ln_Type = NT_MESSAGE;
  AddTail(&p->mp_MsgList, &m->mn_Node);
}

/* Without the lock AbortIO() would miss a request that is on its way from the
   port to a list */
struct Message *GetMsg(struct MsgPort *p)
{
  if(opened && p == &opened->Unit.unit_MsgPort)
  {
    port_reads++;
    CHECK(opened->Lock.ss_NestCount > 0);
  }
  return (struct Message *) RemHead(&p->mp_MsgList);
}

struct MsgPort *CreateMsgPort(void)
{
  struct MsgPort *p = AllocVec(sizeof(struct MsgPort), MEMF_CLEAR);

  if(p) NewList(&p->mp_MsgList);
  return p;
}

void DeleteMsgPort(struct MsgPort *p) { FreeVec(p); }

struct Process *CreateNewProcTags()
{
  if(!got()) return NULL;
  NewList(&process.pr_MsgPort.mp_MsgList);
  return &process;
}

void m68k_DevProc(void) { DevProc(); }

/* When the client waits, its new process runs */
void WaitPort(struct MsgPort *p)
{
  if(me == &client)
  {
    me = &process.pr_Task;
    m68k_DevProc();
    me = &client;
    forbidden = 0;
    ASAN_UNPOISON_MEMORY_REGION(opened, sizeof(struct AHIDevUnit));
  }
  CHECK(p->mp_MsgList.lh_Head->ln_Succ);
}

/* DevProc() answers its startup message. If it has failed, the client may free
   the unit at once and the device may be unloaded when Forbid() ends. */
static void started(struct Message *m)
{
  opened = *(struct AHIDevUnit **) (m + 1);
  PutMsg(m->mn_ReplyPort, m);

  if(opened->Process)
  {
    CHECK(hw != NULL);
  }
  else
  {
    CHECK(forbidden);
    ASAN_POISON_MEMORY_REGION(opened, sizeof(struct AHIDevUnit));
  }
}

void ReplyMsg(struct Message *m)
{
  struct Io *q = (struct Io *) m;
  int i;

  if(m->mn_ReplyPort)
  {
    started(m);
    return;
  }

  /* The program may free it or send it again */
  CHECK(q->r.ahir_Std.io_Command != AHICMD_WRITTEN);
  for(i = 0; i < unit->Channels; i++)
  {
    struct Voice *v = &unit->Voices[i];
    CHECK(v->PlayingRequest != &q->r && v->NextRequest != &q->r && v->QueuedRequest != &q->r);
  }

  q->replies++;
  q->nest = unit->Lock.ss_NestCount;
  m->mn_Node.ln_Type = NT_REPLYMSG;
  AddTail(&replied, &m->mn_Node);
}

/*** dos and iffparse: ENV:Sys/ahi.prefs with one unit ************************/

static LONG  unit_size = sizeof(struct AHIUnitPrefs), global_size = -1;        /* of the chunks */
static ULONG old_mode;

static void note(char c) { order[strlen(order)] = c; }

int  Open()            { note('R'); return 1; }
void Close()           { }
void InitIFFasDOS()    { }
int  OpenIFF()         { return 0; }
void CloseIFF()        { }
void FreeIFF()         { }
int  PropChunk()       { return 0; }
int  CollectionChunk() { return 0; }
int  StopOnExit()      { return 0; }

/* The file takes some time. A program that allocates the music unit now must
   still get the old settings. */
int ParseIFF()
{
  CHECK(old_mode == 0 || (base.ahib_AudioMode == old_mode && base.ahib_Frequency == 22050));
  return IFFERR_EOC;
}

struct IFFHandle *AllocIFF(void)
{
  static struct IFFHandle iff;
  return &iff;
}

struct StoredProperty *FindProp(struct IFFHandle *iff, LONG type, LONG id)
{
  static struct StoredProperty global;

  if(id != ID_AHIG || global_size < 0) return NULL;
  global.sp_Size = global_size;
  global.sp_Data = memset(malloc(global_size), 1, global_size);
  return &global;
}

struct CollectionItem *FindCollection(struct IFFHandle *iff, LONG type, LONG id)
{
  static struct CollectionItem ci;

  ci.ci_Size = unit_size;
  ci.ci_Data = memcpy((char *) malloc(unit_size + 2) + 2, &prefs, unit_size);    /* malloc(0) is 1 byte */
  return &ci;
}

/*** AHI and the driver *******************************************************/

/* Every call must be for the hardware that is allocated now */
static void valid(APTR ctrl)
{
  if(ctrl == NULL || ctrl != hw)
  {
    printf("    AHI called with AudioCtrl %p, not %p\n", ctrl, hw);
    fflush(stdout);
    abort();
  }
}

struct AHIAudioCtrl *AHI_AllocAudioA(struct TagItem *t)
{
  static struct Library sublib;
  int i;

  note('A');
  CHECK(hw == NULL);
  if(fail_alloc || !got()) return NULL;

  hw = calloc(1, sizeof(struct Hw));
  hw->a.ahiac_SubLib         = &sublib;
  hw->a.ac.ahiac_Flags       = AHIACF_HIFI | AHIACF_VOL | AHIACF_PAN;
  hw->a.ac.ahiac_MixFreq     = 44100;
  hw->a.ac.ahiac_BuffType    = AHIST_S32S;
  hw->a.ac.ahiac_BuffSamples = PASS;
  hw->a.ahiac_BuffSizeNow    = PASS * 8;
  hw->a.ahiac_MasterVolume   = 0x10000;
  hw->a.ahiac_Channels2      = 1;
  hw->a.ahiac_ChannelDatas   = hw->a.ahiac_WetList = hw->cd;
  hw->a.ahiac_SoundDatas     = hw->sd;

  for(; t->ti_Tag != TAG_DONE; t++)
  {
    if(t->ti_Tag == AHIA_Channels)  hw->channels = t->ti_Data;
    if(t->ti_Tag == AHIA_SoundFunc) hw->a.ac.ahiac_SoundFunc = (struct Hook *) t->ti_Data;
    if(t->ti_Tag == AHIA_AudioID)   CHECK(t->ti_Data == prefs.ahiup_AudioMode);
    if(t->ti_Tag == AHIA_MixFreq)   CHECK(t->ti_Data == prefs.ahiup_Frequency);
  }

  for(i = 0; i < hw->channels; i++)
  {
    hw->cd[i].cd_ChannelNo = i;
    if(i > 0) hw->cd[i - 1].cd_Succ = &hw->cd[i];
  }
  return (struct AHIAudioCtrl *) hw;
}

void AHI_FreeAudio(APTR ctrl)
{
  int i;

  valid(ctrl);
  note('F');
  for(i = 0; i < MAXSOUNDS; i++) CHECK(!hw->loaded[i]);
  free(hw->rec);
  free(hw);
  hw = NULL;
}

void AHI_GetAudioAttrsA(ULONG id, APTR ctrl, struct TagItem *t)
{
  valid(ctrl);
  for(; t->ti_Tag != TAG_DONE; t++) *(ULONG *) t->ti_Data = TRUE;
}

/* A driver allocates its record buffer when recording starts and frees it
   when it stops, as paula.audio does. */
ULONG AHI_ControlAudioA(APTR ctrl, struct TagItem *t)
{
  valid(ctrl);
  for(; t->ti_Tag != TAG_DONE; t++)
  {
    if(t->ti_Tag == AHIC_MixFreq_Query) *(ULONG *) t->ti_Data = 44100;
    if(t->ti_Tag == AHIC_Record)
    {
      hw->recording = t->ti_Data;
      free(hw->rec);
      hw->rec = hw->recording ? malloc(FRAMES * 4) : NULL;
    }
  }
  return AHIE_OK;
}

ULONG AHI_SetEffect(ULONG *effect, APTR ctrl)
{
  valid(ctrl);
  return *effect == AHIET_CHANNELINFO && (fail_effect || !got());
}

ULONG AHI_LoadSound(UWORD sound, ULONG type, APTR info, APTR ctrl)
{
  valid(ctrl);
  hw->loaded[sound] = 1;
  return _AHI_LoadSound(sound, type, info, ctrl, AHIBase);
}

void AHI_UnloadSound(UWORD sound, APTR ctrl)
{
  valid(ctrl);
  hw->loaded[sound] = 0;
  _AHI_UnloadSound(sound, ctrl, AHIBase);
}

/* AHISF_IMM makes the mixer call SoundFunc(); mix() needs to know */
void AHI_SetSound(UWORD ch, UWORD sound, ULONG offset, LONG len, APTR ctrl, ULONG flags)
{
  valid(ctrl);
  CHECK(sound == AHI_NOSOUND || hw->loaded[sound]);
  if(flags & AHISF_IMM) hw->eos[ch] = 1;
  _AHI_SetSound(ch, sound, offset, len, ctrl, flags, AHIBase);
}

void AHI_PlayA(APTR ctrl, struct TagItem *tags)
{
  struct TagItem *t;

  valid(ctrl);
  for(t = tags; t->ti_Tag != TAG_DONE; t++)
  {
    if(t->ti_Tag == AHIP_Sound)
    {
      plays++;
      play_disabled = disabled;
    }
  }
  _AHI_PlayA(ctrl, tags, AHIBase);
}

void AHI_SetFreq(UWORD ch, ULONG freq, APTR ctrl, ULONG flags)
{
  valid(ctrl);
  _AHI_SetFreq(ch, freq, ctrl, flags, AHIBase);
}

void AHI_SetVol(UWORD ch, Fixed vol, sposition pan, APTR ctrl, ULONG flags)
{
  valid(ctrl);
  _AHI_SetVol(ch, vol, pan, ctrl, flags, AHIBase);
}

void CallHookPkt(struct Hook *h, APTR object, APTR message)
{
  ((void (*)(struct Hook *, APTR, APTR)) h->h_SubEntry)(h, object, message);
}

/* The driver leaves the mixing to AHI */
ULONG AHIsub_SetVol()          { return AHIS_UNKNOWN; }
ULONG AHIsub_SetFreq()         { return AHIS_UNKNOWN; }
ULONG AHIsub_SetSound()        { return AHIS_UNKNOWN; }
ULONG AHIsub_LoadSound()       { return AHIS_UNKNOWN; }
ULONG AHIsub_UnloadSound()     { return AHIS_UNKNOWN; }
void AHIsub_Disable(APTR ctrl) { valid(ctrl); disabled++; }
void AHIsub_Enable(APTR ctrl)  { valid(ctrl); disabled--; }

ULONG AHI_SampleFrameSize(ULONG type) { return _AHI_SampleFrameSize(type, AHIBase); }
ULONG AHI_BestAudioIDA(struct TagItem *t) { return AHI_INVALID_ID; }
void  KPrintFArgs(UBYTE *fmt, ULONG *args) { }
ULONG AHI_NextAudioID()   { return 0; }
ULONG AHI_LoadModeFile()  { return AHIE_OK; }
int   EasyRequestArgs()   { return 0; }
ULONG HookEntry()         { return 0; }
BPTR  _DevExpunge(struct AHIBase *device) { return 0; }

/*** The unit, its process and the interrupts *********************************/

#include "device.c"             /* included for its static hook functions */

/* InitUnit() and the start of DevProc() without the process */
void setup(void)
{
  int i;

  prefs.ahiup_AudioMode = 0x20002;
  prefs.ahiup_Frequency = 27429;
  prefs.ahiup_Channels  = 2;
  NewList(&replied);

  unit = AllocVec(sizeof(struct AHIDevUnit), MEMF_CLEAR);
  NewList(&unit->Unit.unit_MsgPort.mp_MsgList);
  AHIInitSemaphore(&unit->Lock);
  NewList((struct List *) &unit->ReadList);
  NewList((struct List *) &unit->PlayingList);
  NewList((struct List *) &unit->SilentList);
  NewList((struct List *) &unit->WaitingList);
  NewList((struct List *) &unit->RequestQueue);
  ReadConfig(unit, AHIBase);
  unit->Voices = AllocVec(unit->Channels * sizeof(struct Voice), MEMF_CLEAR);
  for(i = 0; i < unit->Channels; i++) unit->Voices[i].QueuedOffset = FREE;
  unit->ChannelInfoStruct = AllocVec(
      sizeof(struct AHIEffChannelInfo) + unit->Channels * sizeof(ULONG), MEMF_CLEAR);
  unit->PlayerHook.h_Data = unit->RecordHook.h_Data = unit->SoundHook.h_Data = unit;
  unit->SoundHook.h_SubEntry = (HOOKFUNC) SoundFunc;
  unit->Master = &process;
  unit->RecordSignal = 1;
  unit->SampleSignal = 2;
  unit->Unit.unit_OpenCnt = 1;
  CHECK(AllocHardware(unit, AHIBase));

  live = 0;
  memset(order, 0, sizeof(order));
}

/* The loop of DevProc() until there is nothing to do */
static void pump(void)
{
  struct AHIRequest *ioreq;
  ULONG s;

  me = &process.pr_Task;
  do
  {
    s = __sync_lock_test_and_set(&signals, 0);  /* one instruction, for trap() */

    if(s & (1 << unit->SampleSignal)) RethinkPlayers(unit, AHIBase);

    AHIObtainSemaphore(&unit->Lock);
    while((ioreq = (struct AHIRequest *) GetMsg(&unit->Unit.unit_MsgPort)))
      PerformIO(ioreq, AHIBase);
    AHIReleaseSemaphore(&unit->Lock);

    if(s & (1 << unit->RecordSignal))
    {
      unit->ValidRecord = TRUE;
      FeedReaders(unit, AHIBase);
    }
  } while(signals);
  me = &client;

  CHECK(unit->Lock.ss_NestCount == 0);
  CHECK(disabled == 0);
}

static LONG out[8][PASS * 2];

/* The real mixer, called by the driver */
static void play(int passes)
{
  int i;

  for(i = 0; i < passes; i++)
  {
    Mix(NULL, &hw->a, out[i]);
    pump();
  }
}

/* A stand-in for the mixer, for tests that say when a sound ends: SoundFunc()
   for every channel that was set or has ended */
static void mix(void)
{
  struct AHISoundMessage msg;

  for(msg.ahism_Channel = 0; msg.ahism_Channel < hw->channels; msg.ahism_Channel++)
  {
    if(hw->eos[msg.ahism_Channel])
    {
      hw->eos[msg.ahism_Channel] = 0;
      SoundFunc(&unit->SoundHook, (struct AHIAudioCtrl *) hw, &msg);
    }
  }
}

static void sound_ends(int ch)
{
  hw->eos[ch] = 1;
  mix();
  pump();
}

/* The driver's record interrupt */
static void record(void)
{
  struct AHIRecordMessage msg = { AHIST_S16S, hw->rec, FRAMES };
  int i;

  CHECK(hw->recording);
  for(i = 0; i < FRAMES * 2; i++) hw->rec[i] = i + 1;
  RecordFunc(&unit->RecordHook, (struct AHIAudioCtrl *) hw, &msg);
}

/*** Requests *****************************************************************/

/* SendIO() */
static struct Io *send(UWORD command, int frames, struct Io *link)
{
  struct Io *q = calloc(1, sizeof(struct Io));

  q->r.ahir_Std.io_Unit    = &unit->Unit;
  q->r.ahir_Std.io_Command = command;
  q->r.ahir_Std.io_Data    = q->buf;
  q->r.ahir_Std.io_Length  = frames * 4;
  q->r.ahir_Type           = AHIST_S16S;
  q->r.ahir_Frequency      = 44100;
  q->r.ahir_Volume         = 0x10000;
  q->r.ahir_Position       = 0x8000;
  q->r.ahir_Link           = (struct AHIRequest *) link;
  q->r.ahir_Private[1]     = (ULONG) q;

  _DevBeginIO(&q->r, AHIBase);
  return q;
}

/* DoIO() */
static struct Io *run(UWORD command, int frames)
{
  struct Io *q = send(command, frames, NULL);
  pump();
  return q;
}

static int done(struct Io *q, int error)
{
  if(q->replies == 1 && q->r.ahir_Std.io_Error == error) return 1;
  printf("    %d replies, error %d (not %d)\n", q->replies, q->r.ahir_Std.io_Error, error);
  return 0;
}

static int empty(void)
{
  return !unit->ReadList.mlh_Head->mln_Succ    && !unit->PlayingList.mlh_Head->mln_Succ
      && !unit->SilentList.mlh_Head->mln_Succ  && !unit->WaitingList.mlh_Head->mln_Succ
      && !unit->RequestQueue.mlh_Head->mln_Succ;
}

/* a and b play, c has no free channel, d follows a, r records, e is held back
   by CMD_STOP and follows b */
static struct Io *a, *b, *c, *d, *e, *r;

static void populate(void)
{
  a = send(CMD_WRITE, 4, NULL);
  b = send(CMD_WRITE, 4, NULL);
  c = send(CMD_WRITE, 4, NULL);
  d = send(CMD_WRITE, 4, a);
  r = send(CMD_READ, 4, NULL);
  pump();
  mix();
  pump();
  run(CMD_STOP, 0);
  e = send(CMD_WRITE, 4, b);
  pump();

  CHECK(plays == 2);
  CHECK(!a->replies && !b->replies && !c->replies && !d->replies && !e->replies && !r->replies);
}

static void check_aborted(void)
{
  struct Io *all[] = { a, b, c, d, e, r };
  int i;

  for(i = 0; i < 6; i++)
  {
    CHECK(done(all[i], IOERR_ABORTED));
    CHECK(all[i]->nest >= 2);           /* FlushUnit() and _DevAbortIO() */
  }
  CHECK(empty());
  CHECK(live == 0);
}

/* A new write gets a channel and is played to its end */
static void check_plays(void)
{
  int old = plays;
  struct Io *w = run(CMD_WRITE, 4);

  CHECK(plays == old + 1);
  mix();
  sound_ends(0);
  CHECK(done(w, AHIE_OK));
  CHECK(w->r.ahir_Std.io_Actual == 16);
}

/*** Tests ********************************************************************/

static void flush_empty(void)
{
  struct Io *f = send(CMD_FLUSH, 0, NULL);

  CHECK(done(f, AHIE_OK));
  CHECK(f->r.ahir_Std.io_Actual == 0);
}

static void flush_busy(void)
{
  struct Io *f;

  populate();
  f = send(CMD_FLUSH, 0, NULL);

  CHECK(done(f, AHIE_OK));
  CHECK(f->r.ahir_Std.io_Actual == 5);  /* d goes with a */
  check_aborted();
  CHECK(unit->Lock.ss_NestCount == 0);

  mix();
  pump();
  CHECK(done(run(CMD_START, 0), AHIE_OK));
  check_plays();
}

static void abort_held_write(void)
{
  struct Io *w, *held;

  w = run(CMD_WRITE, 4);
  mix();
  run(CMD_STOP, 0);
  held = send(CMD_WRITE, 4, w);
  pump();

  _DevAbortIO(&held->r, AHIBase);
  CHECK(done(held, IOERR_ABORTED));
  CHECK(held->r.ahir_Std.io_Actual == 0);
  CHECK(w->replies == 0);

  CHECK(done(run(CMD_START, 0), AHIE_OK));
  CHECK(plays == 1);
  sound_ends(0);
  CHECK(done(w, AHIE_OK));
}

static void reset_busy(void)
{
  struct Io *q;
  int i;

  populate();
  prefs.ahiup_AudioMode = 0x1a0000;
  prefs.ahiup_Frequency = 48000;
  prefs.ahiup_Channels  = 8;

  /* The record interrupt comes while CMD_RESET waits at the port */
  q = send(CMD_RESET, 0, NULL);
  record();
  pump();

  CHECK(done(q, AHIE_OK));
  check_aborted();
  CHECK(strcmp(order, "FRA") == 0);
  CHECK(unit->Channels == 2 && hw->channels == 2);
  for(i = 0; i < 2; i++)
  {
    CHECK(unit->Voices[i].PlayingRequest == NULL);
    CHECK(unit->Voices[i].NextRequest == NULL);
    CHECK(unit->Voices[i].QueuedRequest == NULL);
    CHECK(unit->Voices[i].QueuedOffset == FREE);
  }

  CHECK(done(run(CMD_START, 0), AHIE_OK));
  check_plays();

  q = run(CMD_READ, 4);                 /* must not read the old buffer */
  CHECK(q->replies == 0);
  record();
  pump();
  CHECK(done(q, AHIE_OK));
}

static void reset_fails(void)
{
  struct Io *w, *w2, *f;

  populate();
  fail_alloc = 1;
  CHECK(done(run(CMD_RESET, 0), AHIE_UNKNOWN));
  check_aborted();
  CHECK(hw == NULL && unit->AudioCtrl == NULL);

  /* Every command gets its reply without the hardware */
  CHECK(done(run(CMD_START, 0), AHIE_OK));
  CHECK(done(run(CMD_WRITE, 4), AHIE_UNKNOWN));
  CHECK(done(run(CMD_READ, 4), AHIE_UNKNOWN));
  run(CMD_STOP, 0);
  w = run(CMD_WRITE, 4);
  _DevAbortIO(&w->r, AHIBase);
  CHECK(done(w, IOERR_ABORTED));
  w = run(CMD_WRITE, 4);
  f = send(CMD_FLUSH, 0, NULL);
  CHECK(done(f, AHIE_OK) && f->r.ahir_Std.io_Actual == 1);
  CHECK(done(w, IOERR_ABORTED));
  w = run(CMD_WRITE, 4);
  CHECK(done(run(CMD_START, 0), AHIE_OK));
  CHECK(done(w, AHIE_UNKNOWN));
  unit->RecordOffDelay = 1;
  signals = 1 << unit->RecordSignal;
  pump();

  /* Allocated, but without the channel info effect */
  fail_alloc = 0;
  fail_effect = 1;
  CHECK(done(run(CMD_WRITE, 4), AHIE_UNKNOWN));
  CHECK(hw == NULL && unit->AudioCtrl == NULL);

  /* It is back: CMD_START plays both writes with the driver disabled */
  fail_effect = 0;
  run(CMD_STOP, 0);
  w = send(CMD_WRITE, 4, NULL);
  w2 = send(CMD_WRITE, 4, NULL);
  pump();
  CHECK(done(run(CMD_START, 0), AHIE_OK));
  CHECK(plays == 4 && play_disabled == 2);
  mix();
  sound_ends(0);
  sound_ends(1);
  CHECK(done(w, AHIE_OK) && done(w2, AHIE_OK));

  /* CMD_READ gets it back, too */
  fail_alloc = 1;
  CHECK(done(run(CMD_RESET, 0), AHIE_UNKNOWN));
  fail_alloc = 0;
  r = run(CMD_READ, 4);
  record();
  pump();
  CHECK(done(r, AHIE_OK));
  CHECK(live == 0);
}

static void read_after_pause(void)
{
  struct Io *q = run(CMD_READ, 12);    /* one and a half buffer */

  record(); pump();
  CHECK(q->replies == 0);
  record(); pump();
  CHECK(done(q, AHIE_OK));
  record(); pump();
  CHECK(!unit->IsRecording);            /* the driver has freed its buffer */

  q = run(CMD_READ, 4);
  CHECK(q->replies == 0);
  record(); pump();
  CHECK(done(q, AHIE_OK));
}

static void two_readers(void)
{
  static const WORD samples[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  struct Io *q1 = run(CMD_READ, 4);
  struct Io *q2 = run(CMD_READ, 4);

  record();
  pump();
  CHECK(done(q1, AHIE_OK) && done(q2, AHIE_OK));
  CHECK(q1->r.ahir_Std.io_Actual == 16 && q2->r.ahir_Std.io_Actual == 16);
  CHECK(memcmp(q1->buf, samples, 16) == 0 && memcmp(q2->buf, samples, 16) == 0);

  q1 = send(CMD_READ, 4, NULL);         /* a place behind the buffer */
  q1->r.ahir_Std.io_Offset = FRAMES * 4 + 4;
  pump();
  CHECK(done(q1, AHIE_OK));
  CHECK(memcmp(q1->buf, samples, 16) == 0);
}

static void short_read(void)
{
  struct Io *q = run(CMD_READ, 4);

  record(); pump();
  CHECK(done(q, AHIE_OK));
  CHECK(unit->IsRecording);
  record(); pump();
  CHECK(!unit->IsRecording && !hw->recording);
}

/* CMD_WRITE or CMD_READ with a wrong sample type or frequency */
static struct Io *send_bad(UWORD command, ULONG type, ULONG freq)
{
  struct Io *q = send(command, 4, NULL);

  q->r.ahir_Type = type;
  q->r.ahir_Frequency = freq;
  pump();
  return q;
}

static void bad_type(void)
{
  static const ULONG types[] = { 5, AHIST_M8U, AHIST_BW | AHIST_S16S, AHIST_NOTYPE };
  struct Io *q;
  int i;

  for(i = 0; i < 4; i++)
  {
    q = send_bad(CMD_WRITE, types[i], 44100);
    CHECK(done(q, AHIE_BADSAMPLETYPE));
    CHECK(q->r.ahir_Std.io_Actual == 0);
  }
  CHECK(empty() && live == 0 && plays == 0);

  CHECK(done(send_bad(CMD_READ, 5, 44100), AHIE_BADSAMPLETYPE));
  CHECK(!unit->IsRecording);

  /* While another one records */
  r = run(CMD_READ, 12);
  record(); pump();
  CHECK(done(send_bad(CMD_READ, 5, 44100), AHIE_BADSAMPLETYPE));
  q = send_bad(CMD_READ, AHIST_M8U, 44100);     /* it has a size */
  record(); pump();
  CHECK(done(q, AHIE_BADSAMPLETYPE));
  CHECK(done(r, AHIE_OK));

  q = send_bad(CMD_READ, AHIST_S16S, ~0);
  record(); pump();
  CHECK(done(q, AHIE_OK));
}

/* Each of the 11 things that a unit needs is missing once */
static void open_fails(void)
{
  struct AHIRequest q;
  int i;

  FreeHardware(unit, AHIBase);
  memset(&q, 0, sizeof(q));
  q.ahir_Std.io_Message.mn_Length = sizeof(q);

  for(i = 0; i < 11; i++)
  {
    left = i;
    CHECK(_DevOpen(&q, 0, 0, AHIBase) == IOERR_OPENFAIL);
    CHECK(live == 0 && hw == NULL);
    CHECK(base.ahib_DevUnits[0] == NULL && base.ahib_Library.lib_OpenCnt == 0);
  }

  left = 11;
  CHECK(_DevOpen(&q, 0, 0, AHIBase) == 0);
  CHECK(port_reads == 1);
  CHECK(base.ahib_DevUnits[0] != NULL && base.ahib_Library.lib_OpenCnt == 1);
  left = -1;
  _DevClose(&q, AHIBase);
  CHECK(live == 0 && hw == NULL);
  CHECK(base.ahib_DevUnits[0] == NULL && base.ahib_Library.lib_OpenCnt == 0);
}

/* Channel 0 as a program with the low-level API uses it */
static void start(int sound, int frames, ULONG freq)
{
  struct AHISampleInfo si = { AHIST_S16S, malloc(frames * 4), frames };

  memset(si.ahisi_Address, 1, frames * 4);
  AHI_LoadSound(sound, AHIST_SAMPLE, &si, hw);
  AHI_SetFreq(0, freq, hw, AHISF_IMM);
  AHI_SetVol(0, 0x10000, 0x8000, hw, AHISF_IMM);
  AHI_SetSound(0, sound, 0, 0, hw, AHISF_IMM);
}

static int hook_calls;

static void set_again(struct Hook *h, APTR ctrl, struct AHISoundMessage *m)
{
  hook_calls++;
  AHI_SetSound(m->ahism_Channel, 0, 0, 0, ctrl, AHISF_NONE);
}

static void empty_loop(void)
{
  static const LONG silence[8][PASS * 2];
  struct Hook hook;

  hook.h_SubEntry = (HOOKFUNC) set_again;

  hw->a.ac.ahiac_SoundFunc = NULL;      /* it loops on its own */
  start(0, 0, 44100);
  play(4);
  CHECK(memcmp(out, silence, sizeof(out)) == 0);

  hw->a.ac.ahiac_SoundFunc = &hook;     /* it is set again every time */
  play(4);
  CHECK(memcmp(out, silence, sizeof(out)) == 0);
  CHECK(hook_calls == 8);               /* two in every pass */

  hw->a.ac.ahiac_SoundFunc = NULL;      /* and the next sound is heard */
  start(1, 4, 44100);
  play(1);
  CHECK(out[0][PASS * 2 - 1] != 0);
}

static void start_again(struct Hook *h, APTR ctrl, struct AHISoundMessage *m)
{
  hook_calls++;
  AHI_SetSound(m->ahism_Channel, 0, 0, 0, ctrl, AHISF_IMM);
  AHI_SetSound(m->ahism_Channel, (ULONG) h->h_Data, 0, 0, ctrl, AHISF_NONE);
}

/* SoundFunc() starts an empty sound at once, with nothing and with a sound after it */
static void empty_start(void)
{
  static const UWORD after[] = { AHI_NOSOUND, 1 };
  struct Hook hook;
  int i;

  hook.h_SubEntry = (HOOKFUNC) start_again;
  hw->a.ac.ahiac_SoundFunc = &hook;
  start(1, 4, 44100);
  start(0, 0, 44100);
  for(i = 0; i < 2; i++)
  {
    hook.h_Data = (APTR) (ULONG) after[i];
    hook_calls = 0;
    play(4);
    CHECK(hook_calls <= 12);
  }
}

/* The sounds last 2^32 and 40000 * 2^16 output samples; with 96000 Hz one
   step is less than the smallest fraction, 1/65536 */
static void very_slow(void)
{
  static const struct { ULONG mixfreq; int frames; } cases[] =
  {
    { 44100, 65536 }, { 44100, 40000 }, { 96000, 65536 }
  };
  int i;

  hw->a.ac.ahiac_SoundFunc = NULL;
  for(i = 0; i < 3; i++)
  {
    hw->a.ac.ahiac_MixFreq = cases[i].mixfreq;
    start(0, cases[i].frames, 1);
    play(1);
    CHECK(hw->cd[0].cd_Offset > 0);
  }
}

/* No, one and two empty writes between two others, each linked to the last */
static void empty_write(void)
{
  LONG plain[8][PASS * 2];
  struct Io *q[4];
  int n, i;

  for(n = 0; n < 3; n++)
  {
    for(i = 0; i < n + 2; i++)
    {
      q[i] = send(CMD_WRITE, i == 0 || i == n + 1 ? 4 : 0, i ? q[i - 1] : NULL);
      memset(q[i]->buf, i == 0 ? 1 : 2, sizeof(q[i]->buf));
    }
    pump();
    play(8);

    for(i = 0; i < n + 2; i++)
    {
      CHECK(done(q[i], AHIE_OK));
      CHECK(q[i]->r.ahir_Std.io_Actual == (i == 0 || i == n + 1 ? 16 : 0));
      CHECK(RemHead(&replied) == &q[i]->r.ahir_Std.io_Message.mn_Node);
    }

    if(n == 0) memcpy(plain, out, sizeof(out));
    if(n == 1) CHECK(memcmp(plain, out, sizeof(out)) == 0);     /* no gap */
  }

  q[0] = run(CMD_WRITE, 0);
  play(2);
  CHECK(done(q[0], AHIE_OK));
  CHECK(empty() && live == 0);
}

/* A player with two buffers: when the first write is back, it links the next
   one to the last of one, two and three empty writes */
static void link_to_empty(void)
{
  struct Io *q[5];
  int n, i;

  for(n = 1; n <= 3; n++)
  {
    for(i = 0; i <= n; i++) q[i] = send(CMD_WRITE, i ? 0 : 4, i ? q[i - 1] : NULL);
    pump();
    for(i = 0; i < 8 && !q[0]->replies; i++) play(1);
    q[n + 1] = send(CMD_WRITE, 4, q[n]);
    pump();
    play(8);
    for(i = 0; i < n + 2; i++) CHECK(done(q[i], AHIE_OK));
  }
  CHECK(empty() && live == 0);
}

/* Two writes that take both channels */
static void busy(void)
{
  a = run(CMD_WRITE, 4);
  b = run(CMD_WRITE, 4);
  mix();
  pump();
}

/* The driver calls PlayerFunc() 50 times a second */
static void tick(void)
{
  PlayerFunc(&unit->PlayerHook, (struct AHIAudioCtrl *) hw, NULL);
}

static int ticks(struct Io *q)
{
  int n;

  for(n = 0; !q->replies && n < 999; n++)
  {
    tick();
    pump();
  }
  return n;
}

static struct Io *write_at(ULONG freq, int frames, struct Io *link)
{
  struct Io *q = send(CMD_WRITE, frames, link);

  q->r.ahir_Frequency = freq;
  pump();
  return q;
}

static void no_channel(void)
{
  static const struct { ULONG freq; int frames, ticks; } cases[] =
  {
    { 44100, 44100, 50 }, { 8363, 8363, 50 }, { 49, 49, 50 },
    { 44100, 1, 1 }, { 44100, 0, 1 }
  };
  struct Io *q[100];
  int i;

  busy();
  for(i = 0; i < 5; i++)
  {
    q[0] = write_at(cases[i].freq, cases[i].frames, NULL);
    CHECK(ticks(q[0]) == cases[i].ticks);
    CHECK(done(q[0], AHIE_OK));
    CHECK(q[0]->r.ahir_Std.io_Actual == cases[i].frames * 4);
  }

  /* Linked writes of half a tick take half a tick each */
  NewList(&replied);
  for(i = 0; i < 100; i++) q[i] = write_at(44100, 441, i ? q[i - 1] : NULL);
  CHECK(ticks(q[99]) == 50);
  for(i = 0; i < 100; i++)
  {
    CHECK(done(q[i], AHIE_OK));
    CHECK(RemHead(&replied) == &q[i]->r.ahir_Std.io_Message.mn_Node);
  }

  /* Half a tick and a whole one */
  q[0] = write_at(44100, 441, NULL);
  q[1] = write_at(22050, 441, q[0]);
  CHECK(ticks(q[1]) == 2);

  /* Two ticks before the unit process runs */
  q[0] = write_at(44100, 441, NULL);
  q[1] = write_at(44100, 882, q[0]);
  q[2] = write_at(44100, 882, q[1]);
  tick();
  tick();
  pump();
  CHECK(done(q[0], AHIE_OK) && done(q[1], AHIE_OK));
  CHECK(ticks(q[2]) == 1);
  CHECK(plays == 2);
}

static void link_to_ended(void)
{
  struct Io *other, *q;
  ULONG ended;

  /* The sound ends while the unit process handles requests, and another write
     takes the channel */
  busy();
  hw->eos[0] = 1;
  mix();
  ended = signals;
  signals = 0;
  other = send(CMD_WRITE, 4, NULL);
  q = send(CMD_WRITE, 4, a);
  pump();
  signals = ended;
  pump();
  CHECK(done(a, AHIE_OK));
  CHECK(plays == 3);

  mix();
  sound_ends(0);
  CHECK(done(other, AHIE_OK));
  CHECK(plays == 4);

  mix();
  sound_ends(0);
  CHECK(done(q, AHIE_OK));
}

static void take_channel(void)
{
  struct Io *q;
  struct AHIRequest *req;
  Fixed volume;

  base.ahib_ScaleMode = AHI_SCALE_DYNAMIC_SAFE;
  busy();
  c = send(CMD_WRITE, 4, b);
  q = send(CMD_WRITE, 4, NULL);
  req = &q->r;
  a->r.ahir_Private[1] = b->r.ahir_Private[1] = req->ahir_Private[1] = 1;
  req->ahir_Std.io_Message.mn_Node.ln_Pri = 1;
  req->ahir_Volume = 0x8000;
  pump();

  CHECK(plays == 3);                    /* a, b, and q instead of b */
  CHECK(GetExtras(req)->VolumeScale == 0x8000);

  _DevAbortIO(&c->r, AHIBase);          /* it has nothing to do with q */
  CHECK(done(c, IOERR_ABORTED));

  volume = hw->cd[1].cd_VolumeLeft;
  sound_ends(0);
  CHECK(plays == 4);                    /* b is back at once, on channel 0 */
  CHECK(hw->cd[1].cd_VolumeLeft == volume);

  sound_ends(1);
  CHECK(done(q, AHIE_OK));
}

/* As in link_to_ended(), but now two writes are more important than b, which
   has ended: the second one must not take the channel of the first one */
static void keep_channel(void)
{
  struct Io *q[2];
  ULONG ended;
  int i;

  busy();
  a->r.ahir_Std.io_Message.mn_Node.ln_Pri = 1;
  hw->eos[1] = 1;
  mix();
  ended = signals;
  signals = 0;
  for(i = 0; i < 2; i++)
  {
    q[i] = send(CMD_WRITE, 4, NULL);
    q[i]->r.ahir_Std.io_Message.mn_Node.ln_Pri = 1;
  }
  pump();
  signals = ended;
  pump();
  CHECK(done(b, AHIE_OK));
  CHECK(plays == 3);

  for(i = 0; i < 2; i++)
  {
    mix();
    sound_ends(1);
    CHECK(done(q[i], AHIE_OK));
  }
}

/* A command that ahi.device doesn't have, in a copy of a write that is being played */
static void unknown_command(void)
{
  struct Io *w = run(CMD_WRITE, 4), copy = *w;

  copy.r.ahir_Std.io_Command = CMD_CLEAR;
  _DevBeginIO(&copy.r, AHIBase);
  CHECK(done(&copy, IOERR_NOCMD));
  CHECK(live == 1);                     /* what belongs to w is still there */
  mix();
  sound_ends(0);
  CHECK(done(w, AHIE_OK));
}

/* The unit process hasn't seen them yet */
static void at_port(void)
{
  static const UWORD commands[] = { CMD_WRITE, CMD_READ, CMD_START, CMD_RESET };
  struct Io *q[4], *w;
  int i;

  for(i = 0; i < 4; i++)
  {
    q[i] = send(commands[i], 4, NULL);
    q[i]->r.ahir_Private[0] = 1;        /* left over from somewhere */
    q[i]->r.ahir_Std.io_Actual = 99;
  }
  w = send(CMD_WRITE, 4, q[0]);

  for(i = 0; i < 4; i++)
  {
    CHECK(_DevAbortIO(&q[i]->r, AHIBase) == 0);
    CHECK(done(q[i], IOERR_ABORTED));
    CHECK(q[i]->r.ahir_Std.io_Actual == 0);
  }

  pump();
  CHECK(!unit->IsRecording && order[0] == 0);
  mix();
  sound_ends(0);
  CHECK(done(w, AHIE_OK));
  CHECK(plays == 1);

  run(CMD_STOP, 0);
  q[0] = send(CMD_WRITE, 4, NULL);
  q[2] = send(CMD_START, 0, NULL);
  q[1] = send(CMD_READ, 4, NULL);
  w = send(CMD_FLUSH, 0, NULL);
  CHECK(done(w, AHIE_OK) && w->r.ahir_Std.io_Actual == 2);
  CHECK(done(q[0], IOERR_ABORTED) && done(q[1], IOERR_ABORTED));
  pump();
  CHECK(done(q[2], AHIE_OK));           /* or CMD_STOP would last for ever */

  w = send(CMD_RESET, 0, NULL);         /* not the write that is sent after it */
  check_plays();
  CHECK(done(w, AHIE_OK));
}

/* Linked writes of 4 frames; one is aborted before that call of the mixer. The
   first `left' of them must be played. */
static void chain(int writes, int abort, int pass, int left)
{
  struct Io *q[3];
  int i;

  for(i = 0; i < writes; i++)
  {
    q[i] = send(CMD_WRITE, 4, i ? q[i - 1] : NULL);
    memset(q[i]->buf, i + 1, sizeof(q[i]->buf));
  }
  pump();

  for(i = 0; i < 8; i++)
  {
    if(i == pass) _DevAbortIO(&q[abort]->r, AHIBase);
    Mix(NULL, &hw->a, out[i]);
    pump();
  }

  for(i = 0; i < writes; i++) CHECK(done(q[i], i < left ? AHIE_OK : IOERR_ABORTED));
  CHECK(empty() && live == 0);
  CHECK(unit->Voices[0].QueuedOffset == FREE);
}

static void abort_linked(void)
{
  static const LONG silence[8][PASS * 2];
  LONG alone[8][PASS * 2];
  int left, pass;

  for(left = 1; left < 3; left++)
  {
    chain(left, 0, -1, left);
    memcpy(alone, out, sizeof(out));

    for(pass = 0; pass <= left; pass++)
    {
      chain(3, left, pass, left);
      CHECK(memcmp(alone, out, sizeof(out)) == 0);
    }
  }

  /* The first one takes the others along */
  for(pass = 0; pass < 2; pass++)
  {
    chain(3, 0, pass, 0);
    CHECK(memcmp(out[pass], silence, (8 - pass) * sizeof(out[0])) == 0);
  }

  /* Another write can take the place of the aborted one */
  for(pass = 0; pass < 2; pass++)
  {
    a = run(CMD_WRITE, 4);
    play(pass);
    b = send(CMD_WRITE, 4, a);
    pump();
    _DevAbortIO(&b->r, AHIBase);
    c = send(CMD_WRITE, 4, a);
    pump();
    play(8);
    CHECK(done(a, AHIE_OK) && done(b, IOERR_ABORTED) && done(c, AHIE_OK));
  }
}

/* The driver's interrupt between any two instructions: the CPU traps after each
   one, and after so many of them it comes */
static int steps;

static void trap(int sig, siginfo_t *info, void *context)
{
  if(disabled || steps-- > 0) return;
  ((ucontext_t *) context)->uc_mcontext.gregs[REG_EFL] &= ~0x100;       /* no more */
  tick();
  Mix(NULL, &hw->a, out[0]);
}

static struct Io *abort_this;

static void step(void)
{
  __asm__("pushfl; orl $0x100,(%%esp); popfl" ::: "cc", "memory");
  if(abort_this) _DevAbortIO(&abort_this->r, AHIBase);
  pump();
  __asm__("pushfl; andl $~0x100,(%%esp); popfl" ::: "cc", "memory");
}

/* So many writes, each linked to the last, then so many calls of the mixer, then
   one more write that the unit process gets with the interrupt: linked to the
   last one or, with a higher priority, to take the channel of the others, alone or
   with another one linked to it. Or one of them is aborted. */
enum { LINK = -1, TAKE_ALONE = -2, TAKE = -3 };

static void race(int writes, int passes, int what)
{
  struct sigaction action = { .sa_sigaction = trap, .sa_flags = SA_SIGINFO };
  struct Io *q[8], *other;
  int i, n;

  sigaction(SIGTRAP, &action, NULL);
  alarm(60);

  for(n = 0, steps = -1; steps < 0; n++)
  {
    other = what < LINK ? send(CMD_WRITE, 8, NULL) : NULL;
    for(i = 0; i < writes; i++) q[i] = send(CMD_WRITE, 4, i ? q[i - 1] : NULL);
    pump();
    play(passes);

    abort_this = what >= 0 ? q[what] : NULL;
    if(what < 0)
    {
      q[i] = send(CMD_WRITE, 4, what == LINK ? q[i - 1] : NULL);
      if(what < LINK) q[i]->r.ahir_Std.io_Message.mn_Node.ln_Pri = 1;
      i++;
      if(what == TAKE)
      {
        q[i] = send(CMD_WRITE, 4, q[i - 1]);
        i++;
      }
    }

    steps = n;
    step();
    play(8);
    play(8);

    while(i-- > 0) CHECK(q[i]->replies == 1 && (what >= 0 || done(q[i], AHIE_OK)));
    CHECK(!other || done(other, AHIE_OK));
    CHECK(empty() && live == 0);
    CHECK(unit->Voices[0].QueuedOffset == FREE && unit->Voices[1].QueuedOffset == FREE);
    if(failed)
    {
      printf("    %d writes, %d passes, %d: after %d instructions\n", writes, passes, what, n);
      return;
    }
  }
  CHECK(n > 100);                       /* or it didn't trap */
}

static void interrupted_link(void)
{
  int writes, passes;

  for(writes = 1; writes < 4; writes++)
  {
    for(passes = 0; passes < 3 && !failed; passes++) race(writes, passes, LINK);
  }
}

static void interrupted_take(void)
{
  int passes;

  for(passes = 0; passes < 3 && !failed; passes++) race(2, passes, TAKE_ALONE);
  for(passes = 0; passes < 3 && !failed; passes++) race(2, passes, TAKE);
}

static void interrupted_abort(void)
{
  int i, passes;

  for(i = 0; i < 3; i++)
  {
    for(passes = 0; passes < 3 && !failed; passes++) race(3, passes, i);
  }
}

/* A linked write starts with its own volume and position */
static void check_volume(struct Io *q, Fixed scale)
{
  Fixed v = q->r.ahir_Volume * (long long) scale >> 16;

  CHECK(hw->cd[0].cd_VolumeLeft  == (v >> 1) * ((0x10000 - q->r.ahir_Position) >> 1) >> 14);
  CHECK(hw->cd[0].cd_VolumeRight == (v >> 1) * (q->r.ahir_Position >> 1) >> 14);
}

static void linked_volume(void)
{
  static const int modes[] = { AHI_SCALE_FIXED_0_DB, AHI_SCALE_DYNAMIC_SAFE };
  struct Io *q[5];
  int i, j, seen;

  for(i = 0; i < 2; i++)
  {
    base.ahib_ScaleMode = modes[i];
    q[0] = send(CMD_WRITE, 4, NULL);
    q[1] = send(CMD_WRITE, 4, q[0]);
    q[2] = send(CMD_WRITE, 8, q[1]);
    q[3] = send(CMD_WRITE, 8, NULL);
    q[4] = send(CMD_WRITE, 4, NULL);    /* no channel */
    q[1]->r.ahir_Volume   = 0x8000;
    q[1]->r.ahir_Position = 0x4000;
    q[2]->r.ahir_Volume   = 0xc000;
    q[2]->r.ahir_Position = 0x10000;
    for(j = 0; j < 5; j++) q[j]->r.ahir_Private[1] = 1;         /* from one program */
    pump();

    _DevAbortIO(&q[4]->r, AHIBase);     /* sets the volumes again */

    for(j = seen = 0; j < 8; j++)
    {
      struct AHIRequest *last = unit->Voices[0].PlayingRequest;

      Mix(NULL, &hw->a, out[j]);
      if(last && last != unit->Voices[0].PlayingRequest && unit->Voices[0].PlayingRequest)
      {
        check_volume(q[++seen], i ? 0x8000 : 0x10000);
      }
      pump();
    }
    CHECK(seen == 2);
    for(j = 0; j < 4; j++) CHECK(done(q[j], AHIE_OK));
  }

  /* When the other one has ended, the next linked write is louder again */
  q[0] = send(CMD_WRITE, 4, NULL);
  q[1] = send(CMD_WRITE, 8, q[0]);
  q[2] = send(CMD_WRITE, 1, NULL);
  for(j = 0; j < 3; j++) q[j]->r.ahir_Private[1] = 1;
  pump();
  play(1);
  check_volume(q[0], 0x8000);
  play(1);
  check_volume(q[1], 0x10000);
  play(8);

  /* Three start before the unit process wakes up */
  for(j = 0; j < 4; j++) q[j] = send(CMD_WRITE, j == 1 || j == 2 ? 1 : 4, j ? q[j - 1] : NULL);
  q[4] = send(CMD_WRITE, 8, NULL);
  q[3]->r.ahir_Volume = 0xc000;
  for(j = 0; j < 5; j++) q[j]->r.ahir_Private[1] = 1;
  pump();
  Mix(NULL, &hw->a, out[0]);
  check_volume(q[0], 0x8000);
  Mix(NULL, &hw->a, out[0]);
  Mix(NULL, &hw->a, out[0]);
  check_volume(q[3], 0x8000);
  pump();
  play(8);

  /* Linked to one that plays already; then the volumes are set again, or not */
  for(i = 0; i < 2; i++)
  {
    for(j = 0; j < 2; j++) q[j] = send(CMD_WRITE, 8, NULL);
    for(j = 0; j < 2; j++) q[j]->r.ahir_Private[1] = 1;
    pump();
    play(1);
    q[2] = send(CMD_WRITE, 8, q[0]);
    q[3] = send(CMD_WRITE, 4, NULL);    /* no channel */
    q[2]->r.ahir_Volume   = 0xc000;
    q[2]->r.ahir_Position = 0x10000;
    for(j = 2; j < 4; j++) q[j]->r.ahir_Private[1] = 1;
    pump();
    if(i) _DevAbortIO(&q[3]->r, AHIBase);
    check_volume(q[0], 0x8000);
    Mix(NULL, &hw->a, out[0]);
    Mix(NULL, &hw->a, out[0]);
    check_volume(q[2], 0x8000);
    pump();
    play(8);
  }
}

/* A request that was opened for the low-level API */
static void no_unit(void)
{
  static const UWORD commands[] = { CMD_WRITE, CMD_READ, CMD_STOP, CMD_FLUSH, CMD_RESET };
  struct Io *q;
  int i;

  for(i = 0; i < 5; i++)
  {
    q = calloc(1, sizeof(struct Io));
    q->r.ahir_Std.io_Command = commands[i];
    _DevBeginIO(&q->r, AHIBase);
    CHECK(done(q, IOERR_NOCMD));

    q->r.ahir_Std.io_Message.mn_Node.ln_Type = NT_MESSAGE;
    CHECK(_DevAbortIO(&q->r, AHIBase) == IOERR_NOCMD);

    q->r.ahir_Std.io_Flags = IOF_QUICK;
    q->r.ahir_Std.io_Error = 0;
    _DevBeginIO(&q->r, AHIBase);
    CHECK(done(q, IOERR_NOCMD));        /* still one reply */
  }
}

/* ENV:Sys/ahi.prefs for the music unit */
static void read_prefs(void)
{
  base.ahib_AudioMode = old_mode = 0x1a0000;
  base.ahib_Frequency = 22050;
  prefs.ahiup_Unit = AHI_NO_UNIT;
  prefs.ahiup_OutputVolume = 0x8000;
  ReadConfig(NULL, AHIBase);
  CHECK(base.ahib_AudioMode == 0x20002 && base.ahib_Frequency == 27429);
  CHECK(base.ahib_OutputVolume == 0x8000 && base.ahib_InputGain == 0);
  old_mode = 0;

  /* Chunks that end too early */
  unit_size = offsetof(struct AHIUnitPrefs, ahiup_InputGain);
  global_size = 1;
  ReadConfig(NULL, AHIBase);
  CHECK(base.ahib_AudioMode == 0x20002 && base.ahib_Frequency == 27429);
  CHECK(base.ahib_OutputVolume == 0x10000 && base.ahib_InputGain == 0x10000);
  CHECK(base.ahib_DebugLevel == 0);

  unit_size = 0;
  global_size = 2;
  ReadConfig(NULL, AHIBase);
  CHECK(base.ahib_AudioMode == AHI_INVALID_ID && base.ahib_Frequency == 10000);
  CHECK(base.ahib_DebugLevel == 1);

  /* A unit that isn't in the file */
  unit_size = sizeof(struct AHIUnitPrefs);
  ReadConfig(unit, AHIBase);
  CHECK(unit->AudioMode == AHI_INVALID_ID && unit->Channels == 4 && unit->Output == ~0);
}

const struct Test tests[] =
{
#ifdef RACE
  { "an interrupt while a write is linked",   interrupted_link },
  { "an interrupt while a channel is taken",  interrupted_take },
  { "an interrupt during AbortIO()",          interrupted_abort },
  { NULL },
#endif
  { "CMD_FLUSH on an idle unit",              flush_empty },
  { "CMD_FLUSH on a busy unit",               flush_busy },
  { "AbortIO() of a write held by CMD_STOP",  abort_held_write },
  { "CMD_RESET on a busy unit, new prefs",    reset_busy },
  { "CMD_RESET without getting hardware",     reset_fails },
  { "CMD_READ after recording has stopped",   read_after_pause },
  { "two CMD_READs from one buffer",          two_readers },
  { "recording stops after a short CMD_READ", short_read },
  { "unknown sample types",                   bad_type },
  { "OpenDevice() fails and cleans up",       open_fails },
  { "a sound of length 0 in a loop",          empty_loop },
  { "SoundFunc() starts a sound of length 0", empty_start },
  { "a sound played at 1 Hz",                 very_slow },
  { "CMD_WRITE of length 0",                  empty_write },
  { "CMD_WRITE linked to one of length 0",    link_to_empty },
  { "writes without a channel",               no_channel },
  { "CMD_WRITE linked to a sound that has just ended", link_to_ended },
  { "a write takes the channel of another",   take_channel },
  { "a write that has ended has no channel",  keep_channel },
  { "an unknown command in a copy of a write", unknown_command },
  { "AbortIO() and CMD_FLUSH at the port",    at_port },
  { "AbortIO() of linked writes",             abort_linked },
  { "the volume of linked writes",            linked_volume },
  { "AHI_NO_UNIT has no commands",            no_unit },
  { "ahi.prefs for the music unit",           read_prefs },
  { NULL }
};
