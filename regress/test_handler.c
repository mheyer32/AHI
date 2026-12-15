/* AUDIO: of the AHI-Handler. Its real main() gets packets like the ones DOS
   sends, until it ends. */

#include <setjmp.h>

struct Message   *_WBenchMsg;
LONG              Stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
struct RDArgs    *ReadArgs(STRPTR template, LONG *array, struct RDArgs *rda);
APTR              AllocDosObjectTags(ULONG type, ULONG tag);
struct MsgPort   *CreateMsgPort(void);
struct IORequest *CreateIORequest(struct MsgPort *port, ULONG size);
BYTE              OpenDevice(const char *name, ULONG unit, struct IORequest *io, ULONG flags);
BYTE              WaitIO(struct IORequest *io);
ULONG             AHI_SampleFrameSize(ULONG type);

static jmp_buf over;

#define main        handler_main
#define _exit(rc)   longjmp(over, 1)
#include "main.c"
#undef main
#undef _exit

/*** The system ***************************************************************/

static struct Process    process;
static struct DeviceNode node;
static struct FileHandle fh;
static struct DosPacket *packets[16];
static struct Message    messages[16];
static int               sent;          /* and answered */
static LONG              results[16];

static void give_up(void)
{
  fflush(stdout);
  _exit(1);
}

struct Task *FindTask(APTR name)       { return (struct Task *) &process; }
void Wait()                            { CHECK(!"waits forever"); give_up(); }

struct Message *GetMsg(struct MsgPort *port)
{
  struct DosPacket *p = packets[sent];

  if(!p) return NULL;
  if(p->dp_Type != ACTION_FINDINPUT) p->dp_Arg1 = fh.fh_Arg1;
  p->dp_Link = &messages[sent];
  p->dp_Link->mn_Node.ln_Name = (char *) p;
  return p->dp_Link;
}

void PutMsg(struct MsgPort *port, struct Message *msg)
{
  struct DosPacket *p = (struct DosPacket *) msg->mn_Node.ln_Name;

  if(p == packets[sent]) results[sent++] = p->dp_Res1;  /* else it is the startup packet */
}

/* NAME value NAME value */
struct RDArgs *ReadArgs(STRPTR template, LONG *array, struct RDArgs *rda)
{
  static const char *const names[] =
      { "B", "C", "F", "T", "V", "P", "PRI", "L", "S", "BUF", "UNIT" };
  static LONG numbers[11];
  static char type[16];
  char name[16], value[16], *s = rda->RDA_Source.CS_Buffer;
  int  i, n;

  for(; sscanf(s, " %15s %15s%n", name, value, &n) == 2; s += n)
  {
    for(i = 0; strcmp(names[i], name) != 0; i++);
    numbers[i] = atoi(value);
    array[i] = i == 3 ? (LONG) strcpy(type, value) : (LONG) &numbers[i];
  }
  return AllocVec(sizeof(struct RDArgs), 0);
}

APTR AllocDosObjectTags(ULONG type, ULONG tag) { return AllocVec(sizeof(struct RDArgs), 0); }
void FreeDosObject(ULONG type, APTR p) { FreeVec(p); }
void FreeArgs(APTR p)                  { FreeVec(p); }

struct MsgPort *CreateMsgPort(void)    { return AllocVec(sizeof(struct MsgPort), MEMF_CLEAR); }
void DeleteMsgPort(APTR p)             { FreeVec(p); }
struct IORequest *CreateIORequest(struct MsgPort *port, ULONG size) { return AllocVec(size, MEMF_CLEAR); }
void DeleteIORequest(APTR p)           { FreeVec(p); }

/*** The device. Its requests end at once. ************************************/

static struct Library device;
static int   requests, bad;             /* that one fails */
static ULONG played;                    /* bytes */

ULONG AHI_SampleFrameSize(ULONG type)
{
  return (type & 8 ? 4 : type & 1 ? 2 : 1) << (type >> 1 & 1);
}

BYTE OpenDevice(const char *name, ULONG unit, struct IORequest *io, ULONG flags)
{
  io->io_Device = (struct Device *) &device;
  return 0;
}

void CloseDevice()                     { }

static void check_request(struct IORequest *io)
{
  if(io && io->io_Device == (struct Device *) &device) return;
  CHECK(!"a request without a device");
  give_up();
}

