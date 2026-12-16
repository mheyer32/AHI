/* The 68k add routines.

   With a silent sound (both volumes 0) they don't mix, but they must return the
   same count and leave Dst and Offset where the same call with volume leaves
   them. A sound that is silent on the left side only must still be heard on the
   right. The LoFi routines must do the same as the HiFi ones, in 16 bits.

   run.sh links this with addroutines_68k.s and runs it under vamos. */

#include <stdio.h>
#include <stdlib.h>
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
  /* 16 HiFi, then the same 16 LoFi */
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
static BOOL stop;               /* StopAtZero */

struct result { LONG count, bytes; Fixed64 offset; };

static struct result mix(ADDFUNC *func, LONG left, LONG right,
                         Fixed64 offset, Fixed64 add)
{
  struct result r;
  LONG  startl = 0, startr = 0;
  void *dst = out;

  memset(out, 0, sizeof(out));
  r.count  = func(SAMPLES, left, right, &startl, &startr, src, &dst, -1, add, &offset, stop);
  r.bytes  = (char *) dst - (char *) out;
  r.offset = offset;
  return r;
}

/* The last two words, with volumes that don't fit 8 or 15 bits */
static int volume_bad(int lofi)
{
  WORD hifi[2];
  int  n, bad = 0;

  for(stop = 0; stop < 2; stop++)
  {
    n = mix(routines[lofi - 16].func, 0x8480, 0x9000, (Fixed64) 200 << 32, adds[0]).bytes / 4;
    hifi[0] = out[n - 2] >> 16;
    hifi[1] = out[n - 1] >> 16;
    n = mix(routines[lofi].func, 0x8480, 0x9000, (Fixed64) 200 << 32, adds[0]).bytes / 2;
    if(abs(((WORD *) out)[n - 2] - hifi[0]) > 1 || abs(((WORD *) out)[n - 1] - hifi[1]) > 1) bad = 8;
  }
  stop = FALSE;
  return bad;
}

/* One side changes its sign at frame 230, the other is always negative. HiFi
   interpolates, so it can stop a little earlier. */
static int stop_bad(int lofi)
{
  const char *name = routines[lofi].name;
  int size  = strstr(name, "Word") ? 2 : 1;
  int sides = strstr(name, "Bytes") || strstr(name, "Words") ? 2 : 1;
  Fixed64 offset = (Fixed64) (routines[lofi].backwards ? 260 : 200) << 32;
  int side, i, count, bad = 0;

  stop = TRUE;
  for(side = 0; side < sides; side++)
  {
    for(i = 0; i < sizeof(src); i++)
    {
      int sample = i / size;
      src[i] = sample % sides == side && sample / sides < 230 ? 100 : -100;
    }
    count = mix(routines[lofi - 16].func, LOUD, LOUD, offset, adds[0]).count;
    if(count == SAMPLES || abs(mix(routines[lofi].func, LOUD, LOUD, offset, adds[0]).count - count) > 2) bad = 16;
  }
  stop = FALSE;
  memset(src, 100, sizeof(src));
  return bad;
}

static int rc = 0;

static void report(const char *name, int bad)
{
  printf("%s\n  %s\n", name, bad ? "FAIL" : "PASS");
  if(bad) rc = 20;
}

int main(void)
{
  int i, j, k, all_bad = 0;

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

    if(i >= 16) bad |= volume_bad(i) | stop_bad(i);

    if(bad) printf("    %s:%s%s%s%s%s\n", routines[i].name, bad & 1 ? " Dst" : "",
                   bad & 2 ? " Offset" : "", bad & 4 ? " right side" : "",
                   bad & 8 ? " volume" : "", bad & 16 ? " zero" : "");
    all_bad |= bad;
  }

  report("silence moves Dst like sound",    all_bad & 1);
  report("silence moves Offset like sound", all_bad & 2);
  report("right side heard when left is 0", all_bad & 4);
  report("LoFi volume like HiFi",           all_bad & 8);
  report("LoFi stops at zero like HiFi",    all_bad & 16);
  return rc;
}
