/* AHI_AudioRequest() when something goes wrong.

   The real requester.c and localize.c run on the host. Here are the stand-ins
   for intuition, gadtools, locale and the audio modes. */

#include <stdarg.h>
#include <libraries/asl.h>

#include "ahi_def.h"

static struct AHIBase base;
struct AHIBase       *AHIBase = &base;
struct Library       *GadToolsBase, *LocaleBase;
struct IntuitionBase *IntuitionBase;

/* What goes wrong; with the last one, a user closes the requester */
static enum { NO_MODES, NO_SCREEN, NO_WINDOW, NO_LAYOUT, NO_MENU, RESIZED, CLOSED } problem;
static int got_messages;

static struct Screen  screen;
static struct Window  window, source;   /* the requester's and the program's */
static struct MsgPort port;

/*** Audio modes **************************************************************/

ULONG AHI_NextAudioID(ULONG id)
{
  if(id == AHI_INVALID_ID) return problem == NO_MODES ? AHI_INVALID_ID : 1;
  return id < 3 ? id + 1 : AHI_INVALID_ID;
}

ULONG AHI_GetAudioAttrsA(ULONG id, APTR ctrl, struct TagItem *t)
{
  for(; t->ti_Tag != TAG_DONE; t++)
  {
    if(t->ti_Tag == AHIDB_Frequencies) *(ULONG *) t->ti_Data = 5;
  }
  return TRUE;
}

/*** Locale *******************************************************************/

/* All strings of a catalog are the same one, and it is gone with the catalog */
struct Catalog *OpenCatalog()                  { live++; return (APTR) strdup("xxtext"); }
void   CloseCatalog(struct Catalog *c)         { live--; free(c); }
STRPTR GetCatalogStr(struct Catalog *c)        { return (STRPTR) c; }

/*** Intuition and gadtools ***************************************************/

struct Screen *LockPubScreen()                 { return problem == NO_SCREEN ? NULL : &screen; }
void  UnlockPubScreen()                        { }
void  ObtainSemaphore()                        { }
void  ReleaseSemaphore()                       { }
void  Forbid()                                 { }
void  Permit()                                 { }
int   Stricmp(const char *a, const char *b)    { return strcasecmp(a, b); }
char *SprintfA(char *dst, const char *fmt, ULONG *args) { return strcpy(dst, "mode"); }

/* The user's settings for requesters: half as large as the screen */
APTR FindSemaphore()
{
  static struct AslSemaphore asl =
  {
    .as_Version = 45, .as_Size = sizeof(struct AslSemaphore), .as_SizePosition = ASLSIZE_RelativeSize,
    .as_RelativeWidth = 50, .as_RelativeHeight = 50
  };
  return problem == NO_SCREEN ? &asl : NULL;
}

ULONG PackBoolTags(ULONG flags, struct TagItem *tags, struct TagItem *map)
{
  for(; map->ti_Tag != TAG_DONE; map++)
  {
    if(GetTagData(map->ti_Tag, FALSE, tags)) flags |= map->ti_Data;
  }
  return flags;
}

void Insert(struct List *l, struct Node *n, struct Node *pred)
{
  n->ln_Succ = pred->ln_Succ;
  n->ln_Pred = pred;
  pred->ln_Succ->ln_Pred = n;
  pred->ln_Succ = n;
}

struct Window *OpenWindowTags(APTR nw, Tag tag, ...)
{
  va_list tags;
  ULONG   data;

  if(problem == NO_WINDOW || problem == NO_SCREEN) return NULL;

  live++;
  window.Width    = 400;
  window.Height   = 200;
  window.WScreen  = &screen;

  va_start(tags, tag);
  for(; tag != TAG_DONE; tag = va_arg(tags, Tag))
  {
    data = va_arg(tags, ULONG);
    if(tag == WA_IDCMP) window.UserPort = data ? &port : NULL;
  }
  va_end(tags);
  return &window;
}

void CloseWindow(struct Window *w)             { CHECK(w == &window); live--; }
APTR GetVisualInfoA()                          { return &screen; }
APTR CreateContext(struct Gadget **g)          { static struct Gadget gad; return *g = &gad; }
APTR CreateGadgetA()                           { static struct Gadget gad; return &gad; }
APTR CreateGadget()                            { return CreateGadgetA(); }
LONG IntuiTextLength(struct IntuiText *t)      { return 8 * strlen(t->IText); }