void SendIO(struct IORequest *request)
{
  struct AHIRequest *io = (struct AHIRequest *) request;

  check_request(request);
  CHECK(io->ahir_Frequency != 0);
  CHECK(request->io_Message.mn_Node.ln_Type != NT_MESSAGE);     /* or it's still used */
  request->io_Message.mn_Node.ln_Type = NT_MESSAGE;
  if(++requests > 10000) { CHECK(!"requests forever"); give_up(); }

  io->ahir_Std.io_Error = requests == bad ? AHIE_HALFDUPLEX : 0;
  io->ahir_Std.io_Actual = io->ahir_Std.io_Length;
  io->ahir_Std.io_Actual -= io->ahir_Std.io_Actual % AHI_SampleFrameSize(io->ahir_Type);

  if(io->ahir_Std.io_Command == CMD_READ)
    memset(io->ahir_Std.io_Data, 1, io->ahir_Std.io_Actual);
  else
    played += io->ahir_Std.io_Actual;
}

/* The second time, exec would remove it from the port once more */
BYTE WaitIO(struct IORequest *io)
{
  check_request(io);
  CHECK(io->io_Message.mn_Node.ln_Type == NT_MESSAGE);
  io->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
  return io->io_Error;
}

void AbortIO(struct IORequest *io)     { check_request(io); }

/*** Tests ********************************************************************/

static char name[64] __attribute__((aligned(4)));       /* a BSTR */
static char sound[4096];

static void add(LONG type, LONG arg1, LONG arg2, LONG arg3)
{
  struct DosPacket *p = calloc(1, sizeof(struct DosPacket));
  int i;

  p->dp_Type = type;
  p->dp_Arg1 = arg1;
  p->dp_Arg2 = arg2;
  p->dp_Arg3 = arg3;
  for(i = 0; packets[i]; i++);
  packets[i] = p;
}

void setup(void) { }

/* Reads or writes the data in parts and closes; returns the last result */
static LONG copy(const char *s, LONG type, LONG size, int parts)
{
  static struct Message   start;
  static struct DosPacket first;
  int i;

  first.dp_Link = &start;
  first.dp_Arg3 = (ULONG) &node >> 2;
  start.mn_Node.ln_Name = (char *) &first;
  _WBenchMsg = &start;

  memset(packets, 0, sizeof(packets));
  memset(results, 0, sizeof(results));
  sent = 0;

  name[0] = strlen(s);
  strncpy(name + 1, s, name[0]);
  add(ACTION_FINDINPUT, (ULONG) &fh >> 2, 0, (ULONG) name >> 2);
  for(i = 0; i < parts; i++) add(type, 0, (LONG) sound + i * size, size);
  add(ACTION_END, 0, 0, 0);

  if(setjmp(over) == 0) handler_main();
  CHECK(packets[sent] == NULL || !results[0]);  /* a failed Open() is the only packet */
  return results[parts];
}

static void tiny_buffer(void)
{
  CHECK(copy("AUDIO:B/16/C/2/BUF/1", ACTION_WRITE, 400, 2) == 400);
  CHECK(played == 800);
  CHECK(copy("AUDIO:B/32/C/2/BUF/7", ACTION_READ, 400, 2) == 400);
  CHECK(live == 0);
}

static void no_frequency(void)
{
  CHECK(copy("AUDIO:F/0", ACTION_WRITE, 400, 1) == -1);
  CHECK(copy("AUDIO:T/AIFF/F/0", ACTION_READ, 400, 1) == -1);
  CHECK(requests == 0);
  CHECK(live == 0);
}

/* The slashes are translated in a copy */
static void slashes(void)
{
  strcpy(name + 7, "?a/b/c");                   /* after the BSTR */
  name[7] = 0;
  copy("AUDIO:", ACTION_WRITE, 400, 1);
  CHECK(strcmp(name + 8, "a/b/c") == 0);

  CHECK(copy("AUDIO:B/16/C/2", ACTION_WRITE, 400, 1) == 400);
  CHECK(strncmp(name + 1, "AUDIO:B/16/C/2", name[0]) == 0);
}

