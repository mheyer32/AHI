/* The audio mode database and AddAudioModes.

   The real database.c and AddAudioModes.c run on the host. Here are the
   stand-ins for dos, iffparse, graphics and the rest of AHI, and the mode files. */

#include <setjmp.h>

#include <dos/rdargs.h>
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>

/* ahi_def.h can't be included: AHIBase has another type there */
static ULONG base[256];         /* struct AHIBase */
const ULONG  DriverVersion = 2;

static struct ModeFile
{
  const char *name, *driver;
  ULONG       id;
  int         installed;        /* in DEVS:AudioModes */
  enum { GOOD, DATA, LONG_DATA, NO_END, HALF_TAG, MORE, OUTSIDE, NO_NUL, NAME_NO_NUL } kind;
} files[] =
{
  { "UAE",     "uae",     0x1a0000, 1 },
  { "NODRV",   "missing", 0x990000, 1 },
  { "PAULA",   "paula",   0x020002, 1 },
  { "NEW",     "new",     0x550000 },
  { "NODRV2",  "missing", 0x560000 },
  { "BROKEN",  NULL },
  { "DATA",        "uae", 0x570000, 0, DATA },          /* AUDD, but no AUDN */
  { "LONG_DATA",   "uae", 0x580000, 0, LONG_DATA },     /* AUDD is longer than it is */
  { "NO_END",      "uae", 0x580000, 0, NO_END },        /* no TAG_DONE in AUDM */
  { "HALF_TAG",    "uae", 0x580000, 0, HALF_TAG },      /* AUDM ends in a tag */
  { "MORE",        "uae", 0x580000, 0, MORE },          /* TAG_MORE in AUDM */
  { "OUTSIDE",     "uae", 0x580000, 0, OUTSIDE },       /* a string after AUDM */
  { "NO_NUL",      "uae", 0x580000, 0, NO_NUL },        /* a string without its end */
  { "NAME_NO_NUL", "uae", 0x580000, 0, NAME_NO_NUL },   /* the same in AUDN */
  { "NOFILE" }                          /* Lock() works, Open() doesn't */
};

#define FILES (sizeof(files) / sizeof(files[0]))

#define UNLOCKED 999            /* what UnLock() leaves in IoErr() */

static LONG   ioerr, fault;
static int    messages, opens, scans, no_device, no_iff, next;
static ULONG  reply[5];         /* of ReadArgs() */
static BOOL   in_dir;

/*** dos **********************************************************************/

LONG IoErr()           { return ioerr; }
void SetIoErr(LONG e)  { ioerr = e; }
BPTR CurrentDir()      { return 0; }
void UnLock()          { live--; ioerr = UNLOCKED; }
APTR AllocDosObject()  { return AllocVec(sizeof(struct FileInfoBlock), 0); }
void FreeDosObject(ULONG type, APTR p) { FreeVec(p); }

static int find(const char *name)
{
  int i;

  for(i = 0; i < FILES && strcmp(name, files[i].name); i++);
  return i;
}

BPTR Lock(const char *name)
{
  in_dir = strcmp(name, "DEVS:AudioModes") == 0;
  if(!in_dir && find(name) == FILES)
  {
    ioerr = ERROR_OBJECT_NOT_FOUND;
    return 0;
  }
  live++;
  next = 0;
  return 1;
}

LONG Examine(BPTR lock, struct FileInfoBlock *fib)
{
  fib->fib_DirEntryType = in_dir ? 2 : -3;
  return TRUE;
}

LONG ExNext(BPTR lock, struct FileInfoBlock *fib)
{
  while(next < FILES && !files[next].installed) next++;
  if(next == FILES)
  {
    ioerr = ERROR_NO_MORE_ENTRIES;
    return FALSE;
  }
  fib->fib_DirEntryType = -3;
  strcpy(fib->fib_FileName, files[next++].name);
  return TRUE;
}

