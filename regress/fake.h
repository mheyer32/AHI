/* Host stand-ins for the system, AHI and driver calls of the unit code.
   run.sh includes this before every source file; the functions are in
   test_devcommands.c. */

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <exec/types.h>

struct EClockVal { ULONG ev_hi, ev_lo; };       /* instead of devices/timer.h */
typedef struct timeval TimeVal_Type;

#include <devices/ahi.h>
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <libraries/ahi_sub.h>
#include <libraries/iffparse.h>

extern struct Library *TimerBase;

APTR AllocVec(ULONG size, ULONG flags);
struct Task *FindTask(APTR name);
struct Message *GetMsg(struct MsgPort *port);
ULONG HookEntry();
struct Node *RemHead(struct List *list);
struct Node *RemTail(struct List *list);

struct IFFHandle *AllocIFF(void);
struct CollectionItem *FindCollection(struct IFFHandle *iff, LONG type, LONG id);
struct StoredProperty *FindProp(struct IFFHandle *iff, LONG type, LONG id);

struct AHIAudioCtrl *AHI_AllocAudioA(struct TagItem *tags);
struct TagItem *NextTagItem(struct TagItem **tags);

#define TAGS(...) ((struct TagItem *) (ULONG []) { __VA_ARGS__ })

#define AHI_AllocAudio(...)           AHI_AllocAudioA(TAGS(__VA_ARGS__))
#define AHI_ControlAudio(a, ...)      AHI_ControlAudioA(a, TAGS(__VA_ARGS__))
#define AHI_GetAudioAttrs(i, a, ...)  AHI_GetAudioAttrsA(i, a, TAGS(__VA_ARGS__))
#define AHI_Play(a, ...)              AHI_PlayA(a, TAGS(__VA_ARGS__))
