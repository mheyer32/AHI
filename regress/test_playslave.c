/* The player process of device.audio. It writes to ahi.device until the driver
   stops it or ahi.device fails, and waits once for every request. */

#include <intuition/classusr.h>
#define AHI_Drivers_Common_library_h            /* it is for Amiga compilers */
#define DRIVER       "device"
#define KPrintF(...) 0
struct MsgPort   *CreateMsgPort(void);
struct IORequest *CreateIORequest(struct MsgPort *port, ULONG size);
BYTE  AllocSignal(LONG n);
BYTE  OpenDevice(const char *name, ULONG unit, struct IORequest *io, ULONG flags);
BYTE  WaitIO(struct IORequest *io);
ULONG Wait(ULONG mask);

#include "device-playslave.c"

static struct AHIAudioCtrlDrv *AudioCtrl;       /* for the macro dd */
static struct Library device;
static struct Hook mixer;
static int writes, waits, fails, mixes;

BYTE AllocSignal(LONG n)               { return 20; }
void FreeSignal(LONG n)                { }
void Forbid(void)                      { }
void Signal(struct Task *task, ULONG signals) { }

struct MsgPort *CreateMsgPort(void)
{
  static struct MsgPort port;

  port.mp_SigBit = 21;
  return &port;
}

void DeleteMsgPort(struct MsgPort *port) { }
struct IORequest *CreateIORequest(struct MsgPort *port, ULONG size) { return AllocVec(size, MEMF_CLEAR); }
void DeleteIORequest(struct IORequest *io) { FreeVec(io); }

/* The pre-timer function returns a BOOL: the upper half of d0 is anything */
int CallHookPkt(struct Hook *hook, Object *object, APTR message)
{
  mixes += hook == &mixer;
  return 0xa0000;
}

int  AHI_SampleFrameSize()             { return 4; }

BYTE OpenDevice(const char *name, ULONG unit, struct IORequest *io, ULONG flags)
{
  io->io_Device = (struct Device *) &device;
  return 0;
}

void CloseDevice(struct IORequest *io) { CHECK(writes == waits); }

void SendIO(struct IORequest *io)
{
  CHECK(io->io_Message.mn_Node.ln_Type != NT_MESSAGE);
  io->io_Message.mn_Node.ln_Type = NT_MESSAGE;
  writes++;
}

BYTE WaitIO(struct IORequest *io)
{
  CHECK(io->io_Message.mn_Node.ln_Type == NT_MESSAGE);
  io->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
  return ++waits == fails ? AHIE_UNKNOWN : 0;
}

void AbortIO(struct IORequest *io)     { CHECK(io->io_Message.mn_Node.ln_Type == NT_MESSAGE); }

/* A request has ended, or the driver stops the process */
ULONG Wait(ULONG mask)                 { return mask & 1 << (writes < 5 || fails ? 21 : 20); }

void setup(void)
{
  AudioCtrl = calloc(1, sizeof(struct AHIAudioCtrlDrv));
  AudioCtrl->ahiac_DriverData = calloc(1, sizeof(struct DeviceData));
  AudioCtrl->ahiac_MixerFunc = &mixer;
}

static void run(void)
{
  struct ExecBase exec;
  struct Task     task;

  task.tc_UserData = AudioCtrl;
  exec.ThisTask = &task;
  writes = waits = mixes = 0;
  Slave(&exec);
  CHECK(writes == waits && live == 0);
  CHECK(mixes == writes);
}

static void stopped(void)
{
  run();
  CHECK(writes == 5);
}

static void device_fails(void)
{
  for(fails = 1; fails < 4; fails++)
  {
    run();
    CHECK(writes == fails + 1);
  }
}

const struct Test tests[] =
{
  { "device: the process is stopped",   stopped },
  { "device: ahi.device fails",         device_fails },
  { NULL }
};