BPTR Open(const char *name)
{
  if(strcmp(name, "NOFILE") == 0)
  {
    ioerr = ERROR_READ_PROTECTED;
    return 0;
  }
  live++;
  return find(name) + 1;
}

void Close() { live--; ioerr = 0; }

struct RDArgs *ReadArgs(const char *template, LONG *array, struct RDArgs *r)
{
  if(reply[0] && strcmp(*(char **) reply[0], "BAD_ARGS") == 0)
  {
    ioerr = ERROR_KEY_NEEDS_ARG;
    return NULL;
  }
  memcpy(array, reply, sizeof(reply));
  return AllocVec(sizeof(struct RDArgs), 0);
}

void FreeArgs(struct RDArgs *r)                { FreeVec(r); }
void PrintFault(LONG code, const char *header) { fault = code; messages++; }
void Printf()                                  { messages++; }
void PutStr()                                  { messages++; }

/*** iffparse *****************************************************************/

struct IFFHandle *AllocIFF(void)     { return no_iff ? NULL : AllocVec(sizeof(struct IFFHandle), 0); }
void FreeIFF(struct IFFHandle *iff)  { FreeVec(iff); }
void InitIFFasDOS()                  { }
LONG OpenIFF()                       { return 0; }
void CloseIFF()                      { }
LONG PropChunk()                     { return 0; }
LONG CollectionChunk()               { return 0; }
LONG StopOnExit()                    { return 0; }

static struct ModeFile *file(struct IFFHandle *iff) { return &files[iff->iff_Stream - 1]; }

LONG ParseIFF(struct IFFHandle *iff)
{
  return file(iff)->driver ? IFFERR_EOC : IFFERR_MANGLED;
}

/* Nothing may be read after the end of a chunk */
static APTR chunk(const void *data, LONG size) { return memcpy(malloc(size), data, size); }

struct StoredProperty *FindProp(struct IFFHandle *iff, LONG type, LONG id)
{
  static struct StoredProperty name, data;
  int   kind = file(iff)->kind;
  ULONG length = kind == LONG_DATA ? 100 : 4;

  if(id == ID_AUDD)
  {
    data.sp_Size = 4;
    data.sp_Data = chunk(&length, 4);
    return kind == DATA || kind == LONG_DATA ? &data : NULL;
  }

  if(kind == DATA) return NULL;
  name.sp_Size = strlen(file(iff)->driver) + (kind != NAME_NO_NUL);
  name.sp_Data = chunk(file(iff)->driver, name.sp_Size);
  return &name;
}

struct CollectionItem *FindCollection(struct IFFHandle *iff, LONG type, LONG id)
{
  static struct CollectionItem ci;
  struct { struct TagItem tags[3]; char name[32]; } mode =
  {
    { { AHIDB_AudioID, file(iff)->id }, { AHIDB_Name, sizeof(mode.tags) } }
  };                                    /* an offset in the chunk */

  strcpy(mode.name, file(iff)->name);
  ci.ci_Size = sizeof(mode);

  switch(file(iff)->kind)
  {
    case NO_END:
      mode.tags[1].ti_Tag = AHIDB_Volume;
      ci.ci_Size = 2 * sizeof(struct TagItem);
      break;
    case HALF_TAG:
      mode.tags[1].ti_Tag = AHIDB_Volume;
      mode.tags[2].ti_Tag = AHIDB_Name;
      ci.ci_Size = 2 * sizeof(struct TagItem) + sizeof(Tag);
      break;
    case MORE:
      mode.tags[2].ti_Tag  = TAG_MORE;
      mode.tags[2].ti_Data = 16;
      break;
    case OUTSIDE:
      mode.tags[1].ti_Data = sizeof(mode) + 4;
      break;
    case NO_NUL:                        /* not the name, that was always checked */
      mode.tags[1].ti_Tag = AHIDB_DriverBaseName;
      memset(mode.name, 'x', sizeof(mode.name));
      break;
  }

