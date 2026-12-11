/*
     AHI - The AHI preferences program
     Copyright (C) 1996-2005 Martin Blom <martin@blom.org>
     
     This program is free software; you can redistribute it and/or
     modify it under the terms of the GNU General Public License
     as published by the Free Software Foundation; either version 2
     of the License, or (at your option) any later version.
     
     This program is distributed in the hope that it will be useful,
     but WITHOUT ANY WARRANTY; without even the implied warranty of
     MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
     GNU General Public License for more details.
     
     You should have received a copy of the GNU General Public License
     along with this program; if not, write to the Free Software
     Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/


#define NO_INLINE_STDARG
#define ALL_REACTION_CLASSES

#include <config.h>

#include <intuition/icclass.h>
#include <libraries/amigaguide.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>
#include <workbench/workbench.h>

#include <clib/alib_protos.h>
#include <proto/amigaguide.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/intuition.h>
#include <proto/slider.h>
#include <proto/icon.h>

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#include "ahi.h"
#include "ahiprefs_Cat.h"
#include "support.h"
#include "gui.h"
#include "ca_support.h"

extern struct Library *AHIBase;

#ifdef __AMIGAOS4__
ULONG
HookEntry(struct Hook *hookPtr, Object *obj, APTR message) {
  return ((ULONG (*)(struct Hook*, Object*, APTR)) hookPtr->h_SubEntry)
    (hookPtr, obj, message);
}
#endif

/* HOOKFUNC is ULONG (*)(); going through void (*)(void) keeps GCC's
   -Wcast-function-type quiet for the differently typed hook functions. */
#define HOOK(func) \
  { { NULL, NULL }, (HOOKFUNC) (void (*)(void)) HookEntry, \
    (HOOKFUNC) (void (*)(void)) (func), NULL }

static void GUINewSettings(void);
static void GUINewUnit(void);
static void GUINewMode(void);


enum windowIDs {
  WINID_MAIN=1,
  WINID_COUNT
};

enum actionIDs {
  LAYOUT_PAGE,
  ACTID_OPEN, ACTID_SAVEAS, ACTID_ABOUT, ACTID_QUIT,
  ACTID_DEFAULT, ACTID_LASTSAVED, ACTID_RESTORE,
  ACTID_ICONS,
  ACTID_HELP, ACTID_GUIDE, ACTID_HELPINDEX,
  ACTID_SAVE, ACTID_USE,

  ACTID_TABS, ACTID_PAGE,

  ACTID_UNIT, ACTID_MODE, 
  SHOWID_MODE,

  ACTID_FREQ, ACTID_CHANNELS, ACTID_OUTVOL, ACTID_MONVOL, ACTID_GAIN,
  ACTID_INPUT, ACTID_OUTPUT,
  SHOWID_FREQ, SHOWID_CHANNELS, SHOWID_OUTVOL, SHOWID_MONVOL, SHOWID_GAIN,
  SHOWID_INPUT, SHOWID_OUTPUT,

  ACTID_PLAY,

  ACTID_DEBUG, ACTID_SURROUND, ACTID_ECHO, ACTID_CLIPMV,
  ACTID_CPULIMIT, SHOWID_CPULIMIT,
  ACTID_ACTIME, SHOWID_ACTIME,
  ACTID_SCALEMODE,

  ACTID_COUNT
};


#ifndef __AMIGAOS4__

/* The classes are opened here; ClassAct 2.x (V41) is enough. Clicktab
   only embeds the page group from V42 on, so older versions get the
   page group as a separate child that is switched by hand. */

#define CLASS_VERSION 41

struct Library *WindowBase      = NULL;
struct Library *LayoutBase      = NULL;
struct Library *ButtonBase      = NULL;
struct Library *ChooserBase     = NULL;
struct Library *ClickTabBase    = NULL;
struct Library *GetFileBase     = NULL;
struct Library *IntegerBase     = NULL;
struct Library *ListBrowserBase = NULL;
struct Library *SliderBase      = NULL;
struct Library *LabelBase       = NULL;

static const struct {
  const char      *name;
  struct Library **base;
} ClassLibraries[] = {
  { "window.class",               &WindowBase      },
  { "gadgets/layout.gadget",      &LayoutBase      },
  { "gadgets/button.gadget",      &ButtonBase      },
  { "gadgets/chooser.gadget",     &ChooserBase     },
  { "gadgets/clicktab.gadget",    &ClickTabBase    },
  { "gadgets/getfile.gadget",     &GetFileBase     },
  { "gadgets/integer.gadget",     &IntegerBase     },
  { "gadgets/listbrowser.gadget", &ListBrowserBase },
  { "gadgets/slider.gadget",      &SliderBase      },
  { "images/label.image",         &LabelBase       },
};

#define CLASS_COUNT (sizeof(ClassLibraries) / sizeof(ClassLibraries[0]))

#endif /* __AMIGAOS4__ */

struct Library *AmigaGuideBase = NULL;

static BOOL               TabPages                 = TRUE;
static struct MsgPort    *AppPort                  = NULL;
static struct DiskObject *AppIcon                  = NULL;
static struct Window     *Window                   = NULL;
static struct Menu       *Menu                     = NULL;
static void              *vi                       = NULL;
static Object            *WO_Window                = NULL;
static Object            *Window_Objs[ACTID_COUNT] = {NULL};
static Object            *openreq                  = NULL;
static Object            *savereq                  = NULL;

/* Dynamic */
static struct List       *unitlist                 = NULL;
static struct List       *modelist                 = NULL;
static struct List       *infolist                 = NULL;

/* Static */
static struct List       *pagelist                 = NULL;
static struct List       *debuglist                = NULL;
static struct List       *echolist                 = NULL;
static struct List       *surroundlist             = NULL;
static struct List       *clipMVlist               = NULL;
static struct List       *scalelist                = NULL;

#define INFO_ROWS 7

static char   *infotext                = NULL;    // Copy of msgProperties
static STRPTR  infotexts[INFO_ROWS+1]  = {NULL};  // Entries + NULL
static STRPTR  infoargs[INFO_ROWS+1]   = {NULL};

static struct ColumnInfo ci[] = {
  { 100, NULL, 0 },
  { 100, NULL, 0 },
  { -1, (STRPTR)~0, -1 }
};

#define Title(t)        { NM_TITLE, t, NULL, 0, 0, NULL }
#define Item(t,s,i)     { NM_ITEM, t, s, 0, 0, (APTR)i }
#define ItemBar         { NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL }
#define SubItem(t,s,i)  { NM_SUB, t, s, 0, 0, (APTR)i }
#define SubBar          { NM_SUB, NM_BARLABEL, NULL, 0, 0, NULL }
#define EndMenu         { NM_END, NULL, NULL, 0, 0, NULL }
#define ItCk(t,s,i,f)   { NM_ITEM, t, s, f, 0, (APTR)i }