/* What is recorded is a correct file, and its size is returned when it is played */
static void check_file(const char *s, ULONG header, ULONG *form_size, ULONG *ssnd_size, ULONG *frames)
{
  ULONG size = header + 1000;

  memset(sound, 0, sizeof(sound));
  CHECK(copy(s, ACTION_READ, 500, 4) == 0);
  CHECK(results[1] == 500 && results[2] == 500 && results[3] == size - 1000);
  CHECK(sound[size - 1] == 1 && sound[size] == 0);
  CHECK(*form_size == size - 8);
  CHECK(*ssnd_size == 8 + 1000);
  CHECK((char *) ssnd_size + 4 + *ssnd_size == sound + size);
  CHECK(*frames == 1000 / 4);

  /* With 10 bytes that aren't sound at the end, in one part and in more */
  played = 0;
  CHECK(copy("AUDIO:", ACTION_WRITE, size + 10, 1) == size + 10);
  CHECK(played == 1000);
  CHECK(copy("AUDIO:", ACTION_WRITE, 500, 3) == 500);
  CHECK(played == 2000);

  CHECK(copy("AUDIO:L/400", ACTION_WRITE, size, 1) == header + 400);
  CHECK(copy("AUDIO:S/1/F/100", ACTION_WRITE, size, 1) == header + 400);
  CHECK(played == 2800);
}

static void files(void)
{
  struct AIFFHeader *aiff = (struct AIFFHeader *) sound;
  struct AIFCHeader *aifc = (struct AIFCHeader *) sound;

  check_file("AUDIO:T/AIFF/B/16/C/2/L/1000", sizeof(*aiff), &aiff->FORMsize, &aiff->SSNDsize,
             &aiff->COMMchunk.numSampleFrames);
  check_file("AUDIO:T/AIFC/B/16/C/2/L/1000", sizeof(*aifc), &aifc->FORMsize, &aifc->SSNDsize,
             &aifc->COMMchunk.numSampleFrames);

  /* Without an end */
  copy("AUDIO:T/AIFC/B/16/C/2", ACTION_READ, 500, 1);
  CHECK((LONG) aifc->FORMsize > 0 && (LONG) aifc->SSNDsize > 0);

  /* The first packet ends in the header */
  memset(sound, 0, sizeof(sound));
  aiff->FORMid = ID_FORM;
  aiff->AIFFid = ID_AIFF;
  ((ULONG *) sound)[sizeof(sound) / 4 - 3] = ID_COMM;
  CHECK(copy("AUDIO:", ACTION_WRITE, sizeof(sound), 1) == sizeof(sound));
}

/* Everything is missing once. The program tries again, then closes. */
static void no_memory(void)
{
  int i;

  for(i = 0; i < 28; i++)
  {
    left = i / 2;
    copy("AUDIO:B/16/C/2/BUF/64", i & 1 ? ACTION_WRITE : ACTION_READ, 100, 3);
    CHECK(live == 0);
  }
  CHECK(left >= 0);                             /* nothing was missing any more */
  CHECK(results[0] && results[3] == 100);

  /* No buffers, but the small blocks */
  left = -1;
  CHECK(copy("AUDIO:BUF/2000000000", ACTION_READ, 100, 3) == -1);
  CHECK(copy("AUDIO:BUF/2000000000", ACTION_WRITE, 100, 3) == -1);
  CHECK(live == 0);
}

/* The program tries again after the error, then closes */
static void request_fails(void)
{
  LONG type;
  int  errors, i;

  for(type = ACTION_READ; type; type = type == ACTION_READ ? ACTION_WRITE : 0)
  {
    for(bad = 1; bad < 4; bad++)
    {
      requests = errors = 0;
      copy("AUDIO:B/16/C/2/BUF/64", type, 100, 5);
      for(i = 1; i <= 5; i++) errors += results[i] == -1;
      CHECK(errors == 1);
      CHECK(live == 0);
    }
  }
}

const struct Test tests[] =
{
  { "AUDIO: with a tiny BUFFER",              tiny_buffer },
  { "AUDIO: with FREQUENCY 0",                no_frequency },
  { "the name in the packet stays",           slashes },
  { "AIFF and AIFC files",                    files },
  { "AUDIO: without memory",                  no_memory },
  { "AUDIO: when ahi.device fails",           request_fails },
  { NULL }
};