  ci.ci_Data = chunk(&mode, ci.ci_Size);
  return &ci;
}

/*** exec *********************************************************************/

static struct SignalSemaphore *database;

struct SignalSemaphore *FindSemaphore()        { return database; }
void AddSemaphore(struct SignalSemaphore *s)   { database = s; }
void RemSemaphore()                            { database = NULL; }
void ObtainSemaphore()                         { }
void ObtainSemaphoreShared()                   { }
void ReleaseSemaphore()                        { }
void Forbid()                                  { }
void Permit()                                  { }
struct Task *FindTask(APTR name)               { return NULL; }

struct Library *OpenLibrary(const char *name, ULONG version)
{
  static struct Library lib;
  return strstr(name, "missing") ? NULL : &lib;
}

void CloseLibrary()                            { }
struct MsgPort *CreateMsgPort(void)            { return AllocVec(sizeof(struct MsgPort), MEMF_CLEAR); }
void DeleteMsgPort(APTR p)                     { FreeVec(p); }
APTR CreateIORequest(APTR port, ULONG size)    { return AllocVec(size, MEMF_CLEAR); }
void DeleteIORequest(APTR p)                   { FreeVec(p); }

/*** AHI **********************************************************************/

void ReqA(const char *text, APTR args)       { messages++; }
void KPrintFArgs()                           { }

ULONG AHI_NextAudioID(ULONG id)              { return _AHI_NextAudioID(id, base); }
ULONG AHI_AddAudioMode(struct TagItem *tags) { return _AHI_AddAudioMode(tags, base); }
ULONG AHI_RemoveAudioMode(ULONG id)          { return _AHI_RemoveAudioMode(id, base); }
ULONG AHI_LoadModeFile(const char *name)     { return _AHI_LoadModeFile(name, base); }

/* What _DevOpen() does with the database */
BYTE OpenDevice(const char *name, ULONG unit, struct AHIRequest *io, ULONG flags)
{
  if(no_device) return -1;

  io->ahir_Std.io_Device = (struct Device *) base;
  opens++;
  if(!(flags & AHIDF_NOMODESCAN))
  {
    scans++;
    if(AHI_NextAudioID(AHI_INVALID_ID) == AHI_INVALID_ID) AHI_LoadModeFile("DEVS:AudioModes");
  }
  return 0;
}

void CloseDevice() { opens--; }

/*** graphics and intuition ***************************************************/

ULONG NextDisplayInfo()     { return INVALID_ID; }
ULONG GetDisplayInfoData()  { return 0; }
struct Screen *OpenScreenTags() { return NULL; }
void  CloseScreen()         { }

/*** AddAudioModes ************************************************************/

static jmp_buf gone;
static int     exit_code;

void left_early(int code) { exit_code = code; longjmp(gone, 1); }

#define main AddAudioModes
#define exit left_early
#include "AddAudioModes.c"
#undef  main
#undef  exit

/*** Tests ********************************************************************/

void setup(void) { }

/* C:AddAudioModes; every argument is one option or a file */
static int add(const char *a1, const char *a2, const char *a3)
{
  const char *arg[] = { a1, a2, a3, NULL };
  static const char *names[4];
  int i, n = 0, rc;

  memset(reply, 0, sizeof(reply));
  for(i = 0; arg[i]; i++)
  {
    if(strcmp(arg[i], "QUIET") == 0)        reply[1] = 1;
    else if(strcmp(arg[i], "REFRESH") == 0) reply[2] = 1;
    else if(strcmp(arg[i], "REMOVE") == 0)  reply[3] = 1;
    else
    {
      names[n++] = arg[i];
      reply[0] = (ULONG) names;
    }
  }
  names[n] = NULL;

  AHIDevice = -1;                       /* a new process */
  AHImp = NULL;
  AHIio = NULL;
  messages = scans = fault = 0;

  rc = setjmp(gone) ? exit_code : AddAudioModes();
  CHECK(opens == 0);
  return rc;
}

