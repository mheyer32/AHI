#include <stdio.h>
#include <string.h>
#include "Device/ahi_def.h"
#include <proto/exec.h>
#include <exec/execbase.h>
#include "Device/gateway.h"

struct Device *TimerBase;
ULONG FixtureTick, FixtureClockCalls;
extern void FixtureReadEClock(void);
extern void CheckTimerRegisters(APTR entry, APTR ac, ULONG *registers);

static unsigned checks;

static int call_timer(struct AHIPrivAudioCtrl *ac, APTR entry, int post, UWORD result)
{
  ULONG registers[17];
  unsigned i;
  registers[0] = registers[16] = 0xabadcafe;
  CheckTimerRegisters(entry, ac, registers + 1);
  if(registers[0] != 0xabadcafe || registers[16] != 0xabadcafe ||
     (!post && registers[1] != result))
  {
    printf("FAIL timer return/canary post%d expected%u actual%lu\n",
           post, result, registers[1]);
    return 1;
  }
  for(i = post ? 0 : 1; i < 15; ++i)
  {
    ULONG expected = i < 8 ? 0x5d000000 + i :
                     i == 10 ? (ULONG)ac : 0x5a000000 + i - 8;
    if(registers[i + 1] != expected)
    {
      printf("FAIL timer register post%d index%u expected%lx actual%lx\n",
             post, i, expected, registers[i + 1]);
      return 1;
    }
  }
  ++checks;
  return 0;
}

static int pre(struct AHIPrivAudioCtrl *ac, ULONG entry, ULONG exit,
               ULONG tick, UWORD maximum, UWORD used, UWORD result)
{
  ac->ahiac_Timer.EntryTime.ev_lo = entry;
  ac->ahiac_Timer.ExitTime.ev_lo = exit;
  ac->ahiac_MaxCPU = maximum;
  FixtureTick = tick;
  FixtureClockCalls = 0;
  if(call_timer(ac, (APTR)PreTimerPreserveAllRegs, 0, result) ||
     FixtureClockCalls != 1 ||
     ac->ahiac_Timer.EntryTime.ev_lo != tick || ac->ahiac_UsedCPU != used)
  {
    printf("FAIL timer accounting entry%lu exit%lu tick%lu used%u expected%u\n",
           entry, exit, tick, ac->ahiac_UsedCPU, used);
    return 1;
  }
  return 0;
}

int main(void)
{
  struct AHIPrivAudioCtrl ac;
  union { ULONG align[32]; UBYTE bytes[128]; } timer;
  ULONG address = (ULONG)FixtureReadEClock;
  memset(&ac, 0, sizeof ac);
  memset(&timer, 0, sizeof timer);
  timer.bytes[0] = 0x4e;
  timer.bytes[1] = 0xf9;
  memcpy(timer.bytes + 2, &address, sizeof address);
  CacheClearU();
  TimerBase = (struct Device *)(timer.bytes + 60);

  /* Normal mixing, overload skip, and recovery use the actual native thunks. */
  if(pre(&ac, 1000, 1200, 2000, 128, 51, 0)) return 20;
  FixtureTick = 2600;
  FixtureClockCalls = 0;
  if(call_timer(&ac, (APTR)PostTimerPreserveAllRegs, 1, 0) || FixtureClockCalls != 1 ||
     ac.ahiac_Timer.ExitTime.ev_lo != 2600) return 20;
  if(pre(&ac, ac.ahiac_Timer.EntryTime.ev_lo,
         ac.ahiac_Timer.ExitTime.ev_lo, 3000, 128, 153, 1)) return 20;
  FixtureTick = 3050;
  if(call_timer(&ac, (APTR)PostTimerPreserveAllRegs, 1, 0)) return 20;
  if(pre(&ac, ac.ahiac_Timer.EntryTime.ev_lo,
         ac.ahiac_Timer.ExitTime.ev_lo, 4000, 128, 12, 0)) return 20;

  if(pre(&ac, 4000, 4010, 4000, 0, 12, 0) ||
     pre(&ac, 0xffffff00, 0xffffff80, 0x100, 64, 64, 0) ||
     pre(&ac, 0xffffff00, 0xffffff80, 0x100, 63, 64, 1) ||
     pre(&ac, 1, 0x01000000, 2, 0xff00, 0xff00, 0) ||
     pre(&ac, 1, 0x01000000, 2, 0xfeff, 0xff00, 1)) return 20;

  /* Disabled-limit entries must preserve the ABI without reading the clock. */
  FixtureClockCalls = 0;
  if(call_timer(&ac, (APTR)NoTimer, 0, 0) ||
     call_timer(&ac, (APTR)(NoTimer + 1), 1, 0) || FixtureClockCalls ||
     ac.ahiac_Timer.EntryTime.ev_lo != 2 ||
     ac.ahiac_Timer.ExitTime.ev_lo != 0x01000000 ||
     ac.ahiac_UsedCPU != 0xff00) return 20;

  TimerBase = NULL;
  FixtureClockCalls = 0;
  if(call_timer(&ac, (APTR)PreTimerPreserveAllRegs, 0, 0) ||
     call_timer(&ac, (APTR)PostTimerPreserveAllRegs, 1, 0) || FixtureClockCalls ||
     ac.ahiac_Timer.EntryTime.ev_lo != 2 ||
     ac.ahiac_Timer.ExitTime.ev_lo != 0x01000000 ||
     ac.ahiac_UsedCPU != 0xff00) return 20;
  printf("CPU attention %04x\n", SysBase->AttnFlags);
  printf("PASS timertest %u native ABI/outcome comparisons\n", checks);
  return 0;
}