static struct NewMenu NewMenus[] = {
  Title( NULL /* Project */ ),
    Item( NULL /* Open... */,             NULL, ACTID_OPEN      ),
    Item( NULL /* Save As... */,          NULL, ACTID_SAVEAS    ),
    ItemBar,
    Item( NULL /* About... */,            NULL, ACTID_ABOUT     ),
    ItemBar,
    Item( NULL /* Quit */,                NULL, ACTID_QUIT      ),
  Title( NULL /* Edit */ ),
    Item( NULL /* Reset To Defaults */,   NULL, ACTID_DEFAULT   ),
    Item( NULL /* Last Saved */,          NULL, ACTID_LASTSAVED ),
    Item( NULL /* Restore */,             NULL, ACTID_RESTORE   ),
  Title( NULL /* Settings */ ),
    ItCk( NULL /* Create Icons? */,       NULL, ACTID_ICONS, CHECKIT|MENUTOGGLE ),
  Title( NULL /* Help */ ),
    ItCk( NULL /* Help... */,             NULL, ACTID_HELP, COMMSEQ),
    ItemBar,
    Item( NULL /* AHI User's guide... */, NULL, ACTID_GUIDE),
    Item( NULL /* Concept Index... */,    NULL, ACTID_HELPINDEX ),
  EndMenu
};


/***** Local function to set gadget attributes *******************************/

static void MySetGadgetAttrsA(Object *gadget, struct TagItem *tags) {
  if((gadget == Window_Objs[ACTID_TABS]) ||
     (gadget == Window_Objs[ACTID_SAVE]) ||
     (gadget == Window_Objs[ACTID_USE]) ||
     (gadget == Window_Objs[ACTID_QUIT])) {
    if(SetGadgetAttrsA((struct Gadget *) gadget, Window, NULL, tags) &&
       Window != NULL) {
      RefreshGList((struct Gadget *) gadget, Window, NULL, 1);
    }
  } else

  if(SetPageGadgetAttrsA((struct Gadget *) gadget, Window_Objs[ACTID_PAGE],
                         Window, NULL, tags) && Window != NULL) {
    RefreshPageGadget((struct Gadget *) gadget, Window_Objs[ACTID_PAGE],
                      Window, NULL);
  }
}

#ifdef __AMIGAOS4__
static void VARARGS68K MySetGadgetAttrs(Object *gadget, ...) {
  va_list tags;
  va_startlinear(tags, gadget);
  MySetGadgetAttrsA(gadget, va_getlinearva(tags, struct TagItem *));
  va_end(tags);
}
#else
/* m68k passes all variable arguments on the stack, so the va_list points
   at the tag list. Taking the address of a named tag argument instead
   breaks once GCC inlines the function. */
static void MySetGadgetAttrs(Object *gadget, ...) {
  va_list tags;
  va_start(tags, gadget);
  MySetGadgetAttrsA(gadget, (struct TagItem *) tags);
  va_end(tags);
}
#endif

/***** Local function to update the strings above ****************************/

static BOOL UpdateStrings(void) {
  const TEXT ** strings[] =
  {
    &msgMenuProject,
    &msgItemOpen,
    &msgItemSaveAs,
    &msgItemAbout,
    &msgItemQuit,
    &msgMenuEdit,
    &msgItemDefaults,
    &msgItemLastSaved,
    &msgItemRestore,
    &msgMenuSettings,
    &msgItemCreateIcons,
    &msgMenuHelp,
    &msgItemHelp,
    &msgItemUsersGuide,
    &msgItemConceptIndex
  };

  struct NewMenu   *menuptr;
  const TEXT    ***stringptr;

  menuptr   = NewMenus;
  stringptr = strings;

  while(menuptr->nm_Type != NM_END)
  {
    if(menuptr->nm_Label == NULL)
    {
      const char *s = (const char *) **stringptr;

      if(strlen(s) != 0) {
        menuptr->nm_CommKey = s;
      }
      menuptr->nm_Label = s + strlen(s) + 1;
      stringptr++;
    }
    menuptr++;
  }

  /* Convert the \n-separated properties texts to separate texts */

  {
    const char *s;
    char       *d;
    STRPTR     *p;

    infotext = AllocVec(strlen((const char *) msgProperties) + 1, MEMF_PUBLIC);
    if(infotext == NULL) return FALSE;

    s = (const char *) msgProperties;
    d = infotext;
    p = infotexts;

    *p++ = d;

    while(*s) {
      if(*s == '\n' && p < infotexts + INFO_ROWS) {
        *d = '\0';
        *p++ = d + 1;
      }
      else *d = *s;
      s++;
      d++;
    }
    *d = '\0';
  }

  return TRUE;
}

/***** Local function to find a menu item ************************************/

static struct MenuItem *FindMenuItem(ULONG id) {
  struct Menu     *menu;
  struct MenuItem *item;

  menu = Menu;

  while(menu) {
    for(item = menu->FirstItem; item; item = item->NextItem) {
      if(GTMENUITEM_USERDATA(item) == (APTR) id) {
        return item;
      }
    }
    menu = menu->NextMenu;
  }

  return NULL;
}


/***** Local function to update the unit gadget (and everything below) *******/

static void GUINewSettings(void) {
  struct List *tmp;

  tmp = ChooserLabelsA( (STRPTR *) Units);

  MySetGadgetAttrs(Window_Objs[ACTID_UNIT],
    CHOOSER_Labels, tmp,
    CHOOSER_Active, state.UnitSelected,
    TAG_DONE);

  if(unitlist) FreeChooserLabels(unitlist);

  unitlist = tmp;

  MySetGadgetAttrs(Window_Objs[ACTID_DEBUG],
      CHOOSER_Active, globalprefs.ahigp_DebugLevel, TAG_DONE);
  MySetGadgetAttrs(Window_Objs[ACTID_SURROUND],
      CHOOSER_Active, globalprefs.ahigp_DisableSurround, TAG_DONE);
  MySetGadgetAttrs(Window_Objs[ACTID_ECHO],
      CHOOSER_Active, (globalprefs.ahigp_DisableEcho ? 2 : 0) | 
                  (globalprefs.ahigp_FastEcho    ? 1 : 0),     TAG_DONE);
  MySetGadgetAttrs(Window_Objs[ACTID_CLIPMV],
      CHOOSER_Active, globalprefs.ahigp_ClipMasterVolume, TAG_DONE);
#ifndef __AMIGAOS4__
  MySetGadgetAttrs(Window_Objs[ACTID_CPULIMIT],
      INTEGER_Number, (globalprefs.ahigp_MaxCPU * 100 + 32768) >> 16, TAG_DONE);
  MySetGadgetAttrs(Window_Objs[ACTID_ACTIME],
      INTEGER_Number, (globalprefs.ahigp_AntiClickTime * 1000 + 32768) >> 16, TAG_DONE);
#else
  MySetGadgetAttrs(Window_Objs[ACTID_CPULIMIT],
      SLIDER_Level, (globalprefs.ahigp_MaxCPU * 100 + 32768) >> 16, TAG_DONE);
  MySetGadgetAttrs(Window_Objs[ACTID_ACTIME],
      SLIDER_Level, (globalprefs.ahigp_AntiClickTime * 1000 + 32768) >> 16, TAG_DONE);
#endif
  MySetGadgetAttrs(Window_Objs[ACTID_SCALEMODE],
      CHOOSER_Active, globalprefs.ahigp_ScaleMode, TAG_DONE);

  GUINewUnit();
}