static int has(ULONG id)
{
  ULONG i = AHI_INVALID_ID;

  while((i = AHI_NextAudioID(i)) != AHI_INVALID_ID && i != id);
  return i == id;
}

static void one_file(void)
{
  CHECK(add("NEW", NULL, NULL) == 0);
  CHECK(has(0x550000) && has(0x1a0000) && has(0x020002));
  CHECK(!has(0x990000));                /* it has no driver */
  CHECK(messages == 0);

  /* The database isn't empty now */
  AHI_RemoveAudioMode(0x1a0000);
  CHECK(add("NEW", "PAULA", NULL) == 0);
  CHECK(has(0x550000) && has(0x020002) && !has(0x1a0000));

  CHECK(add("REFRESH", NULL, NULL) == 0);
  CHECK(has(0x1a0000) && has(0x020002) && !has(0x550000));
  CHECK(scans == 0);

  CHECK(add("REFRESH", "NEW", NULL) == 0);
  CHECK(has(0x1a0000) && has(0x550000));
  CHECK(scans == 0);

  CHECK(live == 4);                     /* the database and three modes */
  CHECK(add("REMOVE", NULL, NULL) == 0);
  CHECK(scans == 0);
  CHECK(live == 1);                     /* somebody may wait for the database */
}

static void errors(void)
{
  static const struct { const char *name; LONG error; } cases[] =
  {
    { "NODRV2",  ERROR_INVALID_RESIDENT_LIBRARY },
    { "BROKEN",  ERROR_OBJECT_WRONG_TYPE },
    { "NOFILE",  ERROR_READ_PROTECTED },
    { "NOTHING", ERROR_OBJECT_NOT_FOUND }
  };
  int i;

  for(i = 0; i < 4; i++)
  {
    CHECK(add(cases[i].name, "NEW", NULL) == RETURN_ERROR);
    CHECK(messages == 1 && fault == cases[i].error);
    CHECK(add("QUIET", cases[i].name, "NEW") == RETURN_ERROR);
    CHECK(messages == 0);
  }

  CHECK(has(0x550000));
  CHECK(add("DEVS:AudioModes", NULL, NULL) == 0);       /* with one bad file */

  CHECK(add("BAD_ARGS", NULL, NULL) == RETURN_FAIL);
  CHECK(messages == 1 && fault == ERROR_KEY_NEEDS_ARG);

  no_iff = 1;
  CHECK(add("NEW", NULL, NULL) == RETURN_ERROR);
  CHECK(fault == ERROR_NO_FREE_STORE);
}

static void unknown(void)
{
  CHECK(AHI_NextAudioID(0x123456) == AHI_INVALID_ID);   /* no database */
  CHECK(add("NEW", NULL, NULL) == 0);
  CHECK(AHI_NextAudioID(0x123456) == AHI_INVALID_ID);
}

static void broken(void)
{
  int i;

  CHECK(add("DATA", NULL, NULL) == 0);
  CHECK(has(0x570000));

  for(i = 0; i < FILES; i++)
  {
    if(files[i].kind > DATA)
    {
      CHECK(add(files[i].name, NULL, NULL) == RETURN_ERROR);
      CHECK(fault == ERROR_OBJECT_WRONG_TYPE || files[i].kind == NAME_NO_NUL);
    }
  }
  CHECK(!has(0x580000));
}

static void no_ahi(void)
{
  no_device = 1;
  CHECK(add("NEW", NULL, NULL) == RETURN_FAIL);
  CHECK(messages == 1);
  CHECK(live == 0);
}

const struct Test tests[] =
{
  { "AddAudioModes with one file",      one_file },
  { "AddAudioModes reports errors",     errors },
  { "AddAudioModes without ahi.device", no_ahi },
  { "AHI_NextAudioID() of an unknown mode", unknown },
  { "broken mode files",                broken },
  { NULL }
};
