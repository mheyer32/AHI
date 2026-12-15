/* The player process of filesave.audio writes sounds to a disk that may be too
   small. What the header says must be in the file. */

#define AHI_Drivers_Common_library_h            /* it is for Amiga compilers */
#define Req(...) (requesters++)
static int requesters;
BPTR  Open(const char *name, LONG mode);
LONG  Seek(BPTR file, LONG pos, LONG mode);
LONG  Write(BPTR file, const void *data, LONG length);
LONG  FPutC(BPTR file, LONG c);
BPTR  Lock(const char *name, LONG mode);
BPTR  CurrentDir(BPTR lock);
BYTE  AllocSignal(LONG n);
ULONG SetSignal(ULONG new, ULONG mask);
ULONG CallHookPkt(struct Hook *hook, APTR object, APTR buffer);

#include "filesave-playslave.c"

/*** The disk *****************************************************************/

static struct { char name[16]; LONG pos, size; int byte; } files[3];    /* 0 is no file */
static char  contents[3][1 << 20];
static LONG  room;
static int   opened, is_pipe, refused, forbidden;

BPTR Open(const char *name, LONG mode)
{
  strcpy(files[++opened].name, name);
  files[opened].byte = -1;
  return opened;
}

LONG Seek(BPTR file, LONG pos, LONG mode)
{
  LONG old = files[file].pos;

  if(is_pipe) return -1;
  files[file].pos = pos + (mode == OFFSET_END ? files[file].size : mode == OFFSET_CURRENT ? old : 0);
  return old;
}

/* What fits is written, but the result is -1 then */
LONG Write(BPTR file, const void *data, LONG length)
{
  LONG more = files[file].pos + length - files[file].size;
  LONG lost = more > room ? more - room : 0;

  CHECK(!forbidden);                   /* it waits for the disk */
  if(more > 0)
  {
    files[file].size += more - lost;
    room -= more - lost;
  }
  memcpy(contents[file] + files[file].pos, data, length - lost);
  files[file].pos += length - lost;
  refused += lost > 0;
  return lost ? -1 : length;
}

LONG FPutC(BPTR file, LONG c)          { return files[file].byte = c; }

void Close(BPTR file)                  /* flushes FPutC() */
{
  char c = files[file].byte;

  if(files[file].byte >= 0) Write(file, &c, 1);
}

BPTR Lock(const char *name, LONG mode) { return 1; }
BPTR CurrentDir(BPTR lock)             { return 1; }
void UnLock(BPTR lock)                 { }

/*** The system and the mixer *************************************************/

static struct AHIAudioCtrlDrv *ctrl;
static struct FilesaveData     data;
static int passes;                     /* until the driver stops the process */
static int mixed;                      /* samples */
static int block;                      /* sample frames */

BYTE  AllocSignal(LONG n)              { return 20; }
void  FreeSignal(LONG n)               { }
void  Signal(struct Task *task, ULONG signals) { }
void  Forbid(void)                     { forbidden++; }
ULONG SetSignal(ULONG new, ULONG mask) { return passes-- > 0 ? 0 : 1 << 20; }

/* Now the program can run, and sets AHIA_PlayerFreq */
void Permit(void)
{
  forbidden--;
  ctrl->ahiac_BuffSamples = 1;
}

/* The samples are 1, 2, 3 ..., in the bits that the file gets */
ULONG CallHookPkt(struct Hook *hook, APTR object, APTR buffer)
{
  int i, n = block * (ctrl->ahiac_Flags & AHIACF_STEREO ? 2 : 1);
  int shift = data.fs_Format == FORMAT_8SVX ? 8 : 0;

  CHECK(forbidden);                    /* AHIsub_Disable() is nothing but Forbid() */
  ctrl->ahiac_BuffSamples = block;
  if(buffer)
  {
    for(i = 0; i < n; i++) ((WORD *) buffer)[i] = ++mixed << shift;
  }
  return 0;
}

void setup(void)
{
  ctrl = calloc(1, sizeof(struct AHIAudioCtrlDrv));
  ctrl->ahiac_DriverData = &data;
}

/*** Tests ********************************************************************/

static void run(int format, int stereo, int frequency, int samples, int times, LONG space)
{
  static struct ExecBase      exec;
  static struct Task          task;
  static struct FileRequester req = { .fr_File = "file", .fr_Drawer = "" };

  opened = requesters = mixed = refused = forbidden = 0;
  memset(files, 0, sizeof(files));
  memset(contents, 0, sizeof(contents));
  passes = times;
  room = space;

  ctrl->ahiac_MixFreq = frequency;
  block = samples;
  ctrl->ahiac_Flags = stereo ? AHIACF_STEREO : 0;
  data.fs_Format = format;
  data.fs_FileReq = &req;
  data.fs_SaveBufferSize = SAVEBUFFERSIZE;
  data.fs_MixBuffer = calloc(2 * samples, sizeof(WORD));
  data.fs_SaveBuffer = calloc(SAVEBUFFERSIZE, sizeof(WORD));
  data.fs_SaveBuffer2 = calloc(SAVEBUFFERSIZE, sizeof(WORD));

  task.tc_UserData = ctrl;
  exec.ThisTask = &task;
  PlaySlave(&exec);
  CHECK(forbidden == 1);               /* until the process is gone */
}

