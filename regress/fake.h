/* Host stand-ins for the system, AHI and driver calls. run.sh includes this
   before every source file; the functions are in fake.c and in the tests. */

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

extern struct Library *TimerBase, *LocaleBase;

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

/* fake.c */

extern int failed, live, left;
int got(void);

#define CHECK(c) \
  do { if(!(c)) { printf("    line %d: %s\n", __LINE__, #c); failed = 1; } } while(0)

/* In every test */

extern const struct Test { const char *name; void (*func)(void); } tests[];
void setup(void);
