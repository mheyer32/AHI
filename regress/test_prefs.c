/* The settings of a unit in AHI Prefs.

   The real ahi.c and support.c run on the host. Here is the only audio mode,
   which can be missing. */

static BOOL missing;

ULONG AHI_NextAudioID(ULONG id)
{
  return id == AHI_INVALID_ID && !missing ? 1 : AHI_INVALID_ID;
}

/* Like paula.audio: the volume is 0 to 1, the rest is fixed */
ULONG AHI_GetAudioAttrsA(ULONG id, APTR ctrl, struct TagItem *t)
{
  for(; t->ti_Tag != TAG_DONE; t++)
  {
    switch(t->ti_Tag)
    {
      case AHIDB_Realtime:
      case AHIDB_Frequencies:
      case AHIDB_Outputs:         *(LONG *) t->ti_Data = 1; break;
      case AHIDB_Frequency:       *(LONG *) t->ti_Data = 44100; break;
      case AHIDB_MaxChannels:     *(LONG *) t->ti_Data = 128; break;
      case AHIDB_MinInputGain:
      case AHIDB_MaxInputGain:
      case AHIDB_MaxOutputVolume: *(LONG *) t->ti_Data = 0x10000; break;
    }
  }
  return id == 1;
}

int Stricmp(const char *a, const char *b) { return strcasecmp(a, b); }

void Insert(struct List *l, struct Node *n, struct Node *pred)
{
  n->ln_Succ = pred->ln_Succ;
  n->ln_Pred = pred;
  pred->ln_Succ->ln_Pred = n;
  pred->ln_Succ = n;
}

#define main prefs_main
#include "ahi.c"                /* here they know what the functions return */
#undef main
#include "support.c"

/* As many as ahiprefs_Cat.h declares */
struct FC_String ahiprefs_Strings[sizeof ahiprefs_Strings / sizeof ahiprefs_Strings[0]];

/*** Tests ********************************************************************/

static struct List     units;
static struct UnitNode unit;

void setup(void)
{
  NewList(&units);
  AddTail(&units, &unit.node);
  UnitList = &units;

  unit.prefs.ahiup_Channels     = 32;
  unit.prefs.ahiup_AudioMode    = 1;
  unit.prefs.ahiup_Frequency    = 44100;
  unit.prefs.ahiup_InputGain    = 0x10000;
  unit.prefs.ahiup_OutputVolume = 0x10000;
}

/* The settings are shown, then saved */
static void same(void)
{
  struct AHIUnitPrefs old = unit.prefs;

  NewUnit(0);
  FillUnit();
  CHECK(memcmp(&old, &unit.prefs, sizeof(old)) == 0);
}

/* Its driver or its mode file is gone, and comes back */
static void missing_mode(void)
{
  missing = TRUE;
  same();
  CHECK(getAudioMode() == AHI_INVALID_ID);
  missing = FALSE;
  same();
  CHECK(getAudioMode() == 1);
}

const struct Test tests[] =
{
  { "Prefs: nothing is changed",         same },
  { "Prefs: the audio mode is missing",  missing_mode },
  { NULL }
};
