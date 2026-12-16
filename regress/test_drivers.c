/* AHIsub_Start() and AHIsub_Stop() of filesave.audio, or with -DDEVICE of
   device.audio, and the process they start. */

#define AHI_Drivers_Common_library_h            /* it is for Amiga compilers */
#define PROCGW(q, t, n, f) static void n(void) { }
static const char LibName[] = "", LibIDString[] = "";
BYTE  AllocSignal(LONG n);
ULONG SetSignal(ULONG new, ULONG mask);
ULONG Wait(ULONG mask);
void  AHIsub_Stop(ULONG flags, struct AHIAudioCtrlDrv *ctrl);
struct Library *OpenLibrary(const char *name, ULONG version);
struct Process *CreateNewProc(struct TagItem *tags);
APTR  AllocAslRequest(ULONG type, struct TagItem *tags);
LONG  AslRequest(APTR r, APTR tags);
LONG  IoErr(void);

#ifdef DEVICE
#include "device-main.c"
#define NAME "device: "
#else
#include "filesave-main.c"
#define NAME "filesave: "
#endif

static struct AHIAudioCtrlDrv *AudioCtrl;       /* for the macro dd */
static struct DriverBase      *AHIsubBase;

/* Of playing or of recording */
static struct Process **task;
static BYTE            *signal_nr;
static ULONG            hello;                  /* the process to its master */

/*** The system ***************************************************************/

static struct Process process, master;
static ULONG pending;                           /* signals of the master */
static int   starting, running, killed, forbidden, numbers = 16;

BYTE AllocSignal(LONG n)               { return numbers++; }
void FreeSignal(LONG n)                { }
void Forbid(void)                      { forbidden++; }
void Permit(void)                      { forbidden--; }
struct Task *FindTask(APTR name)       { return (struct Task *) &master; }

ULONG SetSignal(ULONG new, ULONG mask)
{
  ULONG old = pending;

  pending = (pending & ~mask) | (new & mask);
  return old;
}

struct Process *CreateNewProc(struct TagItem *tags)
{
  starting = 1;
  return &process;
}

void Signal(struct Task *t, ULONG signals)
{
  CHECK(forbidden);                    /* or the process can be gone by now */
  CHECK(t == (struct Task *) &process);
  killed = 1;
}

static void quit(void)
{
  running = killed = 0;
  *task = NULL;
  *signal_nr = -1;
  pending |= hello;
}

/* The process runs while its master waits */
ULONG Wait(ULONG mask)
{
  CHECK(mask == hello);
  if(!(pending & mask) && starting)
  {
    starting = 0;
    running = 1;
    *signal_nr = 5;
    pending |= hello;
  }
  if(!(pending & mask) && killed) quit();
  if(!(pending & mask)) { CHECK(!"waits forever"); fflush(stdout); _exit(1); }
  pending &= ~mask;
  return mask;
}

void AHIsub_Stop(ULONG flags, struct AHIAudioCtrlDrv *ctrl) { _AHIsub_Stop(flags, ctrl, AHIsubBase); }

struct Library *OpenLibrary(const char *name, ULONG version) { static struct Library l; return &l; }
void ObtainSemaphore(APTR s)           { }
void ReleaseSemaphore(APTR s)          { }
APTR AllocAslRequest(ULONG type, struct TagItem *tags) { return AllocVec(1, 0); }
void FreeAslRequest(APTR r)            { FreeVec(r); }
LONG AslRequest(APTR r, APTR tags)     { return 1; }
LONG IoErr(void)                       { return 0; }
void Delay(LONG ticks)                 { }

void setup(void)
{
  AHIsubBase = calloc(1, 1000);
  AudioCtrl = calloc(1, sizeof(struct AHIAudioCtrlDrv));
  AudioCtrl->ahiac_MixFreq = 44100;
  AudioCtrl->ahiac_BuffSize = 1000;
  AudioCtrl->ahiac_MaxBuffSamples = 100;
  CHECK(!(_AHIsub_AllocAudio(TAGS(TAG_DONE), AudioCtrl, AHIsubBase) & AHISF_ERROR));
}

/*** Tests ********************************************************************/

/* A process that ended by itself has sent a signal that nobody waited for */
static void again(ULONG flag)
{
  CHECK(_AHIsub_Start(flag, AudioCtrl, AHIsubBase) == AHIE_OK);
  CHECK(running);
  quit();

  CHECK(_AHIsub_Start(flag, AudioCtrl, AHIsubBase) == AHIE_OK);
  CHECK(running);                      /* before Start() returns */
  _AHIsub_Stop(flag, AudioCtrl, AHIsubBase);
  CHECK(!running);                     /* before the buffers are free */
  CHECK(!forbidden);

  _AHIsub_FreeAudio(AudioCtrl, AHIsubBase);
  CHECK(live == 0);
}

static void play(void)
{
#ifdef DEVICE
  task = &dd->slavetask;
  signal_nr = &dd->slavesignal;
  hello = 1 << dd->mastersignal;
#else
  task = &dd->fs_SlaveTask;
  signal_nr = &dd->fs_SlaveSignal;
  hello = 1 << dd->fs_MasterSignal;
#endif
  again(AHISF_PLAY);
}

static void record(void)
{
#ifdef DEVICE
  CHECK(_AHIsub_Start(AHISF_RECORD, AudioCtrl, AHIsubBase) != AHIE_OK);
  CHECK(!_AHIsub_GetAttr(AHIDB_Record, 0, 0, NULL, NULL, AHIsubBase));
#else
  task = (struct Process **) &dd->fs_RecSlaveTask;
  signal_nr = &dd->fs_RecSlaveSignal;
  hello = 1 << dd->fs_RecMasterSignal;
  again(AHISF_RECORD);
#endif
}

const struct Test tests[] =
{
  { NAME "play after the process ended",  play },
  { NAME "record",                        record },
  { NULL }
};