/***** Local function to update all gadgets that depend on the unit **********/

static void GUINewUnit(void) {

  MySetGadgetAttrs(Window_Objs[ACTID_MODE],
    LISTBROWSER_Labels, ~0,
    TAG_DONE);

  if(modelist) FreeBrowserNodes(modelist);

  modelist = BrowserNodesA( (STRPTR *) Modes);

  MySetGadgetAttrs(Window_Objs[ACTID_MODE],
    LISTBROWSER_Labels, modelist,
    TAG_DONE);

  MySetGadgetAttrs(Window_Objs[ACTID_MODE],
    LISTBROWSER_Selected,    state.ModeSelected,
    LISTBROWSER_MakeVisible, state.ModeSelected,
    TAG_DONE);

  GUINewMode();
}


/***** Local function to update all gadgets that depend on the mode **********/

static char modetext[11];
static char drivertext[128];

static void UpdateSlider(int act, int show, LONG lo, LONG hi, LONG sel,
                         BOOL disabled, char *text) {
  MySetGadgetAttrs(Window_Objs[act],
      SLIDER_Min,       lo,
      SLIDER_Max,       hi,
      SLIDER_Level,     sel,
      GA_Disabled,      disabled,
      TAG_DONE );
  MySetGadgetAttrs(Window_Objs[show],
      GA_Text,          text,
      TAG_DONE );
}

static void GUINewMode(void) {
  int Max;

  snprintf(modetext, sizeof(modetext), "0x%08lx", getAudioMode());
  infoargs[0] = (STRPTR) modetext;
  infoargs[1] = (STRPTR) getRecord();
  infoargs[2] = (STRPTR) getAuthor();
  infoargs[3] = (STRPTR) getCopyright();
  snprintf(drivertext, sizeof(drivertext), "Devs:AHI/%s.audio", getDriver());
  infoargs[4] = (STRPTR) drivertext;
  infoargs[5] = (STRPTR) getVersion();
  infoargs[6] = (STRPTR) getAnnotation();

  MySetGadgetAttrs(Window_Objs[SHOWID_MODE],
    LISTBROWSER_Labels, ~0,
    TAG_DONE);

  if(infolist) FreeBrowserNodes2(infolist);

  infolist = BrowserNodes2(infotexts, infoargs);

  MySetGadgetAttrs(Window_Objs[SHOWID_MODE],
    LISTBROWSER_Labels,  infolist,
    LISTBROWSER_AutoFit, TRUE,
    TAG_DONE);

  Max = max(state.Frequencies -1, 0);
  UpdateSlider(ACTID_FREQ, SHOWID_FREQ, 0, Max,
               min(Max, state.FreqSelected), Max == 0, getFreq());

  Max = max(state.Channels, 1);
  UpdateSlider(ACTID_CHANNELS, SHOWID_CHANNELS, 1, Max,
               min(Max, state.ChannelsSelected),
               (Max == 1) || state.ChannelsDisabled, getChannels());

  Max = max(state.OutVols -1, 0);
  UpdateSlider(ACTID_OUTVOL, SHOWID_OUTVOL, 0, Max,
               min(Max, state.OutVolSelected), Max == 0, getOutVol());

  Max = max(state.MonVols -1, 0);
  UpdateSlider(ACTID_MONVOL, SHOWID_MONVOL, 0, Max,
               min(Max, state.MonVolSelected), Max == 0, getMonVol());

  Max = max(state.Gains -1, 0);
  UpdateSlider(ACTID_GAIN, SHOWID_GAIN, 0, Max,
               min(Max, state.GainSelected), Max == 0, getGain());

  Max = max(state.Inputs -1, 0);
  UpdateSlider(ACTID_INPUT, SHOWID_INPUT, 0, Max,
               min(Max, state.InputSelected), Max == 0, getInput());

  Max = max(state.Outputs -1, 0);
  UpdateSlider(ACTID_OUTPUT, SHOWID_OUTPUT, 0, Max,
               min(Max, state.OutputSelected), Max == 0, getOutput());

  MySetGadgetAttrs(Window_Objs[ACTID_PLAY],
      GA_Disabled, getAudioMode() == AHI_INVALID_ID,
      TAG_DONE);
}


/***** Slider hooks **********************************************************/

/* Read a slider's level into the state and show it in the text beside it */

static void SliderChanged(Object *obj) {
  static const struct {
    int    act, show;
    LONG  *level;
    char *(*text)(void);
  } sliders[] = {
    { ACTID_FREQ,     SHOWID_FREQ,     &state.FreqSelected,     getFreq     },
    { ACTID_CHANNELS, SHOWID_CHANNELS, &state.ChannelsSelected, getChannels },
    { ACTID_OUTVOL,   SHOWID_OUTVOL,   &state.OutVolSelected,   getOutVol   },
    { ACTID_MONVOL,   SHOWID_MONVOL,   &state.MonVolSelected,   getMonVol   },
    { ACTID_GAIN,     SHOWID_GAIN,     &state.GainSelected,     getGain     },
    { ACTID_INPUT,    SHOWID_INPUT,    &state.InputSelected,    getInput    },
    { ACTID_OUTPUT,   SHOWID_OUTPUT,   &state.OutputSelected,   getOutput   },
  };
  unsigned int i;

  for(i = 0; i < sizeof(sliders) / sizeof(sliders[0]); i++) {
    if(obj == Window_Objs[sliders[i].act]) {
      if(GetAttr(SLIDER_Level, obj, (ULONG *) sliders[i].level)) {
        MySetGadgetAttrs(Window_Objs[sliders[i].show],
            GA_Text, sliders[i].text(),
            TAG_DONE );
      }
      return;
    }
  }
}

/* Called through GA_UserData (WINDOW_GadgetUserData) when a slider is
   released */

static ULONG GadgetHookFunc(struct Hook *hook, Object *obj, APTR msg) {
  SliderChanged(obj);
  return 0;
}

static struct Hook GadgetHook = HOOK(GadgetHookFunc);

/* SLIDER_DispHook, called whenever the level changes, also while dragging */

static ULONG SliderHookFunc(struct Hook *hook, Object *obj, APTR msg) {
  SliderChanged(obj);
  return 0;
}

static struct Hook SliderHook = HOOK(SliderHookFunc);


/******************************************************************************
**** Requesters and help *******************************************************
******************************************************************************/