/* Compares the header with the contents and returns the sample frames */
static int check(int file)
{
  char *c = contents[file];
  int   stereo = ctrl->ahiac_Flags & AHIACF_STEREO ? 2 : 1;
  int   width = 2, first = file, step = 1, header, bytes, frames, form = -1, i;

  switch(data.fs_Format)
  {
    case FORMAT_8SVX:
      header = sizeof(struct EIGHTSVXheader);
      bytes = ((struct EIGHTSVXheader *) c)->BODYsize;
      frames = ((struct EIGHTSVXheader *) c)->VHDRchunk.oneShotHiSamples;
      form = ((struct EIGHTSVXheader *) c)->FORMsize;
      width = 1;
      break;

    case FORMAT_AIFF:
      header = sizeof(struct AIFFheader);
      bytes = ((struct AIFFheader *) c)->SSNDsize - sizeof(SampledSoundHeader);
      frames = ((struct AIFFheader *) c)->COMMchunk.numSampleFrames;
      form = ((struct AIFFheader *) c)->FORMsize;
      break;

    case FORMAT_AIFC:
      header = sizeof(struct AIFCheader);
      bytes = ((struct AIFCheader *) c)->SSNDsize - sizeof(SampledSoundHeader);
      frames = ((struct AIFCheader *) c)->COMMchunk.numSampleFrames;
      form = ((struct AIFCheader *) c)->FORMsize;
      break;

    case FORMAT_S16:
      header = sizeof(struct STUDIO16FILE);
      frames = ((struct STUDIO16FILE *) c)->S16F_SAMPLES0;
      step = stereo;
      stereo = 1;                      /* in each file */
      bytes = 2 * frames;
      break;

    case FORMAT_WAVE:
      header = sizeof(struct WAVEheader);
      bytes = htole_long(((struct WAVEheader *) c)->DATAsize);
      form = htole_long(((struct WAVEheader *) c)->FORMsize);
      frames = bytes / 2 / stereo;
      break;
  }

  CHECK(bytes == frames * width * stereo);
  CHECK(header + bytes + (bytes & 1) <= files[file].size);
  if(form >= 0) CHECK(form == header - 8 + bytes + (bytes & 1));

  for(i = 0; i < bytes / width; i++)
  {
    WORD is = width == 1 ? c[header + i] : ((WORD *) (c + header))[i];
    WORD should = first + i * step;

    if(data.fs_Format == FORMAT_WAVE) is = htole_short(is);
    if(width == 1) should = (BYTE) should;
    if(is != should)
    {
      printf("    format %d: sample %d is %d, not %d\n", data.fs_Format, i, is, should);
      failed = 1;
      break;
    }
  }
  return frames;
}

static const struct { int format, stereo; } formats[] =
{
  { FORMAT_8SVX, 0 }, { FORMAT_AIFF, 0 }, { FORMAT_AIFF, 1 }, { FORMAT_AIFC, 0 }, { FORMAT_AIFC, 1 },
  { FORMAT_S16, 0 }, { FORMAT_S16, 1 }, { FORMAT_WAVE, 0 }, { FORMAT_WAVE, 1 }
};

static void whole(void)
{
  int i, file;

  for(i = 0; i < 9; i++)
  {
    run(formats[i].format, formats[i].stereo, 44100, 1000, 130, 1 << 20);
    for(file = 1; file <= opened; file++) CHECK(check(file) == 130000);
    CHECK(opened == (formats[i].format == FORMAT_S16 && formats[i].stereo ? 2 : 1));
    CHECK(requesters == 1);
  }
}

/* The disk is full in the loop or at the end, and not after a whole frame */
static void full(void)
{
  static const LONG space[] = { 50003, 150001, 250003, 350001, 450001 };
  int i, j, file, used;

  for(i = 0; i < 9; i++)
  {
    for(j = 0; j < 5; j++)
    {
      run(formats[i].format, formats[i].stereo, 44100, 1000, 500, space[j]);
      for(file = 1, used = 0; file <= opened; file++) used += check(file);
      CHECK(requesters == 0);
      if(opened == 2)                  /* the same number of frames in both files, maybe 0 */
      {
        CHECK(check(1) == check(2));
      }
      else                             /* all that is in the file; the longest header has 3690 */
      {
        CHECK(used * (formats[i].format == FORMAT_8SVX ? 1 : formats[i].stereo ? 4 : 2) > space[j] - 3700);
        CHECK(refused == 1);           /* each one can be a requester of the system */
      }
    }
  }
}

static void odd(void)
{
  run(FORMAT_8SVX, 0, 22050, 999, 3, 1 << 20);
  CHECK(check(1) == 2997);
  CHECK(files[1].size == sizeof(struct EIGHTSVXheader) + 2998);
}

/* Its length is unknown, and the second header comes at the end */
static void to_pipe(void)
{
  struct AIFFheader *header = (struct AIFFheader *) (contents[1] + sizeof(struct AIFFheader) + 6000);

  is_pipe = 1;
  run(FORMAT_AIFF, 0, 44100, 1000, 3, 1 << 20);
  CHECK(header->COMMchunk.numSampleFrames == 3000);
  CHECK(header->SSNDsize == sizeof(SampledSoundHeader) + 6000);
}

static void rate(void)
{
  run(FORMAT_8SVX, 0, 96000, 1000, 3, 1 << 20);
  CHECK(opened == 0);
  run(FORMAT_8SVX, 0, 48000, 1000, 3, 1 << 20);
  CHECK(opened == 1);
  CHECK(((struct EIGHTSVXheader *) contents[1])->VHDRchunk.samplesPerSec == 48000);
}

const struct Test tests[] =
{
  { "filesave: the whole sound",               whole },
  { "filesave: the disk is full",              full },
  { "filesave: odd 8SVX",                      odd },
  { "filesave: to a pipe",                     to_pipe },
  { "filesave: too many samples/s for 8SVX",   rate },
  { NULL }
};
