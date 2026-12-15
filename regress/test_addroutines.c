/* The 68k add routines with a silent sound (both volumes 0).

   They don't mix then, but they must return the same count and leave Dst and
   Offset where the same call with volume leaves them. A sound that is silent
   on the left side only must still be heard on the right.

   run.sh links this with addroutines_68k.s and runs it under vamos. */

#include <stdio.h>
#include <string.h>

#include "addroutines.h"

#define SAMPLES 100
#define LOUD    0x10000

#define ROUTINE(name, right) \
  { #name, name, FALSE, right }, { #name "B", name##B, TRUE, right }

static const struct
{
  const char *name;
  ADDFUNC    *func;
  BOOL        backwards;
  BOOL        right;            /* uses ScaleRight */
} routines[] =
{
  ROUTINE(AddByteMono, FALSE),      ROUTINE(AddByteStereo, TRUE),
  ROUTINE(AddBytesMono, TRUE),      ROUTINE(AddBytesStereo, TRUE),
  ROUTINE(AddWordMono, FALSE),      ROUTINE(AddWordStereo, TRUE),
  ROUTINE(AddWordsMono, TRUE),      ROUTINE(AddWordsStereo, TRUE),
  ROUTINE(AddLofiByteMono, FALSE),  ROUTINE(AddLofiByteStereo, TRUE),
  ROUTINE(AddLofiBytesMono, TRUE),  ROUTINE(AddLofiBytesStereo, TRUE),
  ROUTINE(AddLofiWordMono, FALSE),  ROUTINE(AddLofiWordStereo, TRUE),
  ROUTINE(AddLofiWordsMono, TRUE),  ROUTINE(AddLofiWordsStereo, TRUE)
};

/* The routines use the upper 16 bits of the fractions */
static const Fixed64 adds[]   = { 0x080000000LL, 0x15EB80000LL, 0x2E6660000LL };
static const Fixed64 starts[] = { 0x040000000LL, 0x0FFFFFFFFLL };

static BYTE src[500 * 4];
static LONG out[SAMPLES * 2];

struct result { LONG count, bytes; Fixed64 offset; };

static struct result mix(ADDFUNC *func, LONG left, LONG right,
                         Fixed64 offset, Fixed64 add)
{
  struct result r;
  LONG  startl = 0, startr = 0;
  void *dst = out;

  memset(out, 0, sizeof(out));
  r.count  = func(SAMPLES, left, right, &startl, &startr, src, &dst, -1, add, &offset, FALSE);
  r.bytes  = (char *) dst - (char *) out;
  r.offset = offset;
  return r;
}

static int rc = 0;

static void report(const char *name, int bad)
{
  printf("%s\n  %s\n", name, bad ? "FAIL" : "PASS");
  if(bad) rc = 20;
}

int main(void)
{
  int i, j, k, dst_bad = 0, offset_bad = 0, right_bad = 0;

  memset(src, 100, sizeof(src));

  for(i = 0; i < sizeof(routines) / sizeof(routines[0]); i++)
  {
    int bad = 0;

    for(j = 0; j < 3; j++)
    {
      for(k = 0; k < 2; k++)
      {
        Fixed64 offset = ((Fixed64) (routines[i].backwards ? 400 : 10) << 32) | starts[k];
        struct result loud   = mix(routines[i].func, LOUD, LOUD, offset, adds[j]);
        struct result silent = mix(routines[i].func, 0, 0, offset, adds[j]);

        if(loud.count != silent.count || loud.bytes != silent.bytes) bad |= 1;
        if(loud.offset != silent.offset) bad |= 2;
      }
    }

    if(routines[i].right)
    {
      mix(routines[i].func, 0, LOUD, (Fixed64) 200 << 32, adds[0]);
      for(j = 0; j < SAMPLES * 2 && out[j] == 0; j++);
      if(j == SAMPLES * 2) bad |= 4;
    }

    if(bad) printf("    %s:%s%s%s\n", routines[i].name, bad & 1 ? " Dst" : "",
                   bad & 2 ? " Offset" : "", bad & 4 ? " right side" : "");
    dst_bad    |= bad & 1;
    offset_bad |= bad & 2;
    right_bad  |= bad & 4;
  }

  report("silence moves Dst like sound",    dst_bad);
  report("silence moves Offset like sound", offset_bad);
  report("right side heard when left is 0", right_bad);
  return rc;
}