static ULONG ReqA( CONST_STRPTR gadgets, CONST_STRPTR body, APTR args ) {
  struct EasyStruct req;
  ULONG rc;

  memset(&req, 0, sizeof(req));
  req.es_StructSize   = sizeof(req);
  req.es_Title        = (STRPTR) msgTextProgramName;
  req.es_TextFormat   = (STRPTR) body;
  req.es_GadgetFormat = (STRPTR) gadgets;

  SetAttrs( WO_Window, WA_BusyPointer, TRUE, TAG_DONE);
  rc = EasyRequestArgs( Window, &req, NULL, args );
  SetAttrs( WO_Window, WA_BusyPointer, FALSE, TAG_DONE);

  return rc;
}

/* Show a node of the user's guide; returns when the guide is closed */

static void ShowHelp(STRPTR node) {
  APTR handle = NULL;

  AmigaGuideBase = OpenLibrary("amigaguide.library", 34);

  if(AmigaGuideBase != NULL) {
    struct NewAmigaGuide nag;

    memset(&nag, 0, sizeof(nag));
    nag.nag_Name   = (STRPTR) HELPFILE;
    nag.nag_Node   = node;
    nag.nag_Screen = Window != NULL ? Window->WScreen : NULL;

    SetAttrs( WO_Window, WA_BusyPointer, TRUE, TAG_DONE);
    handle = OpenAmigaGuideA(&nag, NULL);
    SetAttrs( WO_Window, WA_BusyPointer, FALSE, TAG_DONE);

    if(handle != NULL) {
      CloseAmigaGuide(handle);
    }

    CloseLibrary(AmigaGuideBase);
    AmigaGuideBase = NULL;
  }

  if(handle == NULL) {
    APTR args[] = { HELPFILE };

    ReqA(msgButtonOK, msgTextNoFind, args);
  }
}


/******************************************************************************
**** Keyboard control **********************************************************
******************************************************************************/

static void SelectPage(ULONG pos) {
  MySetGadgetAttrs(Window_Objs[ACTID_TABS], CLICKTAB_Current, pos, TAG_DONE);

  if(!TabPages) {
    SetGadgetAttrs((struct Gadget *) Window_Objs[ACTID_PAGE], Window, NULL,
                   PAGE_Current, pos, TAG_DONE);
  }

  if(Window != NULL) {
    RethinkLayout((struct Gadget *) Window_Objs[LAYOUT_PAGE], Window, NULL, TRUE);
  }
}

static LONG CountEntries(char **array) {
  LONG count = 0;

  while(array != NULL && array[count] != NULL) {
    count++;
  }
  return count;
}

/* Move the mode selection: one line, one page (shift) or to the end (ctrl) */