struct TextFont *OpenFont()
{
  static struct TextFont font = { .tf_XSize = 8 };
  return problem == NO_LAYOUT || (problem == RESIZED && got_messages) ? NULL : &font;
}

APTR CreateMenus()                             { return problem == NO_MENU ? NULL : &screen; }
LONG LayoutMenus()                             { return TRUE; }
LONG SetMenuStrip()                            { return TRUE; }

void AddGList() { }          void CloseFont() { }          void ClearMenuStrip() { }
void FreeGadgets() { }       void FreeMenus() { }          void FreeVisualInfo() { }
void GT_RefreshWindow() { }  void InitRequester() { }      void ModifyIDCMP() { }
void RefreshGList() { }      void SetWindowPointer() { }   void WindowLimits() { }
void GT_SetGadgetAttrs() { } void RemoveGList() { }        void SetAPen() { }
void SetDrMd() { }           void EraseRect() { }          void RefreshWindowFrame() { }
void ChangeWindowBox() { }   void Delay() { }              void SetIoErr() { }
void KPrintFArgs(UBYTE *fmt, ULONG *args) { }
LONG Request()              { return FALSE; }

/* Not used by these tests */
ULONG CallHookPkt()          { abort(); }
BOOL  TestAudioID(ULONG id, struct TagItem *tags) { abort(); }
void  GT_BeginRefresh()      { abort(); }
void  GT_EndRefresh()        { abort(); }
LONG  DoubleClick()          { abort(); }
APTR  ItemAddress()          { abort(); }

/*** Messages *****************************************************************/

static struct IntuiMessage messages[2];
static int replies;

ULONG Wait()                                   { return ~0; }
void  ReplyMsg()                               { CHECK(!"a message is left"); }
void  GT_ReplyIMsg(struct IntuiMessage *m)     { CHECK(m == &messages[replies]); replies++; }

/* One for the program's window, then the user closes the requester or makes it
   larger, for the first time without a font */
struct IntuiMessage *GT_GetIMsg()
{
  if(got_messages == 2) return NULL;
  messages[0].IDCMPWindow = &source;
  messages[1].IDCMPWindow = &window;
  messages[1].Class = problem == RESIZED ? IDCMP_NEWSIZE : IDCMP_CLOSEWINDOW;
  return &messages[got_messages++];
}

/*** Tests ********************************************************************/

#include "requester.c"          /* here it knows what the functions return */

static struct AHIAudioModeRequester *req;

void setup(void)
{
  static struct Library lib;
  static struct TextAttr topaz = { "topaz.font", 8 };

  GadToolsBase = LocaleBase = &lib;
  IntuitionBase = calloc(1, sizeof(struct IntuitionBase));
  screen.Font = &topaz;
  NewList(&port.mp_MsgList);
  source.UserPort = &port;
  req = _AHI_AllocAudioRequestA(TAGS(TAG_DONE), AHIBase);
}

static ULONG request(int what, struct Window *shared)
{
  ULONG rc;

  problem = what;
  rc = _AHI_AudioRequestA(req, shared ? TAGS(AHIR_Window, (ULONG) shared,
                                             AHIR_PrivateIDCMP, TRUE, TAG_DONE)
                                      : TAGS(TAG_DONE), AHIBase);
  CHECK(live == 1);                     /* the requester */
  return rc;
}

static void fails(void)
{
  CHECK(!request(NO_SCREEN, NULL));
  CHECK(!request(NO_WINDOW, NULL));
  CHECK(!request(NO_LAYOUT, NULL));
  CHECK(!request(NO_MENU, NULL));
  CHECK(!request(RESIZED, &source));
}

/* The strings of the first call are gone when the second one needs them */
static void no_modes(void)
{
  CHECK(!request(NO_MODES, NULL));
  CHECK(!request(CLOSED, NULL));
}

static void shared_port(void)
{
  CHECK(!request(NO_LAYOUT, &source));
  CHECK(!request(CLOSED, &source));
  CHECK(replies == 2);
}

const struct Test tests[] =
{
  { "AHI_AudioRequest() fails and cleans up", fails },
  { "AHI_AudioRequest() without modes",       no_modes },
  { "AHI_AudioRequest() on another window's port", shared_port },
  { NULL }
};