static void MoveMode(UWORD qualifier, BOOL down) {
  Object *list  = Window_Objs[ACTID_MODE];
  LONG    count = CountEntries(Modes);
  LONG    sel   = state.ModeSelected;
  LONG    page  = 1;

  if(count == 0) return;

  GetAttr(LISTBROWSER_VPropVisible, list, (ULONG *) &page);
  if(page < 1) page = 1;

  if(qualifier & IEQUALIFIER_CONTROL)
    sel = down ? count - 1 : 0;
  else if(sel < 0)
    sel = down ? 0 : count - 1;
  else if(qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
    sel += down ? page : -page;
  else
    sel += down ? 1 : -1;

  sel = max(sel, 0);
  sel = min(sel, count - 1);

  if(sel == state.ModeSelected) return;

  MySetGadgetAttrs(list,
      LISTBROWSER_Selected,    sel,
      LISTBROWSER_MakeVisible, sel,
      TAG_DONE);

  FillUnit();
  NewMode(sel);
  GUINewMode();
}

static void CycleUnit(LONG step) {
  LONG count = CountEntries(Units);
  LONG pos;

  if(count == 0) return;

  pos = (state.UnitSelected + step + count) % count;

  MySetGadgetAttrs(Window_Objs[ACTID_UNIT], CHOOSER_Active, pos, TAG_DONE);

  FillUnit();
  NewUnit(pos);
  GUINewUnit();
}

static ULONG IDCMPhookFunc(struct Hook *hook,
			   Object *obj,
			   struct IntuiMessage *msg)
{
  switch(msg->Code) {
  
    case 0x42:
    {
      /*
      **      TAB             - Next page
      **      SHIFT + TAB     - Prev page
      */
      ULONG          pos = 0;

      GetAttr( CLICKTAB_Current,  Window_Objs[ACTID_TABS], &pos );

      if ( msg->Qualifier & ( IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT ))
        pos--;
      else 
        pos++;

      SelectPage(pos % 2);
      break;
    }

    case 0x4C:
      /*
      **      UP              - Move entry up.
      **      SHIFT + UP      - Move page up.
      **      CTRL + UP       - Move to the top.
      **/
      MoveMode(msg->Qualifier, FALSE);
      break;

    case 0x4D:
      /*
      **      DOWN            - Move entry down.
      **      SHIFT + DOWN    - Move page down.
      **      CTRL + DOWN     - Move to the end.
      **/
      MoveMode(msg->Qualifier, TRUE);
      break;

    case 0x4f:
      /*
      **      LEFT            - Prev unit
      */
      CycleUnit(-1);
      break;

    case 0x4e:
      /*
      **      RIGHT           - Next unit
      */
      CycleUnit(1);
      break;

    case 0x5f:
      /*
      **      HELP            - Help about this program
      */
      ShowHelp("AHI");
      break;
  }

  return 0;
}

static struct Hook IDCMPhook = HOOK(IDCMPhookFunc);


/******************************************************************************
**** Advanced settings *********************************************************
******************************************************************************/

/* Copy the advanced page into globalprefs */

static void ReadGlobalPrefs(void) {
  ULONG debug = AHI_DEBUG_NONE, surround = FALSE, echo = 0, cpu = 90;
  ULONG clip = FALSE, actime = 0, scalemode = AHI_SCALE_FIXED_0_DB;

  GetAttr( CHOOSER_Active, Window_Objs[ACTID_DEBUG],     &debug);
  GetAttr( CHOOSER_Active, Window_Objs[ACTID_SURROUND],  &surround);
  GetAttr( CHOOSER_Active, Window_Objs[ACTID_ECHO],      &echo);
  GetAttr( CHOOSER_Active, Window_Objs[ACTID_CLIPMV],    &clip);
#ifndef __AMIGAOS4__
  GetAttr( INTEGER_Number, Window_Objs[ACTID_CPULIMIT],  &cpu);
  GetAttr( INTEGER_Number, Window_Objs[ACTID_ACTIME],    &actime);
#else
  GetAttr( SLIDER_Level,   Window_Objs[ACTID_CPULIMIT],  &cpu);
  GetAttr( SLIDER_Level,   Window_Objs[ACTID_ACTIME],    &actime);
#endif
  GetAttr( CHOOSER_Active, Window_Objs[ACTID_SCALEMODE], &scalemode);

  globalprefs.ahigp_DebugLevel       = debug;
  globalprefs.ahigp_DisableSurround  = surround;
  globalprefs.ahigp_DisableEcho      = (echo == 2);
  globalprefs.ahigp_FastEcho         = (echo == 1);
  globalprefs.ahigp_MaxCPU           = ((cpu << 16) + 50) / 100;
  globalprefs.ahigp_ClipMasterVolume = clip;
  globalprefs.ahigp_AntiClickTime    = ((actime << 16) + 500) / 1000;
  globalprefs.ahigp_ScaleMode        = scalemode;
}


/******************************************************************************
**** Call to open the window **************************************************
******************************************************************************/

static Object *OptionSlider(int act, int show, LONG lo, LONG hi, LONG level,
                            const TEXT *label, char *text,
                            const char *domain) {
  return HLayoutObject,
    LAYOUT_AddChild, Window_Objs[act] = SliderObject,
      SLIDER_Min,           lo,
      SLIDER_Max,           max(hi, lo),
      SLIDER_Level,         level,
      SLIDER_Orientation,   SORIENT_HORIZ,
      GA_UserData,          &GadgetHook,
      SLIDER_DispHook,      &SliderHook,
    SliderEnd,
    CHILD_Label, LabelObject,
      LABEL_Text,           label,
    LabelEnd,
    LAYOUT_AddChild, Window_Objs[show] = ButtonObject,
      GA_Text,              text,
      GA_ReadOnly,          TRUE,
      BUTTON_BevelStyle,    BVS_NONE,
      BUTTON_Transparent,   TRUE,
      BUTTON_Justification, BCJ_LEFT,
      BUTTON_DomainString,  domain,
    ButtonEnd,
    CHILD_WeightedWidth,    0,
  LayoutEnd;
}

BOOL BuildGUI(char *screenname) {

  Object **ar = Window_Objs;
  struct Screen *screen;
  BOOL OptionFrame = FALSE;
  Object *l[7];
  int i;
  static char options_domain[10];
  static char cpulimit_domain[10];
  static char actime_domain[10];

  snprintf(options_domain, sizeof(options_domain), "XXXXXXXX");
  snprintf(cpulimit_domain, sizeof(cpulimit_domain), (const char *) msgPercentFmt, 100);
  snprintf(actime_domain, sizeof(actime_domain), (const char *) msgACTimeFmt, 100);

  if(!UpdateStrings()) {
    return FALSE;
  }

#ifndef __AMIGAOS4__
  for(i = 0; i < (int) CLASS_COUNT; i++) {
    *ClassLibraries[i].base = OpenLibrary(ClassLibraries[i].name, CLASS_VERSION);
    if(*ClassLibraries[i].base == NULL) {
      Printf((char *) msgTextNoOpen, (ULONG) ClassLibraries[i].name, CLASS_VERSION);
      Printf("\n");
      return FALSE;
    }
  }

  TabPages = ClickTabBase->lib_Version >= 42;
#endif

  /* Dynamic */
  unitlist      = ChooserLabelsA( (STRPTR *) Units);
  modelist      = BrowserNodesA( (STRPTR *) Modes);
  infolist      = BrowserNodes2(infotexts, infoargs);

  /* Static */
  {
    STRPTR pages[]    = { (STRPTR) msgPageMode,
                          (STRPTR) msgPageAdvanced,
                          NULL };
    STRPTR debug[]    = { (STRPTR) msgDebugNone,
                          (STRPTR) msgDebugLow,
                          (STRPTR) msgDebugHigh,
                          (STRPTR) msgDebugFull,
                          NULL };
    STRPTR echo[]     = { (STRPTR) msgEchoEnabled,
                          (STRPTR) msgEchoFast,
                          (STRPTR) msgEchoDisabled,
                          NULL };
    STRPTR surround[] = { (STRPTR) msgSurroundEnabled,
                          (STRPTR) msgSurroundDisabled,
                          NULL };
    STRPTR clipmv[]   = { (STRPTR) msgMVNoClip,
                          (STRPTR) msgMVClip,
                          NULL };
    STRPTR scale[]    = { (STRPTR) msgSMFixedSafe,
                          (STRPTR) msgSMDynSafe,
                          (STRPTR) msgSM0dB,
                          (STRPTR) msgSM3dB,
                          (STRPTR) msgSM6dB,
                          NULL };

    pagelist      = ClickTabsA(pages);
    debuglist     = ChooserLabelsA(debug);
    echolist      = ChooserLabelsA(echo);
    surroundlist  = ChooserLabelsA(surround);
    clipMVlist    = ChooserLabelsA(clipmv);
    scalelist     = ChooserLabelsA(scale);
  }

  if(unitlist == NULL || modelist == NULL || infolist == NULL ||
     pagelist == NULL || debuglist == NULL || echolist == NULL ||
     surroundlist == NULL || clipMVlist == NULL || scalelist == NULL) {
    Printf((char *) msgTextNoWindow);
    Printf("\n");
    return FALSE;
  }

  screen = LockPubScreen(screenname);

  if(screen == NULL) {
    Printf((char *) msgTextNoWindow);
    Printf("\n");
    return FALSE;
  }

  vi = GetVisualInfoA(screen, NULL);

  Menu = CreateMenusA(NewMenus, NULL);

  if(vi == NULL || Menu == NULL ||
     !LayoutMenus(Menu, vi, GTMN_NewLookMenus, TRUE, TAG_DONE)) {
    UnlockPubScreen(NULL, screen);
    Printf((char *) msgTextNoWindow);
    Printf("\n");
    return FALSE;
  }

  if(screen->Height > 240) {
    OptionFrame = TRUE;
  }

  ar[ACTID_PAGE] = PageObject,
    PAGE_Current,         0,

/* PAGE 1 */
    PAGE_Add, HLayoutObject,
      LAYOUT_VertAlignment, LALIGN_CENTER,

      LAYOUT_AddChild, VLayoutObject,

        LAYOUT_AddChild, ar[ACTID_UNIT] = PopUpObject,
          CHOOSER_Labels,         unitlist,
          CHOOSER_Active,         state.UnitSelected,
        ChooserEnd,
        CHILD_WeightedHeight, 0,

        LAYOUT_AddChild, ar[ACTID_MODE] = ListBrowserObject,
          LISTBROWSER_Labels,     modelist,
          LISTBROWSER_MakeVisible,state.ModeSelected,
          LISTBROWSER_Selected,   state.ModeSelected,
          LISTBROWSER_ShowSelected,TRUE,
          LISTBROWSER_MinVisible, 4,
        ListBrowserEnd,

        LAYOUT_AddChild, ar[SHOWID_MODE] = ListBrowserObject,
          LISTBROWSER_Labels,     infolist,
          LISTBROWSER_ColumnInfo, (ULONG)&ci,
          LISTBROWSER_AutoFit,    TRUE,
          LISTBROWSER_VertSeparators, FALSE,
          LISTBROWSER_MinVisible, INFO_ROWS,
          GA_ReadOnly,            TRUE,
        ListBrowserEnd,
        CHILD_WeightedHeight, 0,
      LayoutEnd,

      LAYOUT_WeightBar, TRUE,

      LAYOUT_AddChild, VLayoutObject,

        LAYOUT_AddChild, VLayoutObject,
          (OptionFrame ? LAYOUT_SpaceOuter   : TAG_IGNORE), TRUE,
          (OptionFrame ? LAYOUT_RightSpacing : TAG_IGNORE), 0,
          (OptionFrame ? LAYOUT_BevelStyle   : TAG_IGNORE), BVS_GROUP,
          (OptionFrame ? LAYOUT_Label        : TAG_IGNORE), msgOptions,

          LAYOUT_AddChild, l[0] = OptionSlider(ACTID_FREQ, SHOWID_FREQ,
              0, state.Frequencies - 1, state.FreqSelected,
              msgOptFrequency, getFreq(), options_domain),
          LAYOUT_AddChild, l[1] = OptionSlider(ACTID_CHANNELS, SHOWID_CHANNELS,
              1, state.Channels, state.ChannelsSelected,
              msgOptChannels, getChannels(), options_domain),
          LAYOUT_AddChild, l[2] = OptionSlider(ACTID_OUTVOL, SHOWID_OUTVOL,
              0, state.OutVols - 1, state.OutVolSelected,
              msgOptVolume, getOutVol(), options_domain),
          LAYOUT_AddChild, l[3] = OptionSlider(ACTID_MONVOL, SHOWID_MONVOL,
              0, state.MonVols - 1, state.MonVolSelected,
              msgOptMonitor, getMonVol(), options_domain),
          LAYOUT_AddChild, l[4] = OptionSlider(ACTID_GAIN, SHOWID_GAIN,
              0, state.Gains - 1, state.GainSelected,
              msgOptGain, getGain(), options_domain),
          LAYOUT_AddChild, l[5] = OptionSlider(ACTID_INPUT, SHOWID_INPUT,
              0, state.Inputs - 1, state.InputSelected,
              msgOptInput, getInput(), options_domain),
          LAYOUT_AddChild, l[6] = OptionSlider(ACTID_OUTPUT, SHOWID_OUTPUT,
              0, state.Outputs - 1, state.OutputSelected,
              msgOptOutput, getOutput(), options_domain),

        LayoutEnd,

        LAYOUT_AddChild, ar[ACTID_PLAY] = ButtonObject,
          GA_Text,                  msgButtonPlay,
        ButtonEnd,

      LayoutEnd,
      CHILD_WeightedHeight, 0,

    LayoutEnd,

/* PAGE 2 */
    PAGE_Add, HLayoutObject,
      LAYOUT_VertAlignment,   LALIGN_CENTER,
      LAYOUT_HorizAlignment,  LALIGN_CENTER,

      LAYOUT_AddChild, VLayoutObject,
        LAYOUT_SpaceOuter,      TRUE,
        LAYOUT_BevelStyle,      BVS_GROUP,
        LAYOUT_Label,           msgGlobalOptions,
        LAYOUT_VertAlignment,   LALIGN_BOTTOM,

        LAYOUT_AddChild, ar[ACTID_DEBUG] = PopUpObject,
          CHOOSER_Labels,       debuglist,
          CHOOSER_Active,       globalprefs.ahigp_DebugLevel,
        ChooserEnd,
        CHILD_Label, LabelObject,
          LABEL_Text,           msgGlobOptDebugLevel,
        LabelEnd,

        LAYOUT_AddChild, ar[ACTID_ECHO] = PopUpObject,
          GA_Disabled,          AHIBase->lib_Version >= 5,
          CHOOSER_Labels,       echolist,
          CHOOSER_Active,       (globalprefs.ahigp_DisableEcho ? 2 : 0) |
                                (globalprefs.ahigp_FastEcho    ? 1 : 0),
        ChooserEnd,
        CHILD_Label, LabelObject,
          LABEL_Text,           msgGlobOptEcho,
        LabelEnd,

        LAYOUT_AddChild, ar[ACTID_SURROUND] = PopUpObject,
          GA_Disabled,          AHIBase->lib_Version >= 5,
          CHOOSER_Labels,       surroundlist,
          CHOOSER_Active,       globalprefs.ahigp_DisableSurround,
        ChooserEnd,
        CHILD_Label, LabelObject,
          LABEL_Text,           msgGlobOptSurround,
        LabelEnd,

        LAYOUT_AddChild, ar[ACTID_CLIPMV] = PopUpObject,
          GA_Disabled,          AHIBase->lib_Version >= 5,
          CHOOSER_Labels,       clipMVlist,
          CHOOSER_Active,       globalprefs.ahigp_ClipMasterVolume,
        ChooserEnd,
        CHILD_Label, LabelObject,
          LABEL_Text,           msgGlobOptMasterVol,
        LabelEnd,

#ifndef __AMIGAOS4__
        LAYOUT_AddChild, ar[ACTID_CPULIMIT] = IntegerObject,
          INTEGER_MaxChars,     3,
          INTEGER_MinVisible,   3,
          INTEGER_Minimum,      0,
          INTEGER_Maximum,      100,
          INTEGER_Number,       (globalprefs.ahigp_MaxCPU * 100 + 32768) >> 16,
          INTEGER_Arrows,       TRUE,
        IntegerEnd,
#else
        LAYOUT_AddChild, ar[ACTID_CPULIMIT] = SliderObject,
          SLIDER_Orientation,   SLIDER_HORIZONTAL,
          SLIDER_Min,           0,
          SLIDER_Max,           100,
          SLIDER_Level,         (globalprefs.ahigp_MaxCPU * 100 + 32768) >> 16,
          SLIDER_LevelFormat,   msgPercentFmt,
          SLIDER_LevelPlace,    PLACETEXT_IN,
          SLIDER_LevelJustify,  SLJ_CENTER,
          SLIDER_LevelMaxLen,   strlen(cpulimit_domain),
          SLIDER_LevelDomain,   cpulimit_domain,
        SliderEnd,
#endif
        CHILD_Label, LabelObject,
          LABEL_Text,           msgGlobOptCPULimit,
        LabelEnd,

#ifndef __AMIGAOS4__
        LAYOUT_AddChild, ar[ACTID_ACTIME] = IntegerObject,
          GA_Disabled,          AHIBase->lib_Version <= 4,
          INTEGER_MaxChars,     3,
          INTEGER_MinVisible,   3,
          INTEGER_Minimum,      0,
          INTEGER_Maximum,      100,
          INTEGER_Number,       (globalprefs.ahigp_AntiClickTime * 1000 + 32768) >> 16,
          INTEGER_Arrows,       TRUE,
        IntegerEnd,
#else
        LAYOUT_AddChild, ar[ACTID_ACTIME] = SliderObject,
          GA_Disabled,          AHIBase->lib_Version <= 4,
          SLIDER_Orientation,   SLIDER_HORIZONTAL,
          SLIDER_Min,           0,
          SLIDER_Max,           100,
          SLIDER_Level,         (globalprefs.ahigp_AntiClickTime * 1000 + 32768) >> 16,
          SLIDER_LevelFormat,   msgACTimeFmt,
          SLIDER_LevelPlace,    PLACETEXT_IN,
          SLIDER_LevelJustify,  SLJ_CENTER,
          SLIDER_LevelMaxLen,   strlen(actime_domain),
          SLIDER_LevelDomain,   actime_domain,
        SliderEnd,
#endif
        CHILD_Label, LabelObject,
          LABEL_Text,           msgGlobOptACTime,
        LabelEnd,

        LAYOUT_AddChild, ar[ACTID_SCALEMODE] = ChooserObject,
          GA_Disabled,          AHIBase->lib_Version <= 4,
          CHOOSER_PopUp,        TRUE,
          CHOOSER_Labels,       scalelist,
          CHOOSER_Active,       globalprefs.ahigp_ScaleMode,
        ChooserEnd,
        CHILD_Label, LabelObject,
          LABEL_Text,           msgOptScalemode,
        LabelEnd,

      LayoutEnd,
      CHILD_WeightedHeight, 0,
      CHILD_WeightedWidth, 0,
    LayoutEnd,

  PageEnd;

  if(ar[ACTID_PAGE] != NULL) {
    /* Line up the labels of the option sliders */
    for(i = 0; i < 7; i++) {
      SetAttrs( l[i], LAYOUT_AlignLabels, l[(i + 1) % 7], TAG_DONE);
    }
  }

  AppPort = CreateMsgPort();

  /* The icon for the iconified window: SYS:Prefs/AHI.info when installed,
     else a default tool icon (GetDiskObjectNew() fails for a missing file) */
  AppIcon = GetDiskObjectNew("PROGDIR:AHI");
  if(AppIcon == NULL) {
    AppIcon = GetDefDiskObject(WBTOOL);
  }

  if (ar[ACTID_PAGE] == NULL || AppPort == NULL || AppIcon == NULL) {
    UnlockPubScreen(NULL, screen);
    Printf((char *) msgTextNoWindow);
    Printf("\n");
    return FALSE;
  }

  AppIcon->do_CurrentX = NO_ICON_POSITION;
  AppIcon->do_CurrentY = NO_ICON_POSITION;

  WO_Window = WindowObject,
    WA_PubScreen,           screen,
    WA_Title,               msgTextProgramName,
    WA_CloseGadget,         TRUE,
    WA_DepthGadget,         TRUE,
    WA_DragBar,             TRUE,
    WA_Activate,            TRUE,
    WA_SizeGadget,          TRUE,
    WA_SizeBBottom,         TRUE,
    WA_NewLookMenus,        TRUE,
    WA_SmartRefresh,        TRUE,
    /* Room for the mode names; the layout's minimum wins on small screens */
    WA_InnerWidth,          min(500, screen->Width - 32),
    WA_InnerHeight,         min(400, screen->Height - screen->BarHeight - 32),

    WINDOW_MenuStrip,       Menu,
    WINDOW_Position,        WPOS_CENTERSCREEN,
    WINDOW_GadgetUserData,  WGUD_HOOK,
    WINDOW_MenuUserData,    WGUD_IGNORE,
    WINDOW_IDCMPHook,       &IDCMPhook,
    WINDOW_IDCMPHookBits,   IDCMP_RAWKEY,
    WINDOW_AppPort,         AppPort,
    WINDOW_IconifyGadget,   TRUE,
    WINDOW_IconTitle,       msgTextProgramName,
    WINDOW_Icon,            AppIcon,
    WINDOW_IconNoDispose,   TRUE,

    WINDOW_Layout, VLayoutObject,
      LAYOUT_SpaceOuter,    TRUE,
      LAYOUT_DeferLayout,   TRUE,
      

/* TABS */
      LAYOUT_AddChild, ar[LAYOUT_PAGE] = VLayoutObject,
        LAYOUT_AddChild, ar[ACTID_TABS] = ClickTabObject,
          CLICKTAB_Labels,      pagelist,
          CLICKTAB_Current,     0L,
          (TabPages ? CLICKTAB_PageGroup : TAG_IGNORE), ar[ACTID_PAGE],
        ClickTabEnd,
        (TabPages ? TAG_IGNORE : CHILD_WeightedHeight), 0,
        (TabPages ? TAG_IGNORE : LAYOUT_AddChild), ar[ACTID_PAGE],
      LayoutEnd,

/* BUTTONS */
      LAYOUT_AddChild, HLayoutObject,
        LAYOUT_EvenSize, TRUE,

        LAYOUT_AddChild, ar[ACTID_SAVE] = ButtonObject,
          GA_Text,              msgButtonSave,
        ButtonEnd,
        CHILD_WeightedHeight, 0,

        LAYOUT_AddChild, ar[ACTID_USE] = ButtonObject,
          GA_Text,              msgButtonUse,
        ButtonEnd,
        CHILD_WeightedHeight, 0,

        LAYOUT_AddChild, ar[ACTID_QUIT] = ButtonObject,
          GA_Text,              msgButtonCancel,
        ButtonEnd,
        CHILD_WeightedHeight, 0,

      LayoutEnd,
      CHILD_WeightedHeight, 0,

    LayoutEnd,
  WindowEnd;

  if(WO_Window) {
    for(i = 0; i < ACTID_COUNT; i++) {
      if(Window_Objs[i] != NULL) {
        SetAttrs(Window_Objs[i], GA_ID,        i,
                                 GA_RelVerify, TRUE, 
                                 TAG_DONE);
      }
    }
    Window = (struct Window *) RA_OpenWindow(WO_Window);
  }

  UnlockPubScreen(NULL, screen);

  if(Window == NULL) {
    Printf((char *) msgTextNoWindow);
    Printf("\n");
    return FALSE;
  }

  openreq = GetFileObject,
    GETFILE_TitleText,     msgTextProgramName,
    GETFILE_RejectIcons,   TRUE,
    GETFILE_Drawer,        "SYS:Prefs/Presets",
  EndObject;

  savereq = GetFileObject,
    GETFILE_TitleText,     msgTextProgramName,
    GETFILE_RejectIcons,   TRUE,
    GETFILE_Drawer,        "SYS:Prefs/Presets",
    GETFILE_DoSaveMode,    TRUE,
  EndObject;

  if((openreq == NULL) || (savereq == NULL)) {
    Printf((char *) msgTextNoFileRequester);
    Printf("\n");
    return FALSE;
  }

  // Update the checkmark for "Create Icons?"
  {
    struct MenuItem *item;

    ClearMenuStrip(Window);

    item = FindMenuItem(ACTID_ICONS);

    if(item) {
      if(SaveIcons)
        item->Flags |= CHECKED;
      else
        item->Flags &= ~CHECKED;
    }
    ResetMenuStrip(Window, Menu);
  }

  GUINewUnit();
  return TRUE;
}


/******************************************************************************
**** Call to close the window *************************************************
******************************************************************************/

void CloseGUI(void) {

  if(savereq) DisposeObject(savereq);
  if(openreq) DisposeObject(openreq);

  savereq   = NULL;
  openreq   = NULL;

  if(WO_Window) {
    DisposeObject(WO_Window);
  }
  else if(Window_Objs[ACTID_PAGE]) {
    /* Not attached to a window yet */
    DisposeObject(Window_Objs[ACTID_PAGE]);
  }

  WO_Window = NULL;
  Window    = NULL;
  memset(Window_Objs, 0, sizeof(Window_Objs));

  if(AppIcon) FreeDiskObject(AppIcon);
  if(AppPort) DeleteMsgPort(AppPort);

  AppIcon   = NULL;
  AppPort   = NULL;

  /* Dynamic */
  if(unitlist)     FreeChooserLabels(unitlist);
  if(modelist)     FreeBrowserNodes(modelist);
  if(infolist)     FreeBrowserNodes2(infolist);

  /* Static */
  if(pagelist)     FreeClickTabs(pagelist);
  if(debuglist)    FreeChooserLabels(debuglist);
  if(echolist)     FreeChooserLabels(echolist);
  if(surroundlist) FreeChooserLabels(surroundlist);
  if(clipMVlist)   FreeChooserLabels(clipMVlist);
  if(scalelist)    FreeChooserLabels(scalelist);

  unitlist = modelist = infolist =
  pagelist = debuglist = echolist = surroundlist = clipMVlist = scalelist = NULL;

  if(Menu) FreeMenus(Menu);

  Menu = NULL;

  if(vi) FreeVisualInfo(vi);

  vi = NULL;

  if(infotext) FreeVec(infotext);

  infotext = NULL;

#ifndef __AMIGAOS4__
  {
    int i;

    for(i = CLASS_COUNT - 1; i >= 0; i--) {
      CloseLibrary(*ClassLibraries[i].base);
      *ClassLibraries[i].base = NULL;
    }
  }
#endif
}



/******************************************************************************
**** Handles the input events *************************************************
******************************************************************************/

void EventLoop(void) {
  ULONG signal  = 0, rc;
  WORD  code;
  BOOL  running = TRUE;

  GetAttr( WINDOW_SigMask, WO_Window, &signal );
  if(signal) {
    do {
      if(Wait(signal | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C ) {
        running=FALSE;
      }

      while (( rc = RA_HandleInput( WO_Window, &code)) != WMHI_LASTMSG) {

        switch(rc & WMHI_CLASSMASK) {

          case WMHI_CLOSEWINDOW:
            running=FALSE;
            break;

          case WMHI_ICONIFY:
            RA_Iconify(WO_Window);
            Window = NULL;
            break;

          case WMHI_UNICONIFY:
            Window = RA_OpenWindow(WO_Window);
            break;

          case WMHI_GADGETUP:
          case WMHI_MENUPICK:
          {

            if((rc & WMHI_CLASSMASK) == WMHI_MENUPICK) {
              struct MenuItem *mi;
              
              mi = ItemAddress(Menu, rc & WMHI_MENUMASK);
              
              if(mi) {
                rc = (ULONG) GTMENUITEM_USERDATA(mi);
              }
            }


            switch( rc & WMHI_GADGETMASK) {

              case ACTID_OPEN:
              {
                if(DoMethod( openreq, GFILE_REQUEST, Window ) != 0) {
                  char *file = NULL;
    
                  GetAttr( GETFILE_FullFile, openreq, (ULONG *) &file);
                  NewSettings(file);
                  GUINewSettings();
                }
                break;
              }
    
              case ACTID_SAVEAS:
              {
                FillUnit();
                ReadGlobalPrefs();
                if(DoMethod( savereq, GFILE_REQUEST, Window ) != 0) {
                  char *file = NULL;
    
                  GetAttr( GETFILE_FullFile, savereq, (ULONG *) &file);
                  SaveSettings(file, UnitList);
                  if(SaveIcons) {
                    WriteIcon(file);
                  }
                }
                break;
              
              }
              
              case ACTID_ABOUT:
              {
                APTR args[] = { "",
                                (APTR) msgTextProgramName,
                                "1996-2005 Martin Blom" };

                ReqA(msgButtonOK, msgTextCopyright, args);
                break;
              }

              case ACTID_SAVE:
                FillUnit();
                ReadGlobalPrefs();
                SaveSettings(ENVFILE, UnitList);
                SaveSettings(ENVARCFILE, UnitList);
                running=FALSE;
                break;
    
              case ACTID_USE:
                FillUnit();
                ReadGlobalPrefs();
                SaveSettings(ENVFILE, UnitList);
                running=FALSE;
                break;
    
              case ACTID_QUIT:
                running=FALSE;
                break;
    
              case ACTID_DEFAULT:
                SetAttrs( WO_Window, WA_BusyPointer, TRUE, TAG_DONE);
                NewSettings(NULL);    // This is VERY slow!!
                SetAttrs( WO_Window, WA_BusyPointer, FALSE, TAG_DONE);
                GUINewSettings();
                break;
    
              case ACTID_LASTSAVED:
                NewSettings(ENVARCFILE);
                GUINewSettings();
                break;
    
              case ACTID_RESTORE:
                NewSettings(args.from);
                GUINewSettings();
                break;

              case ACTID_ICONS:
              {
                struct MenuItem *item;
    
                item = FindMenuItem(ACTID_ICONS);
    
                if(item) {
                  if(item->Flags & CHECKED)
                    SaveIcons = TRUE;
                  else
                    SaveIcons = FALSE;
                }
                break;
              }

              case ACTID_HELP:
                ShowHelp("AHI");
                break;

              case ACTID_GUIDE:
                ShowHelp("MAIN");
                break;

              case ACTID_HELPINDEX:
                ShowHelp("Concept Index");
                break;

              case ACTID_TABS:
              {
                ULONG page = 0;

                if(!TabPages) {
                  GetAttr( CLICKTAB_Current, Window_Objs[ACTID_TABS], &page);
                  SelectPage(page);
                }
                break;
              }

              case ACTID_UNIT:
              {
                ULONG unit = 0;

                GetAttr( CHOOSER_Active, Window_Objs[ACTID_UNIT], &unit);
                FillUnit();
                NewUnit(unit);
                GUINewUnit();
                break;
              }
    
              case ACTID_MODE:
              {
                LONG mode = -1;

                GetAttr( LISTBROWSER_Selected, Window_Objs[ACTID_MODE],
                         (ULONG *) &mode);
                if(mode != state.ModeSelected) {
                  FillUnit();
                  NewMode(mode);
                  GUINewMode();
                }
                break;
              }

              case ACTID_PLAY:
              {
                struct UnitNode *unit;

                FillUnit();
                unit = (struct UnitNode *) GetNode( state.UnitSelected, UnitList );

                PlaySound( &unit->prefs );
                break;
              }

              case ACTID_DEBUG:
              case ACTID_SURROUND:
              case ACTID_ECHO:
              case ACTID_CPULIMIT:
              case ACTID_CLIPMV:
              case ACTID_ACTIME:
              case ACTID_SCALEMODE:
                ReadGlobalPrefs();
                break;
            } /* switch(GADGETMASK) */
          }
        } /* switch(CLASSMASK) */
      } /* HandleInput */
    } while(running);
  }
}
