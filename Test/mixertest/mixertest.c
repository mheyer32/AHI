/* Narrow native regression: compare cached mixing with the CPU's ordinary
   backend. Include the implementation to exercise its private dispatcher. */
#define AHI_MIXERTABLE_REFERENCE
#define AHIAllocVec FixtureAllocVec
#define AHIFreeVec FixtureFreeVec
#include "../../Device/mixer.c"
#include <stdio.h>
#include <stdlib.h>

/* 16-bit sources to stereo output have helpers on every 68k build. */
#if defined(AHI_MIX_WORD_MULS) || defined(AHI_MIX_LONG_MULS)
#define MIX_WORD_HELPERS 1
#endif

#if defined(__mc68020__) || defined(__mc68030__) || \
    defined(__mc68040__) || defined(__mc68060__)
# define NATIVE_ASSEMBLY 1  /* addroutines_68k.s supplies the add routines */
#else
# define NATIVE_ASSEMBLY 0  /* the portable C add routines do */
#endif

static struct AHIMixTable cache[2];
static UBYTE source[4096];
static UWORD original[1100], optimized[1100], reference[1100];
static unsigned checks;

static int segment_tests(void)
{
  static const LONG gains[] = {0, 1, 255, 256, 257, 0x17f, 0x180,
                               32768, 65536, -1, -256, 0x7fff00,
                               0x800000, 0x800100, 0x7fffffff,
                               (LONG)0x80000000UL};
  static const ULONG fractions[] = {0, 1, 0x12345678, 0x8000ffff,
                                    0xffffabcd, 0x6000abcd, 0xb9f01234};
  static const LONG counts[] = {1, 2, 63, 256, 512};
  struct AHIPrivAudioCtrl ac;
  struct AHIChannelData channel;
  unsigned g, r, f, n, direction, stop, split, overwrite, i;
  memset(&ac, 0, sizeof ac);
  ac.ahiac_MixTables = cache;
  ac.ac.ahiac_Channels = 1;
  ac.ahiac_WetOrDry = AHIEDM_WET;
  for(i = 0; i < sizeof source; ++i) source[i] = (UBYTE)i;

  for(g = 0; g < sizeof gains / sizeof gains[0]; ++g)
  for(r = 0; r < sizeof gains / sizeof gains[0]; ++r)
  for(f = 0; f < sizeof fractions / sizeof fractions[0]; ++f)
  for(n = 0; n < sizeof counts / sizeof counts[0]; ++n)
  for(direction = 0; direction < 2; ++direction)
  for(stop = 0; stop < 2; ++stop)
  for(split = 0; split < 2; ++split)
  for(overwrite = 0; overwrite < 3; ++overwrite)
  {
    ADDFUNC *routine = direction ? AddLofiByteStereoB : AddLofiByteStereo;
    Fixed64 offset = ((Fixed64)2048 << 32) | fractions[6-f];
    Fixed64 coffset = offset;
    Fixed64 add = ((Fixed64)(f == 0 ? 1 : (f < 3 ? f : (f == 4 ? 1 : 0)))
                   << 32) | fractions[f];
    LONG start_l = 0x12345678, start_r = 0x76543210;
    void *a = original, *b = optimized, *c = reference;
    LONG remaining = counts[n];
    int use_table = !direction && !stop &&
                    ((WORD)(gains[g] >> 3) != 0 || (WORD)(gains[r] >> 3) != 0);
    /* Each gain pair covers all 256 byte values at unit rate, plus a
       fractional/short segment. Direction, stopping and splitting are
       exercised for both; avoid a redundant full Cartesian rate matrix. */
    if( !(f == 0 && n == 3) &&
        !(f == (g + r) % 7 && n == (g + 2*r) % 5) )
      continue;
    memset(&channel, 0, sizeof channel);
    ac.ahiac_WetList = overwrite ? &channel : NULL;
    ac.ahiac_WetOrDry = overwrite == 2 ? AHIEDM_DRY : AHIEDM_WET;
    channel.cd_AddRoutine = (APTR)routine;
    channel.cd_ScaleLeft = gains[g];
    channel.cd_ScaleRight = gains[r];
    channel.cd_DataStart = source;
    channel.cd_Offset = offset;
    channel.cd_Add = add;
    channel.cd_TempStartPointL = start_l;
    channel.cd_TempStartPointR = start_r;
    for(i = 0; i < 1100; ++i)
      original[i] = optimized[i] = reference[i] =
          overwrite == 1 ? 0 : (UWORD)(0x7ffe + i * 19);
    do
    {
      LONG count = split && remaining > 17 ? 17 : remaining;
      LONG expected = routine(count, gains[g], gains[r], &start_l, &start_r,
                              source, &a, 2048, add, &offset, stop);
      LONG actual;
      if(overwrite == 1 && use_table) memset(b, 0x5a, count * 4);
      actual = AddChannelSamples(&ac, &channel, count, &b, stop,
                                 overwrite == 1 && use_table);
      if(use_table)
      {
        LONG modeled = AddLofiByteStereoTableC(count,
            channel.cd_LeftTable ? channel.cd_LeftTable->samples : NULL,
            channel.cd_RightTable ? channel.cd_RightTable->samples : NULL,
            source, &c, add, &coffset);
        if(modeled != actual || coffset != channel.cd_Offset ||
           (UBYTE *)c - (UBYTE *)reference != (UBYTE *)b - (UBYTE *)optimized ||
           memcmp(reference, optimized, sizeof original))
        {
          printf("FAIL C model g%u r%u f%u n%u split%u\n", g,r,f,n,split);
          return 1;
        }
      }
      if(expected != actual || offset != channel.cd_Offset ||
         (UBYTE *)a - (UBYTE *)original != (UBYTE *)b - (UBYTE *)optimized ||
         start_l != channel.cd_TempStartPointL ||
         start_r != channel.cd_TempStartPointR ||
         memcmp(original, optimized, sizeof original))
      {
        printf("FAIL segment g%u r%u f%u n%u reverse%u stop%u split%u\n",
               g,r,f,n,direction,stop,split);
        return 1;
      }
      ++checks;
      remaining -= actual;
      if(actual < count) break;
    } while(remaining > 0);
  }
  /* The original assembly is not callable with zero samples. The new helper
     must neither read source nor change destination or phase in that case. */
  {
    Fixed64 offset = 0x123456789abcdefLL;
    void *dst = original;
    if(AddLofiByteStereoTable(0, NULL, NULL, NULL, &dst, 0, &offset, 3, NULL) != 0 ||
       WriteLofiByteStereoTable(0, NULL, NULL, NULL, &dst, 0, &offset, 3, NULL) != 0 ||
       dst != original || offset != 0x123456789abcdefLL) return 1;
    ++checks;
  }
  return 0;
}

static int master_tests(void)
{
  static const ULONG types[] = {AHIST_M16S, AHIST_S16S, AHIST_M32S,
                                AHIST_S32S, AHIST_L7_1};
  static const LONG volumes[] = {0,1,15,16,0x100,0x1000,0x8000,0xffff,0x10000,
                                 0x1000f,0x100ff,0x10100,0x20000,0x40000};
  static const LONG values[] = {0,1,-1,4095,4096,-4095,-4096,
                                0x7fffffff,(LONG)0x80000000UL};
  union { LONG l[272]; WORD w[544]; } actual, expected;
  struct AHIPrivAudioCtrl ac;
  unsigned t, v, n, i;
  memset(&ac, 0, sizeof ac);
  for(t = 0; t < 5; ++t)
  for(v = 0; v < sizeof volumes / sizeof volumes[0]; ++v)
  for(n = 0; n < 3; ++n)
  {
    unsigned frames = n == 2 ? 33 : n;
    unsigned words = frames * (t == 4 ? 8 : (t == 1 || t == 3 ? 2 : 1));
    ac.ac.ahiac_BuffType = types[t];
    ac.ac.ahiac_BuffSamples = frames;
    ac.ahiac_SetMasterVolume = volumes[v];
    for(i = 0; i < 272; ++i) actual.l[i] = values[i % 9];
    if(t < 2)
      for(i = 0; i < 544; ++i)
        actual.w[i] = i % 3 == 0 ? -32768 : (i % 3 == 1 ? 32767 : (WORD)(i*97));
    memcpy(&expected, &actual, sizeof actual);
    /* 1.0 leaves the buffer alone. Otherwise each sample is limited to
       what the volume lifts to full scale, then multiplied: 32-bit samples
       and the volume with 8 fractional bits each. */
    for(i = 0; volumes[v] != 0x10000 && i < words; ++i)
    {
      LONG vol = t < 2 ? volumes[v] : volumes[v] >> 8;
      LONG sample = t < 2 ? expected.w[i] : expected.l[i] >> 8;
      LONG max = (LONG)0x7fffffff / (vol > 0 ? vol : 1);
      LONG min = (LONG)0x80000000UL / (vol > 0 ? vol : 1);
      if(sample > max) sample = max;
      if(sample < min) sample = min;
      if(t < 2) expected.w[i] = (sample * vol) >> 16;
      else expected.l[i] = sample * vol;
    }
    DoMasterVolume(&actual, &ac);
    if(memcmp(&actual, &expected, sizeof actual))
    {
      printf("FAIL master type%lu volume%ld frames%u\n", types[t], volumes[v], frames);
      return 1;
    }
    ++checks;
  }
  return 0;
}

static int silence_tests(void)
{
  static ADDFUNC *routines[] = {
    AddLofiByteMono, AddLofiByteStereo, AddLofiBytesMono, AddLofiBytesStereo,
    AddLofiWordMono, AddLofiWordStereo, AddLofiWordsMono, AddLofiWordsStereo,
    AddLofiByteMonoB, AddLofiByteStereoB, AddLofiBytesMonoB, AddLofiBytesStereoB,
    AddLofiWordMonoB, AddLofiWordStereoB, AddLofiWordsMonoB, AddLofiWordsStereoB
  };
  static ADDFUNC *hifi[] = {AddByteMono, AddByteStereo, AddByteMonoB, AddByteStereoB};
  unsigned r, i;
  /* Only the assembly backend promises not to read a silent source. */
  void *silent_source = NATIVE_ASSEMBLY ? NULL : source;
  memset(source, 1, sizeof source);
  for(r = 0; r < 16; ++r)
  {
    unsigned width = (r & 1) ? 2 : 1;
    Fixed64 offset = (Fixed64)32 << 32;
    Fixed64 add = (Fixed64)1 << 32;
    LONG start_l = 0, start_r = 0;
    void *dst = original + 4;
    for(i = 0; i < 1100; ++i) original[i] = 0x5a5a;
    memset(original + 4, 0, 8 * width * sizeof(UWORD));
    if(routines[r](3, 0, 0, &start_l, &start_r, silent_source, &dst,
                   32, add, &offset, FALSE) != 3 ||
       dst != original + 4 + 3*width ||
       offset != (Fixed64)(r < 8 ? 35 : 29) << 32)
    {
      printf("FAIL silent stride/phase %u\n", r);
      return 1;
    }
    if(routines[r](5, 0x10000, 0x10000, &start_l, &start_r, source, &dst,
                   32, add, &offset, FALSE) != 5 ||
       dst != original + 4 + 8*width ||
       offset != (Fixed64)(r < 8 ? 40 : 24) << 32 ||
       original[4 + 3*width] == 0)
    {
      printf("FAIL audible after silence %u\n", r);
      return 1;
    }
    for(i = 0; i < 1100; ++i)
    {
      if((i < 4 || i >= 4 + 8*width) && original[i] != 0x5a5a)
      {
        printf("FAIL silent segment canary %u %u\n", r, i);
        return 1;
      }
      if(i >= 4 && i < 4 + 3*width && original[i] != 0) return 1;
    }
    ++checks;
  }
  for(r = 0; r < 4; ++r)
  {
    unsigned bytes = (r & 1) ? 8 : 4;
    Fixed64 offset = (Fixed64)32 << 32;
    LONG start_l = 0, start_r = 0;
    void *dst = original;
    if(hifi[r](3, 0, 0, &start_l, &start_r, silent_source, &dst,
               32, (Fixed64)1 << 32, &offset, FALSE) != 3 ||
       dst != (UBYTE *)original + 3*bytes ||
       offset != (Fixed64)(r < 2 ? 35 : 29) << 32)
    {
      printf("FAIL HiFi silent stride/phase %u\n", r);
      return 1;
    }
    ++checks;
  }
  return 0;
}

static unsigned allocation_count, fail_allocation, outstanding;
enum MixBackend_t MixBackend = MB_NATIVE;

APTR FixtureAllocVec(ULONG size, ULONG flags)
{
  APTR memory;
  (void)flags;
  if(++allocation_count == fail_allocation) return NULL;
  memory = calloc(1, size);
  if(memory != NULL) ++outstanding;
  return memory;
}

void FixtureFreeVec(APTR memory)
{
  if(memory != NULL)
  {
    --outstanding;
    free(memory);
  }
}

static int allocation_tests(void)
{
  const unsigned failures = 4;
  unsigned failure;
  for(failure = 0; failure < failures; ++failure)
  {
    struct AHIPrivAudioCtrl ac;
    BOOL initialized;
    memset(&ac, 0, sizeof ac);
    ac.ac.ahiac_Channels = 4;
    ac.ac.ahiac_Sounds = 2;
    ac.ac.ahiac_BuffType = AHIST_S16S;
    allocation_count = 0;
    fail_allocation = failure;
    initialized = InitMixroutine(&ac);
    if(initialized != (failure == 0 || failure >= 3)
       || initialized && allocation_count != failures - 1)
    {
      printf("FAIL allocation %u count %u\n", failure, allocation_count);
      return 1;
    }
    if(initialized)
    {
      struct AHIChannelData *cd = ac.ahiac_ChannelDatas;
      LONG l = 0, r = 0;
      Fixed64 phase = 0;
      void *a = original, *b = optimized;
      memset(original, 0, sizeof original);
      memset(optimized, 0, sizeof optimized);
      cd->cd_AddRoutine = (APTR)AddLofiByteStereo;
      cd->cd_ScaleLeft = 0x1200;
      cd->cd_ScaleRight = 0x5600;
      cd->cd_DataStart = source;
      cd->cd_Add = (Fixed64)1 << 32;
      AddLofiByteStereo(8, cd->cd_ScaleLeft, cd->cd_ScaleRight,
                        &l, &r, source, &a, 0, cd->cd_Add, &phase, FALSE);
      if(AddChannelSamples(&ac, cd, 8, &b, FALSE, FALSE) != 8 ||
         cd->cd_Offset != phase || memcmp(original, optimized, sizeof original) ||
         (cd->cd_LeftTable != NULL) != (ac.ahiac_MixTables != NULL))
      {
        printf("FAIL allocation fallback %u\n", failure);
        return 1;
      }
#ifdef MIX_WORD_HELPERS
      /* A 16-bit source mixes alike with its helper and, without the pool,
         with the configured routine. */
      {
        static WORD wide[16] = {300,-300,32767,-32768,9,-9,5,-5};
        struct AHIChannelData *word = &ac.ahiac_ChannelDatas[1];
        LONG wl = 0, wr = 0;
        Fixed64 wphase = 0;
        void *c = original, *d = optimized;

        memset(original, 0, sizeof original);
        memset(optimized, 0, sizeof optimized);
        word->cd_AddRoutine = (APTR)AddLofiWordStereo;
        word->cd_ScaleLeft = 0x1200;
        word->cd_ScaleRight = 0x5600;
        word->cd_DataStart = wide;
        word->cd_Add = (Fixed64)1 << 32;
        AddLofiWordStereo(8, word->cd_ScaleLeft, word->cd_ScaleRight,
                          &wl, &wr, wide, &c, 0, word->cd_Add, &wphase, FALSE);
        if(AddChannelSamples(&ac, word, 8, &d, FALSE, FALSE) != 8 ||
           word->cd_Offset != wphase ||
           memcmp(original, optimized, sizeof original) ||
           word->cd_TableWords != (ac.ahiac_MixTables != NULL))
        {
          printf("FAIL allocation word fallback %u\n", failure);
          return 1;
        }
      }
#endif
    }
    CleanUpMixroutine(&ac);
    if(outstanding != 0 || ac.ahiac_ChannelDatas != NULL ||
       ac.ahiac_SoundDatas != NULL || ac.ahiac_MixTables != NULL)
    {
      printf("FAIL allocation cleanup %u\n", failure);
      return 1;
    }
    ++checks;
  }
  return 0;
}

static int large_count_tests(void)
{
  static const LONG counts[] = {65536, 65537, 262144, 262148};
  static const Fixed64 adds[] = {
    0, 0x40000000LL, 0x100000000LL, 0x200000000LL
  };
  unsigned n, overwrite, rate;
  /* Entries are (sample * gain) >> 5: -1 and -2 for the sample -1 */
  BuildMixTable(cache[0].samples, 32);
  BuildMixTable(cache[1].samples, 64);
  for(n = 0; n < sizeof counts / sizeof counts[0]; ++n)
  for(overwrite = 0; overwrite < 2; ++overwrite)
  for(rate = 0; rate < 4; ++rate)
  {
    LONG count = counts[n], i;
    UWORD *buffer = calloc(2*count + 4, sizeof(UWORD));
    UBYTE *data = malloc(2 * count + 1);
    Fixed64 offset = 0xffffabcdLL;
    void *dst;
    if(buffer == NULL || data == NULL)
    {
      free(buffer);
      free(data);
      return 1;
    }
    memset(data, 255, 2 * count + 1);
    buffer[0] = buffer[1] = buffer[2*count+2] = buffer[2*count+3] = 0x5a5a;
    if(overwrite) memset(buffer + 2, 0x5a, count * 4);
    dst = buffer + 2;
    if((overwrite ? WriteLofiByteStereoTable : AddLofiByteStereoTable)(
           count, cache[0].samples, cache[1].samples, data, &dst,
           adds[rate], &offset, 3, NULL) != count ||
       dst != buffer + 2 + 2*count ||
       offset != 0xffffabcdLL + (Fixed64)count * adds[rate] ||
       buffer[0] != 0x5a5a || buffer[1] != 0x5a5a ||
       buffer[2*count+2] != 0x5a5a || buffer[2*count+3] != 0x5a5a)
    {
      printf("FAIL large segment %ld\n", count);
      free(buffer);
      free(data);
      return 1;
    }
    for(i = 0; i < count; ++i)
      if(buffer[2+2*i] != 65535 || buffer[3+2*i] != 65534)
      {
        printf("FAIL large segment sample %ld/%ld\n", i, count);
        free(buffer);
        free(data);
        return 1;
      }
    free(buffer);
    free(data);
    ++checks;
  }
  return 0;
}

static int sample_count_tests(void)
{
  static const Fixed64 adds[] = {
    0, 1, 0xffff, 0x10000, 0x10001, 0xffffffffLL, 0x100000000LL,
    0x123400000000LL, 0xffff00000000LL, 0x1000000000000LL, -65536
  };
  static const Fixed64 lengths[] = {
    -1, 0, 1, 0xffff, 0x10000, 0x10001, 0xffffffffLL, 0x100000000LL,
    0xffffffffffffLL, 0x1000000000000LL, 0x7fffffffffffffffLL
  };
  unsigned a, l, backward;
  for(a = 0; a < sizeof adds / sizeof adds[0]; ++a)
  for(l = 0; l < sizeof lengths / sizeof lengths[0]; ++l)
  for(backward = 0; backward < 2; ++backward)
  {
    volatile Fixed64 add = adds[a], length = lengths[l];
    /* More than 2^31 - 1 output samples (13 hours) are cut short */
    LONG expected = length < 0 || add == 0 ? 0
                  : length / add < 0x7fffffff ? (LONG)(length / add) + 1
                  : 0x7fffffff;
    LONG actual = CalcSamples(add, backward ? AHIST_BW : 0,
                               backward ? 0 : length, backward ? length : 0);
    if(actual != expected)
    {
      printf("FAIL sample count add%u length%u reverse%u\n", a, l, backward);
      return 1;
    }
    ++checks;
  }
  return 0;
}

/* The count at an end of sound equals CalcSamples() for any step, length,
   offset and direction, whichever sound was counted before. */
static int next_sample_tests(void)
{
  static const Fixed64 adds[] = {
    0, 1, 0x5ce10000LL, 0x80000000LL, 0xe8ba0000LL, 0x100000000LL,
    0x123456789LL, 0x300000000LL
  };
  static const Fixed64 lasts[] = {
    -1, 0, 1, 0x5ce0ffffLL, 0x7fffffffLL, 0x3fffffffffLL, 0x400000000LL
  };
  struct AHIChannelData cd;
  unsigned a, l, o, backward, round;

  memset(&cd, 0, sizeof cd);
  for(round = 0; round < 2; ++round)
  for(a = 0; a < sizeof adds / sizeof adds[0]; ++a)
  for(l = 0; l < sizeof lasts / sizeof lasts[0]; ++l)
  for(backward = 0; backward < 2; ++backward)
  {
    Fixed64 add = adds[a], last = lasts[l];
    Fixed64 remainder = add > 0 && last >= 0 ? last % add : 0;
    Fixed64 offsets[] = {
      0, 1, remainder, remainder + 1, add - 1, add, -1, last
    };

    for(o = 0; o < sizeof offsets / sizeof offsets[0]; ++o)
    {
      /* The second round reaches each case with another sound cached. */
      Fixed64 offset = offsets[round ? sizeof offsets / sizeof offsets[0] - 1 - o
                                     : o];
      LONG expected;

      cd.cd_Add = add;
      cd.cd_LastOffset = last;
      cd.cd_Offset = offset;
      cd.cd_Type = backward ? AHIST_M8S | AHIST_BW : AHIST_M8S;
      expected = CalcSamples(add, cd.cd_Type, last, offset);
      if(NextSamples(&cd) != expected)
      {
        printf("FAIL next sample count add%u last%u offset%u reverse%u\n",
               a, l, o, backward);
        return 1;
      }
      ++checks;
    }
  }
  return 0;
}

static int alias_tests(void)
{
  static const unsigned source_offsets[] = {0, 0, 4};
  static const unsigned destination_offsets[] = {0, 4, 0};
  static const Fixed64 adds[] = {0x40000000LL, 0x100000000LL, 0x200000000LL};
  unsigned n, i, rate;
  BuildMixTable(cache[0].samples, 0x10000 >> 3);
  BuildMixTable(cache[1].samples, 0x8000 >> 3);
  for(n = 0; n < 3; ++n)
  for(rate = 0; rate < 3; ++rate)
  {
    Fixed64 aphase = 0, bphase = 0;
    LONG l = 0, r = 0;
    void *a = (UBYTE *)original + destination_offsets[n];
    void *b = (UBYTE *)optimized + destination_offsets[n];
    for(i = 0; i < 1100; ++i) original[i] = optimized[i] = 0x4000;
    AddLofiByteStereo(32, 0x10000, 0x8000, &l, &r,
                      (UBYTE *)original + source_offsets[n], &a,
                      0, adds[rate], &aphase, FALSE);
    if(AddLofiByteStereoTable(32, cache[0].samples, cache[1].samples,
                             (UBYTE *)optimized + source_offsets[n], &b,
                             adds[rate], &bphase, 3, NULL) != 32 ||
       aphase != bphase ||
       (UBYTE *)a - (UBYTE *)original != (UBYTE *)b - (UBYTE *)optimized ||
       memcmp(original, optimized, sizeof original))
    {
      printf("FAIL overlapping source %u rate%u\n", n, rate);
      return 1;
    }
    ++checks;
  }
  return 0;
}

static struct AHIBase fixture_base;
struct AHIBase *AHIBase = &fixture_base;

static int mix_tests(void)
{
  static BYTE wave[] = {64, -64, 32};
  unsigned hifi, channel, segment;
  for(hifi = 0; hifi < 2; ++hifi)
  {
    struct AHIPrivAudioCtrl ac;
    struct AHIChannelData cd[2];
    struct AHIMixTable tables[4];
    LONG actual[20], expected[20];
    LONG last_l[2], last_r[2];
    ADDFUNC *routine = hifi ? AddByteStereo : AddLofiByteStereo;
    memset(&ac, 0, sizeof ac);
    memset(cd, 0, sizeof cd);
    memset(tables, 0, sizeof tables);
    memset(actual, 0x5a, sizeof actual);
    memcpy(expected, actual, sizeof actual);
    ac.ac.ahiac_Flags = hifi ? AHIACF_HIFI : 0;
    ac.ac.ahiac_BuffType = hifi ? AHIST_S32S : AHIST_S16S;
    ac.ac.ahiac_BuffSamples = 9;
    ac.ahiac_BuffSizeNow = 9 * (hifi ? 8 : 4);
    ac.ahiac_MixTables = tables;
    ac.ac.ahiac_Channels = 2;
    ac.ahiac_WetList = &cd[0];
    ac.ahiac_DryList = &cd[1];
    memset(expected, 0, ac.ahiac_BuffSizeNow);
    for(channel = 0; channel < 2; ++channel)
    {
      struct AHIChannelData *c = &cd[channel];
      void *dst = expected;
      LONG start_l = 256, start_r = 512;
      c->cd_ChannelNo = channel;
      c->cd_FreqOK = c->cd_NextFreqOK = TRUE;
      c->cd_SoundOK = c->cd_NextSoundOK = TRUE;
      c->cd_DataStart = c->cd_NextDataStart = wave;
      c->cd_Type = c->cd_NextType = AHIST_M8S;
      c->cd_AddRoutine = c->cd_NextAddRoutine = (APTR)routine;
      c->cd_Add = c->cd_NextAdd = (Fixed64)1 << 32;
      c->cd_LastOffset = c->cd_NextLastOffset = ((Fixed64)3 << 32) - 1;
      c->cd_Samples = 3;
      c->cd_ScaleLeft = c->cd_NextScaleLeft = 0x10000 >> channel;
      c->cd_ScaleRight = c->cd_NextScaleRight = 0x8000 >> channel;
      c->cd_StartPointL = start_l;
      c->cd_StartPointR = start_r;
      for(segment = 0; segment < 3; ++segment)
      {
        Fixed64 phase = 0;
        last_l[channel] = start_l;
        last_r[channel] = start_r;
        routine(3, c->cd_ScaleLeft, c->cd_ScaleRight,
                &last_l[channel], &last_r[channel], wave, &dst,
                0, c->cd_Add, &phase, FALSE);
        start_l = (LONG)wave[2] * 256;
      }
    }
    Mix(NULL, &ac, actual);
    if(memcmp(actual, expected, sizeof actual))
    {
      printf("FAIL wet/dry looping mix hifi%u\n", hifi);
      return 1;
    }
    for(channel = 0; channel < 2; ++channel)
      if(cd[channel].cd_Offset != 0 || cd[channel].cd_Samples != 3 ||
         (hifi && (cd[channel].cd_StartPointL != (LONG)wave[2] * 256 ||
                   cd[channel].cd_TempStartPointL != last_l[channel] ||
                   cd[channel].cd_TempStartPointR != last_r[channel])))
      {
        printf("FAIL loop endpoint hifi%u channel%u\n", hifi, channel);
        return 1;
      }
    ++checks;
  }
  return 0;
}

static int table_build_tests(void)
{
  static const LONG gains[] = {
    0, 1, -1, 31, -31, 32, -32, -33, 257, -257, 516, -516, 517, -517,
    0x1fff, 0x2000, -0x2000, 32 * 516, -32 * 516, 32 * 517, -32 * 517,
    32767, -32768
  };
  WORD native[258];
  unsigned g, i;
  for(g = 0; g < sizeof gains / sizeof gains[0]; ++g)
  {
    native[0] = native[257] = 0x1234;
    BuildMixTable(native + 1, gains[g]);
    if(native[0] != 0x1234 || native[257] != 0x1234) return 1;
    for(i = 0; i < 256; ++i)
      if(native[i+1] != (WORD)(((BYTE)i * gains[g]) >> 5))
      {
        printf("FAIL table gain%u sample%u\n", g, i);
        return 1;
      }
    ++checks;
  }
  return 0;
}

static int shared_cache_tests(void)
{
  /* The first two pairs force replacement to skip the pinned left entry.
     Subsequent pairs revisit evicted references, share a gain, and mute. */
  static const WORD pairs[][2] = {
    {1,2}, {1,3}, {3,3}, {0,0}, {0,4}, {5,0}, {1,2},
    {-32768,32767}, {257,-257}, {-1,-1}
  };
  unsigned channels, step, c, i, overwrite;
  for(channels = 1; channels <= 4; channels *= 2)
  for(overwrite = 0; overwrite < 2; ++overwrite)
  {
    struct AHIPrivAudioCtrl ac;
    struct AHIChannelData cd[4];
    struct AHIMixTable tables[8];
    memset(&ac, 0, sizeof ac);
    memset(cd, 0, sizeof cd);
    memset(tables, 0, sizeof tables);
    ac.ac.ahiac_Channels = channels;
    ac.ahiac_MixTables = tables;
    ac.ahiac_WetOrDry = AHIEDM_WET;
    for(i = 0; i < sizeof source; ++i) source[i] = (UBYTE)i;
    for(step = 0; step < 80; ++step)
    for(c = 0; c < channels; ++c)
    {
      unsigned pair = (step + c*3) % 10;
      LONG left = (LONG)pairs[pair][0] * 256;
      LONG right = (LONG)pairs[pair][1] * 256;
      LONG l = 0, r = 0;
      Fixed64 phase = 0x1234;
      void *a = original + 2, *b = optimized + 2;
      cd[c].cd_AddRoutine = (APTR)AddLofiByteStereo;
      cd[c].cd_ScaleLeft = left;
      cd[c].cd_ScaleRight = right;
      cd[c].cd_DataStart = source;
      cd[c].cd_Offset = phase;
      cd[c].cd_Add = (Fixed64)1 << 32;
      ac.ahiac_WetList = overwrite ? &cd[c] : NULL;
      for(i = 0; i < 1100; ++i)
        original[i] = optimized[i] = 0x5a5a;
      if(overwrite)
      {
        memset(original + 2, 0, 1024);
        memset(optimized + 2, left != 0 || right != 0 ? 0x5a : 0, 1024);
      }
      AddLofiByteStereo(256, left, right, &l, &r, source,
                        &a, 0, cd[c].cd_Add, &phase, FALSE);
      if(AddChannelSamples(&ac, &cd[c], 256, &b, FALSE,
                           overwrite && (left != 0 || right != 0)) != 256 ||
         cd[c].cd_Offset != phase || a != original + 514 ||
         b != optimized + 514 || memcmp(original, optimized, sizeof original))
      {
        printf("FAIL shared cache channels%u step%u channel%u write%u\n",
               channels, step, c, overwrite);
        return 1;
      }
      ++checks;
    }
  }
  return 0;
}

/* Exercise effective byte-source parity, doubled indexes, tails and both
   fresh and reused tables. The ordinary backend is the independent oracle. */
static int alignment_tests(void)
{
  static const UBYTE wave[] = {255,1,128,127,0,254,2,129};
  static const ULONG fractions[] = {0,1,0xabcd,0xffffffffUL,0x4000abcd,0x8000ffff};
  static const Fixed64 adds[] = {
    0, 0x40000000LL, 0x100000000LL, 0x180000000LL, 0x200000000LL,
    0x60000000LL, 0xb9f00000LL
  };
  static const LONG counts[] = {1,3,4,5,17};
  union { ULONG align; UBYTE bytes[128]; } data;
  unsigned base, integer, f, rate, n, sides, overwrite, warm, i;
  for(i = 0; i < sizeof data.bytes; ++i) data.bytes[i] = wave[i % 8];
  for(base = 0; base < 2; ++base)
  for(integer = 0; integer < 2; ++integer)
  for(f = 0; f < 6; ++f)
  for(rate = 0; rate < 7; ++rate)
  for(n = 0; n < 5; ++n)
  for(sides = 1; sides <= 3; ++sides)
  for(overwrite = 0; overwrite < 2; ++overwrite)
  {
    struct AHIPrivAudioCtrl ac;
    struct AHIChannelData cd;
    LONG left = sides & 1 ? 257 * 256 : 0;
    LONG right = sides & 2 ? -516 * 256 : 0;
    memset(&ac, 0, sizeof ac);
    memset(&cd, 0, sizeof cd);
    memset(cache, 0, sizeof cache);
    ac.ac.ahiac_Channels = 1;
    ac.ahiac_MixTables = cache;
    cd.cd_AddRoutine = (APTR)AddLofiByteStereo;
    cd.cd_ScaleLeft = left;
    cd.cd_ScaleRight = right;
    cd.cd_DataStart = data.bytes + base;
    cd.cd_Add = adds[rate];
    for(warm = 0; warm < 2; ++warm)
    {
      Fixed64 phase = ((Fixed64)(8 + integer) << 32) | fractions[f];
      LONG l = 0x12345678, r = 0x76543210;
      void *a = original + 1, *b = optimized + 1;
      LONG expected, actual;
      cd.cd_Offset = phase;
      cd.cd_TempStartPointL = l;
      cd.cd_TempStartPointR = r;
      for(i = 0; i < 1100; ++i)
        original[i] = optimized[i] = (UWORD)(0x7ffe + i * 19);
      if(overwrite)
      {
        memset(a, 0, counts[n] * 4);
        memset(b, 0x5a, counts[n] * 4);
      }
      expected = AddLofiByteStereo(counts[n], left, right, &l, &r,
          data.bytes + base, &a, 8 + integer, adds[rate], &phase, FALSE);
      actual = AddChannelSamples(&ac, &cd, counts[n], &b, FALSE, overwrite);
      if(expected != actual || phase != cd.cd_Offset ||
         (UBYTE *)a - (UBYTE *)original != (UBYTE *)b - (UBYTE *)optimized ||
         l != cd.cd_TempStartPointL || r != cd.cd_TempStartPointR ||
         memcmp(original, optimized, sizeof original) ||
         (cd.cd_LeftTable != NULL) != (left != 0) ||
         (cd.cd_RightTable != NULL) != (right != 0))
      {
        printf("FAIL alignment base%u integer%u f%u rate%u count%u "
               "sides%u write%u warm%u\n",
               base,integer,f,rate,n,sides,overwrite,warm);
        return 1;
      }
      ++checks;
    }
  }
  return 0;
}

struct InitObservation
{
  UBYTE *buffer;
  ULONG size, calls, first_tail, failed;
  UBYTE snapshots[8][128];
};

ULONG InitObserve(struct Hook *hook, struct AHIPrivAudioCtrl *ac, APTR message)
{
  struct InitObservation *o = hook->h_Data;
  ULONG i;
  (void)ac;
  (void)message;
  if(o->calls == 0)
    for(i = o->first_tail; i < o->size; ++i)
      if(o->buffer[i] != 0) o->failed = 1;
  if(o->calls < 8) memcpy(o->snapshots[o->calls], o->buffer, o->size);
  ++o->calls;
  o->buffer[20] = 0x66;
  o->buffer[o->size - 1] = 0x77;
  return 0;
}

extern void InitHookEntry(void);
__asm__(".text\n"
        ".globl _InitHookEntry\n"
        "_InitHookEntry:\n"
        "movem.l d1-d7/a0-a6,-(sp)\n"
        "move.l a1,-(sp)\n"
        "move.l a2,-(sp)\n"
        "move.l a0,-(sp)\n"
        "jsr _InitObserve\n"
        "lea 12(sp),sp\n"
        "movem.l (sp)+,d1-d7/a0-a6\n"
        "rts\n");

static int initialization_tests(void)
{
  static BYTE wave[16] = {64,-64,32,-32,1,127,-128,0,9,-9,4,-4,2,-2,7,-7};
  static WORD wide[16] = {300,-300,32767,-32768,9,-9,5,-5};
  unsigned scenario, pass, channel;
#ifdef AHI_MIX_MONO_TABLES
  for(scenario = 0; scenario < 29; ++scenario)
#else
  for(scenario = 0; scenario < 25; ++scenario)
#endif
  {
    struct AHIPrivAudioCtrl ac[2];
    struct AHIChannelData cd[2][3];
    struct AHIMixTable tables[6];
    struct InitObservation observations[2];
    struct Hook hooks[2];
    union { ULONG align[40]; UBYTE bytes[160]; } outputs[2];
    memset(ac, 0, sizeof ac);
    memset(cd, 0, sizeof cd);
    memset(tables, 0, sizeof tables);
    memset(observations, 0, sizeof observations);
    memset(hooks, 0, sizeof hooks);
    memset(outputs, 0xa5, sizeof outputs);
    for(pass = 0; pass < 2; ++pass)
    {
      struct AHIPrivAudioCtrl *a = &ac[pass];
      struct AHIChannelData *first = &cd[pass][0];
      UBYTE *buffer = outputs[pass].bytes + 16;
      a->ac.ahiac_Channels = 3;
      a->ac.ahiac_BuffType = AHIST_S16S;
      a->ac.ahiac_BuffSamples = 12;
      a->ahiac_BuffSizeNow = (scenario == 16 ? 96 : 48) + 13;
      a->ahiac_SetMasterVolume = 0x10000;
      a->ahiac_MixTables = pass && scenario != 14 ? tables : NULL;
      a->ahiac_WetList = first;
      a->ahiac_DryList = &cd[pass][2];
      first->cd_Succ = &cd[pass][1];
      for(channel = 0; channel < 3; ++channel)
      {
        struct AHIChannelData *c = &cd[pass][channel];
        c->cd_ChannelNo = channel;
        c->cd_FreqOK = c->cd_NextFreqOK = TRUE;
        c->cd_SoundOK = c->cd_NextSoundOK = TRUE;
        c->cd_DataStart = c->cd_NextDataStart = wave;
        c->cd_Type = c->cd_NextType = AHIST_M8S;
        c->cd_AddRoutine = c->cd_NextAddRoutine = (APTR)AddLofiByteStereo;
        c->cd_Add = c->cd_NextAdd = (Fixed64)1 << 32;
        c->cd_LastOffset = c->cd_NextLastOffset = ((Fixed64)3 << 32) - 1;
        c->cd_Samples = 3;
        c->cd_ScaleLeft = c->cd_NextScaleLeft = 0x1000 >> channel;
        c->cd_ScaleRight = c->cd_NextScaleRight = channel ? 0x800 : 0;
      }
      switch(scenario)
      {
        case 1: first->cd_FreqOK = FALSE; break;
        case 2: first->cd_SoundOK = FALSE; break;
        case 3: first->cd_NextSoundOK = FALSE; break;
        case 4:
          first->cd_ScaleLeft = first->cd_NextScaleLeft = 0;
          break;
        case 5: first->cd_NextScaleLeft = 0; break;
        case 6:
          first->cd_NextType = AHIST_M8S | AHIST_BW;
          first->cd_NextAddRoutine = (APTR)AddLofiByteStereoB;
          first->cd_NextOffset = (Fixed64)11 << 32;
          first->cd_NextLastOffset = 0;
          break;
        case 7:
          first->cd_NextType = AHIST_M16S;
          first->cd_NextDataStart = wide;
          first->cd_NextAddRoutine = (APTR)AddLofiWordStereo;
          first->cd_NextLastOffset = ((Fixed64)16 << 32) - 1;
          break;
        case 8: first->cd_AntiClickCount = 2; break;
        case 9:
        case 10:
          a->ahiac_DryList = NULL;
          first->cd_Succ = NULL;
          first->cd_EOS = scenario == 10;
          observations[pass].buffer = buffer;
          observations[pass].size = a->ahiac_BuffSizeNow;
          observations[pass].first_tail = scenario == 10 ? 0 : 12;
          hooks[pass].h_Entry = (HOOKFUNC)InitHookEntry;
          hooks[pass].h_Data = &observations[pass];
          a->ac.ahiac_SoundFunc = &hooks[pass];
          break;
        case 11:
          first->cd_DataStart = buffer + 24;
          first->cd_NextSoundOK = FALSE;
          break;
        case 12:
          first->cd_DataStart = buffer - 8;
          first->cd_Offset = (Fixed64)32 << 32;
          first->cd_LastOffset = ((Fixed64)35 << 32) - 1;
          first->cd_NextSoundOK = FALSE;
          break;
        case 13:
          first->cd_NextDataStart = buffer;
          first->cd_NextLastOffset = ((Fixed64)16 << 32) - 1;
          break;
        case 15: a->ahiac_WetList = NULL; break;
        case 16: a->ac.ahiac_Flags = AHIACF_POSTPROC; break;
        case 17:
          first->cd_ScaleLeft = first->cd_NextScaleLeft = 0;
          first->cd_ScaleRight = first->cd_NextScaleRight = 0x1000;
          break;
        case 18:
          first->cd_DataStart = buffer + 50;
          first->cd_NextSoundOK = FALSE;
          break;
        case 19:
          first->cd_ScaleLeft = 0x1001;
          break;
        case 20:
          first->cd_Add = ((Fixed64)1 << 32) | 1;
          first->cd_Offset = 0xffff;
          break;
        case 21:
          first->cd_Offset = 0xffffabcdLL;
          break;
        case 22:
          first->cd_NextScaleRight = 0x801;
          break;
        case 23:
          first->cd_ScaleRight = 0x801;
          break;
        case 24:
          first->cd_NextAdd = ((Fixed64)1 << 32) | 0xffff;
          break;
        case 25:
          /* The right sample of the last stereo frame is the first output
             word; 16-bit data stays word aligned for the 68000. */
          first->cd_Type = first->cd_NextType = AHIST_S16S;
          first->cd_DataStart = first->cd_NextDataStart = buffer - 62;
          first->cd_AddRoutine = first->cd_NextAddRoutine = (APTR)AddLofiWordsStereo;
          first->cd_LastOffset = first->cd_NextLastOffset = ((Fixed64)16 << 32) - 1;
          first->cd_Offset = (Fixed64)15 << 32;
          first->cd_ScaleRight = first->cd_NextScaleRight = 0x800;
          first->cd_Samples = 1;
          first->cd_NextSoundOK = FALSE;
          break;
        case 26:
        case 27:
          /* A mono buffer: one word per frame. */
          a->ac.ahiac_BuffType = AHIST_M16S;
          a->ahiac_BuffSizeNow = 24 + 13;
          for(channel = 0; channel < 3; ++channel)
            cd[pass][channel].cd_AddRoutine = cd[pass][channel].cd_NextAddRoutine
              = (APTR)AddLofiByteMono;
          if(scenario == 27)
          {
            first->cd_Type = first->cd_NextType = AHIST_S16S;
            first->cd_DataStart = first->cd_NextDataStart = wide;
            first->cd_AddRoutine = first->cd_NextAddRoutine = (APTR)AddLofiWordsMono;
            first->cd_ScaleRight = first->cd_NextScaleRight = 0x900;
          }
          break;
        case 28:
          /* A 16-bit first channel at a gain muls.w does not take: the
             buffer is cleared and the routine adds. */
          first->cd_Type = first->cd_NextType = AHIST_M16S;
          first->cd_DataStart = first->cd_NextDataStart = wide;
          first->cd_AddRoutine = first->cd_NextAddRoutine = (APTR)AddLofiWordStereo;
          first->cd_ScaleLeft = first->cd_NextScaleLeft = 0x18000;
          break;
      }
      Mix(NULL, a, buffer);
    }
    if(memcmp(outputs[0].bytes, outputs[1].bytes, sizeof outputs[0]) ||
       observations[0].failed || observations[1].failed ||
       observations[0].calls != observations[1].calls ||
       memcmp(observations[0].snapshots, observations[1].snapshots,
              sizeof observations[0].snapshots))
    {
      printf("FAIL buffer initialization scenario%u\n", scenario);
      return 1;
    }
    for(channel = 0; channel < 3; ++channel)
      if(cd[0][channel].cd_Offset != cd[1][channel].cd_Offset ||
         cd[0][channel].cd_Samples != cd[1][channel].cd_Samples)
      {
        printf("FAIL initialization phase scenario%u channel%u\n", scenario, channel);
        return 1;
      }
    ++checks;
  }
  return 0;
}

/* Every m68k LoFi backend must mix as the 68020 assembly does. The model
   follows its instructions; "legacy" is the former portable C arithmetic. */
struct LofiKind
{
  ADDFUNC *routine;
  UBYTE words, pairs, stereo, reverse;
};

static LONG ModelLofi(const struct LofiKind *k, int legacy, LONG samples,
                      LONG gl, LONG gr, const void *src, void **destination,
                      Fixed64 add, Fixed64 *offset, BOOL stop)
{
  WORD *dst = *destination;
  Fixed64 position = *offset;
  LONG integer = (LONG)(position >> 32), add_integer = (LONG)(add >> 32);
  UWORD fraction = (UWORD)((ULONG)position >> 16);
  UWORD add_fraction = (UWORD)((ULONG)add >> 16);
  LONG last_l = 0, last_r = 0, i;
  if(!legacy && k->reverse) fraction = -fraction;        /* neg.w d4 */
  for(i = 0; i < samples; ++i)
  {
    LONG index = (legacy ? (LONG)(position >> 32) : integer) * (k->pairs ? 2 : 1);
    LONG l = k->words ? ((const WORD *)src)[index] : ((const BYTE *)src)[index];
    LONG r = !k->pairs ? l : k->words ? ((const WORD *)src)[index + 1]
                                       : ((const BYTE *)src)[index + 1];
    LONG out_l, out_r, mono;
    if(stop && ((last_l < 0 && l >= 0) || (last_l > 0 && l <= 0) ||
                (k->pairs && ((last_r < 0 && r >= 0) || (last_r > 0 && r <= 0)))))
      break;
    last_l = l;
    last_r = r;
    if(k->words || legacy)
    {
      ULONG pl = (ULONG)gl * (ULONG)(k->words ? l : l << 8);
      ULONG pr = (ULONG)gr * (ULONG)(k->words ? r : r << 8);
      out_l = (LONG)pl >> 16;                            /* muls.l, swap */
      out_r = (LONG)pr >> 16;
      mono = legacy ? (LONG)(pl + pr) >> 16 : out_l + out_r;
    }
    else
    {
      out_l = ((WORD)(gl >> 3) * l) >> 5;           /* asr.l #3, muls.w, asr.l #5 */
      out_r = ((WORD)(gr >> 3) * r) >> 5;
      mono = out_l + out_r;
    }
    if(k->stereo)
    {
      *dst++ += out_l;
      *dst++ += out_r;
    }
    else
      *dst++ += k->pairs ? mono : out_l;
    if(legacy)
      position += k->reverse ? -add : add;
    else
    {
      ULONG sum = (ULONG)fraction + add_fraction;        /* add.w d6,d4 */
      fraction = (UWORD)sum;
      if(k->reverse) integer -= add_integer + (LONG)(sum >> 16);  /* subx.l */
      else integer += add_integer + (LONG)(sum >> 16);            /* addx.l */
    }
  }
  if(!legacy)
  {
    if(k->reverse) fraction = -fraction;                 /* neg.w d4 */
    position = ((Fixed64)integer << 32) | ((ULONG)fraction << 16)
             | ((ULONG)position & 0xffff);
  }
  *destination = dst;
  *offset = position;
  return i;
}

static const struct LofiKind lofi_kinds[] = {
  {AddLofiByteMono, 0,0,0,0},   {AddLofiByteStereo, 0,0,1,0},
  {AddLofiBytesMono, 0,1,0,0},  {AddLofiBytesStereo, 0,1,1,0},
  {AddLofiWordMono, 1,0,0,0},   {AddLofiWordStereo, 1,0,1,0},
  {AddLofiWordsMono, 1,1,0,0},  {AddLofiWordsStereo, 1,1,1,0},
  {AddLofiByteMonoB, 0,0,0,1},  {AddLofiByteStereoB, 0,0,1,1},
  {AddLofiBytesMonoB, 0,1,0,1}, {AddLofiBytesStereoB, 0,1,1,1},
  {AddLofiWordMonoB, 1,0,0,1},  {AddLofiWordStereoB, 1,0,1,1},
  {AddLofiWordsMonoB, 1,1,0,1}, {AddLofiWordsStereoB, 1,1,1,1}
};

/* Nonzero when the backend departs from the model. legacy_differs reports
   whether the former C arithmetic gives another count, phase or output. */
static int lofi_case(const struct LofiKind *k, LONG gl, LONG gr, Fixed64 add,
                     Fixed64 start, LONG count, BOOL stop,
                     int *legacy_differs, Fixed64 *final)
{
  Fixed64 phase = start, model_phase = start, legacy_phase = start;
  LONG l = 0, r = 0, actual, expected, legacy;
  void *a = original + 2, *b = optimized + 2, *c = reference + 2;
  unsigned i;
  for(i = 0; i < 1100; ++i)
    original[i] = optimized[i] = reference[i] = (UWORD)(0x7ffe + i * 19);
  actual = k->routine(count, gl, gr, &l, &r, source, &a, (LONG)(start >> 32),
                      add, &phase, stop);
  expected = ModelLofi(k, 0, count, gl, gr, source, &b, add, &model_phase, stop);
  legacy = ModelLofi(k, 1, count, gl, gr, source, &c, add, &legacy_phase, stop);
  if(legacy_differs)
    *legacy_differs = legacy != actual || legacy_phase != phase ||
                      memcmp(original, reference, sizeof original);
  if(final) *final = phase;
  return actual != expected || phase != model_phase ||
         (UBYTE *)a - (UBYTE *)original != (UBYTE *)b - (UBYTE *)optimized ||
         memcmp(original, optimized, sizeof original);
}

/* Inputs on which the 68020 assembly used to depart from the C routines. */
static int assembly_defect_tests(void)
{
  static const BYTE pairs[] = {10,20, 10,20, -10,20, 10,20};
  static const WORD wide[] = {0x1000, 0, 0, 0x1000};
  const Fixed64 one = (Fixed64)1 << 32;
  WORD out[4];
  LONG hifi[2][10], l = 0, r = 0;
  Fixed64 phase[2];
  void *dst;
  unsigned i;

  /* A left zero crossing stops a stereo byte source mixed to mono. */
  memset(out, 0, sizeof out);
  dst = out;
  phase[0] = 0;
  if(AddLofiBytesMono(4, 0x100, 0x100, &l, &r, (void *)pairs, &dst, 0, one,
                      &phase[0], TRUE) != 2 ||
     phase[0] != 2 * one || dst != out + 2 ||
     out[0] != 30 || out[1] != 30 || out[2] != 0)
    return printf("FAIL bytes mono left zero crossing\n");

  /* Reverse, the right side alone keeps that mix audible. */
  memset(out, 0, sizeof out);
  dst = out;
  phase[0] = one | 0xffffffffUL;
  if(AddLofiBytesMonoB(2, 0, 0x100, &l, &r, (void *)pairs, &dst, 1, one,
                       &phase[0], FALSE) != 2 ||
     phase[0] != (Fixed64)-1 || out[0] != 20 || out[1] != 20)
    return printf("FAIL reverse bytes mono right gain\n");

  /* Reverse stereo words to mono use the whole gain on either side. */
  memset(out, 0, sizeof out);
  dst = out;
  phase[0] = 0xffffffffUL;
  if(AddLofiWordsMonoB(1, 0x10000, 0, &l, &r, (void *)wide, &dst, 0, one,
                       &phase[0], FALSE) != 1 || out[0] != 0x1000)
    return printf("FAIL reverse words mono left gain\n");
  memset(out, 0, sizeof out);
  dst = out;
  phase[0] = one | 0xffffffffUL;
  if(AddLofiWordsMonoB(1, 0, 0x10000, &l, &r, (void *)wide, &dst, 1, one,
                       &phase[0], TRUE) != 1 || out[0] != 0x1000)
    return printf("FAIL reverse words mono right gain\n");

  /* A muted reverse segment ends where an audible one does: LoFi at this
     known position, HiFi wherever its audible counterpart ends. */
  memset(out, 0, sizeof out);
  dst = out;
  phase[0] = (Fixed64)500 << 32;
  if(AddLofiByteStereoB(1, 0, 0, &l, &r, source, &dst, 500, 0xb9f00000LL,
                        &phase[0], FALSE) != 1 || dst != out + 2 ||
     phase[0] != (((Fixed64)500 << 32) | 0x46100000))
    return printf("FAIL muted reverse position\n");
  for(i = 0; i < 2; ++i)
  {
    LONG start_l = 0, start_r = 0;
    dst = hifi[i];
    phase[i] = ((Fixed64)500 << 32) | 0x40005678;
    if(AddByteStereoB(5, i ? 0x10000 : 0, i ? 0x8000 : 0, &start_l, &start_r,
                      source, &dst, 500, 0xb9f01234LL, &phase[i], FALSE) != 5 ||
       (LONG *)dst != hifi[i] + 10)
      return printf("FAIL HiFi reverse count, gains%u\n", i);
  }
  if(phase[0] != phase[1])
    return printf("FAIL muted HiFi reverse position\n");
  checks += 6;
  return 0;
}

static int backend_tests(void)
{
  static const LONG gains[][2] = {
    {0x12345, -0x6789b}, {0x7123, -0x4567}, {0x7f, 0x12345}, {0x7f, 0x80}
  };
  static const Fixed64 adds[] = {
    0xb9f01234LL, 0x100008000LL, 0x28000ffffLL, 0x40000000LL
  };
  static const ULONG starts[] = {0x00001234, 0x40005678, 0xffffffffUL, 0xb9f0ffffUL};
  static const LONG counts[] = {1, 5, 64};
  const struct LofiKind *byte = &lofi_kinds[1], *words_mono = &lofi_kinds[6];
  unsigned kind, g, a, s, n, stop, i;
  Fixed64 final, start;
  int differs;
  for(i = 0; i < sizeof source; ++i) source[i] = (UBYTE)(i * 37 + 11);
  for(kind = 0; kind < 16; ++kind)
  for(g = 0; g < 4; ++g)
  for(a = 0; a < 4; ++a)
  for(s = 0; s < 4; ++s)
  for(n = 0; n < 3; ++n)
  for(stop = 0; stop < 2; ++stop)
  {
    const struct LofiKind *k = &lofi_kinds[kind];
    LONG gl = gains[g][0], gr = gains[g][1];
    if(lofi_case(k, gl, gr, adds[a], ((Fixed64)500 << 32) | starts[s],
                 counts[n], stop, NULL, NULL))
    {
      printf("FAIL backend kind%u gain%u add%u start%u count%u stop%u\n",
             kind, g, a, s, n, stop);
      return 1;
    }
    ++checks;
  }

  /* Byte sources: an unaligned gain and step follow the table arithmetic,
     which the former 32-bit gain and phase did not. */
  {
    Fixed64 table_phase = start = ((Fixed64)500 << 32) | 0x40005678;
    void *t = reference + 2;
    if(lofi_case(byte, 0x12345, -0x6789b, 0xb9f01234LL, start, 64, FALSE,
                 &differs, &final) || !differs)
      return printf("FAIL byte precision\n");
    for(i = 0; i < 1100; ++i) reference[i] = (UWORD)(0x7ffe + i * 19);
    BuildMixTable(cache[0].samples, (WORD)(0x12345 >> 3));
    BuildMixTable(cache[1].samples, (WORD)(-0x6789b >> 3));
    if(AddLofiByteStereoTableC(64, cache[0].samples, cache[1].samples, source,
                               &t, 0xb9f01234LL, &table_phase) != 64 ||
       table_phase != final || memcmp(original, reference, sizeof original))
      return printf("FAIL byte table arithmetic\n");
    ++checks;
  }

  /* Reverse positions end at fraction 0 one integer lower than a plain
     subtraction, and start from fraction 0 one integer higher. */
  for(kind = 9; kind <= 13; kind += 4)       /* ByteStereoB, WordStereoB */
  {
    start = ((Fixed64)500 << 32) | 0x00001234;
    if(lofi_case(&lofi_kinds[kind], 0x7123, -0x4567, 0x40000000LL, start, 5,
                 FALSE, &differs, &final) || !differs ||
       final != (((Fixed64)499 << 32) | 0xc0001234UL))
      return printf("FAIL reverse from fraction 0, kind%u\n", kind);
    start = ((Fixed64)500 << 32) | 0x40001234;
    if(lofi_case(&lofi_kinds[kind], 0x7123, -0x4567, 0x40000000LL, start, 1,
                 FALSE, &differs, &final) || !differs ||
       final != (((Fixed64)499 << 32) | 0x00001234))
      return printf("FAIL reverse to fraction 0, kind%u\n", kind);
    checks += 2;
  }

  /* Stereo words to mono: each product is shifted before the addition.
     The phase is aligned, so only that order separates the two results. */
  start = ((Fixed64)500 << 32) | 0x40000000;
  if(lofi_case(words_mono, 0x12345, -0x6789b, 0x40000000LL, start, 64, FALSE,
               &differs, &final) || !differs ||
     final != start + 64 * 0x40000000LL)
    return printf("FAIL words mono shift order\n");
  ++checks;
  return assembly_defect_tests();
}

/* 8-bit stereo sources use the WORD gain tables on every 68k CPU. Where the
   backend has no LONG multiply, 16-bit sources use muls.w for gains from
   -0x8000 to 0x17fff and keep the configured routine for the others.
   Each case compares with the configured backend; byte cases also check
   the table state, so they cannot pass with that path disabled. */
static UBYTE pair_source[4096];
static WORD word_source[2048], words_source[2048];

/* Mono output routines write one word per frame; the single-source ones
   mix with the left scale only. */
static int mono_routine( ADDFUNC *r )
{
  return r == (ADDFUNC *)AddLofiByteMono || r == (ADDFUNC *)AddLofiBytesMono
      || r == (ADDFUNC *)AddLofiWordMono || r == (ADDFUNC *)AddLofiWordsMono;
}

static int single_routine( ADDFUNC *r )
{
  return r == (ADDFUNC *)AddLofiByteMono || r == (ADDFUNC *)AddLofiWordMono;
}

#ifdef AHI_MIX_WORD_MULS
/* Whether muls.w takes a 16-bit case's gains: from -0x8000 to 0x7fff on
   both sides, or from 0x8000 to 0x17fff on each audible one. */
static int mul_gains( ADDFUNC *r, LONG gl, LONG gr )
{
  LONG right = single_routine(r) ? 0 : gr;

  return ( gl >= -0x8000 && gl <= 0x7fff && right >= -0x8000 && right <= 0x7fff )
         || ( ( gl == 0 || ( gl >= 0x8000 && gl <= 0x17fff ) )
              && ( right == 0 || ( right >= 0x8000 && right <= 0x17fff ) ) );
}
#endif

static int wide_routine( ADDFUNC *r )
{
  return r == (ADDFUNC *)AddLofiWordsStereo || r == (ADDFUNC *)AddLofiWordsMono;
}

/* \mode: 0 keeps the source outside the output, 1 bases it inside the
   output buffer beyond the frames read, 2 reads each frame from where its
   output is written. */
static int
format_case( ADDFUNC *routine, APTR src, int mode, LONG gl, LONG gr,
             Fixed64 add, LONG count, int initialize, int stop, int tables,
             int words, const char *name )
{
  struct AHIPrivAudioCtrl ac;
  struct AHIChannelData cd;
  LONG index = (mode == 2 && wide_routine(routine)) ? 150 : 300;
  Fixed64 start = ((Fixed64)index << 32) | 0x40005678, phase = start;
  LONG l = 0x12345678, r = 0x76543210, expected, actual;
  void *a = original + 1, *b = optimized + 1;
  APTR data = src, oracle = src;
  int left = words ? gl != 0 : (WORD) (gl >> 3) != 0;
  int right = !single_routine(routine)
              && (words ? gr != 0 : (WORD) (gr >> 3) != 0);
  /* Only the forward routines have table entries. */
  int capable = routine == (ADDFUNC *)AddLofiBytesStereo
#ifdef MIX_WORD_HELPERS
             || routine == (ADDFUNC *)AddLofiWordStereo
             || routine == (ADDFUNC *)AddLofiWordsStereo
#endif
#ifdef AHI_MIX_MONO_TABLES
             || mono_routine(routine)
#endif
             ;
  /* Output that overlaps the source keeps the configured routine, except
     for single-byte frames: their helper reads each frame before writing. */
  int used = tables && capable
             && ( mode != 2 || routine == (ADDFUNC *)AddLofiByteMono )
             && ( left || right ) && ( initialize || !stop );
  unsigned i;

  /* The buffers hold 1100 words: a case that reads a frame beyond them
     would compare unrelated memory. No step is wider than three frames. */
  if(mode && (wide_routine(routine) ? 4 : 2)
            * (index + 3 * count) > (LONG)sizeof original)
    return 0;

  memset(&ac, 0, sizeof ac);
  memset(&cd, 0, sizeof cd);
  memset(cache, 0, sizeof cache);
  ac.ac.ahiac_Channels = 1;
  ac.ahiac_MixTables = tables ? cache : NULL;
  cd.cd_AddRoutine = (APTR)routine;
  cd.cd_ScaleLeft = gl;
  cd.cd_ScaleRight = gr;
  cd.cd_Add = add;
  cd.cd_Offset = start;
  cd.cd_TempStartPointL = l;
  cd.cd_TempStartPointR = r;
  for(i = 0; i < sizeof original; ++i)
    ((UBYTE *)original)[i] = ((UBYTE *)optimized)[i] = (UBYTE)(i * 19 + 2);
  if(mode == 1)
  {
    data = (APTR)optimized;
    oracle = (APTR)original;
  }
  else if(mode == 2)
  {
    for(i = 0; i < sizeof original; ++i)
      ((UBYTE *)original)[i] = ((UBYTE *)optimized)[i] = ((UBYTE *)src)[i];
    data = (APTR)optimized;
    oracle = (APTR)original;
    a = original + 300;
    b = optimized + 300;
  }
  cd.cd_DataStart = data;
  if(initialize)
  {
    memset(a, 0, count * (mono_routine(routine) ? 2 : 4));
    memset(b, 0x5a, count * (mono_routine(routine) ? 2 : 4));
  }
  expected = routine(count, gl, gr, &l, &r, oracle, &a, 300, add, &phase, stop);
  actual = AddChannelSamples(&ac, &cd, count, &b, stop, initialize);
  if(expected != actual || phase != cd.cd_Offset ||
     (UBYTE *)a - (UBYTE *)original != (UBYTE *)b - (UBYTE *)optimized ||
     l != cd.cd_TempStartPointL || r != cd.cd_TempStartPointR ||
     memcmp(original, optimized, sizeof original))
    return printf("FAIL format %s output\n", name);
  if(words)
  {
#ifdef MIX_WORD_HELPERS
    if(cd.cd_TableWords != (tables && capable))
      return printf("FAIL format %s word path\n", name);
#endif
  }
  else
  {
    UWORD *left_samples = used && left ? cd.cd_LeftTable->samples : NULL;
    UWORD *right_samples = used && right ? cd.cd_RightTable->samples : NULL;

    if( (cd.cd_LeftTable != NULL) != (left_samples != NULL) ||
        (cd.cd_RightTable != NULL) != (right_samples != NULL) )
      return printf("FAIL format %s table state\n", name);
    for(i = 0; count == 17 && mode == 0 && i < 256; ++i)
      if( ( left_samples != NULL &&
            left_samples[i] != (UWORD) (((LONG) (WORD) (gl >> 3) * (BYTE) i) >> 5) ) ||
          ( right_samples != NULL &&
            right_samples[i] != (UWORD) (((LONG) (WORD) (gr >> 3) * (BYTE) i) >> 5) ) )
        return printf("FAIL format %s table entry\n", name);
  }
  ++checks;
  return 0;
}

static int
format_large( ADDFUNC *routine, int bytes, LONG gl, LONG gr, Fixed64 add,
              const char *name )
{
  LONG count = 70001, i;
  UBYTE *data = calloc((size_t)count * bytes + 16, 1);
  UWORD *a = calloc(2 * count + 8, sizeof(UWORD));
  UWORD *b = calloc(2 * count + 8, sizeof(UWORD));
  struct AHIPrivAudioCtrl ac;
  struct AHIChannelData cd;
  Fixed64 phase = 0x1234abcdLL;
  void *da = a + 2, *db = b + 2;
  LONG out = mono_routine(routine) ? 1 : 2;
  LONG l = 0, r = 0, expected, actual;

  if(data == NULL || a == NULL || b == NULL)
  {
    free(data); free(a); free(b);
    return printf("FAIL format %s allocation\n", name);
  }
  for(i = 0; i < count * bytes; ++i) data[i] = (UBYTE)(i * 13 + 5);
  for(i = 0; i < 2 * count + 4; ++i) a[i] = b[i] = (UWORD)(0x7ffe + i * 19);
  memset(&ac, 0, sizeof ac);
  memset(&cd, 0, sizeof cd);
  memset(cache, 0, sizeof cache);
  ac.ac.ahiac_Channels = 1;
  ac.ahiac_MixTables = cache;
  cd.cd_AddRoutine = (APTR)routine;
  cd.cd_ScaleLeft = gl;
  cd.cd_ScaleRight = gr;
  cd.cd_DataStart = data;
  cd.cd_Add = add;
  cd.cd_Offset = phase;
  expected = routine(count, gl, gr, &l, &r, data, &da, 0, add, &phase, FALSE);
  actual = AddChannelSamples(&ac, &cd, count, &db, FALSE, FALSE);
  if(expected != actual || phase != cd.cd_Offset ||
     da != a + 2 + out * count || db != b + 2 + out * count ||
     memcmp(a, b, (2 * count + 4) * sizeof(UWORD)))
  {
    free(data); free(a); free(b);
    return printf("FAIL format %s large\n", name);
  }
  if(
#ifdef MIX_WORD_HELPERS
     cd.cd_TableWords ? 0 :
#endif
     cd.cd_LeftTable == NULL || cd.cd_LeftTable->gain != (WORD) (gl >> 3) ||
     ( single_routine(routine)
       ? cd.cd_RightTable != NULL
       : cd.cd_RightTable == NULL || cd.cd_RightTable->gain != (WORD) (gr >> 3) ))
  {
    free(data); free(a); free(b);
    return printf("FAIL format %s table state\n", name);
  }
  free(data); free(a); free(b);
  ++checks;
  return 0;
}

/* Output that lands on a frame a later step of the same call reads keeps
   the configured routine, whatever the step and the distance. Output
   stays word aligned, as the 68000 requires. */
static int
step_overlap_tests(void)
{
#ifdef AHI_MIX_MONO_TABLES
  static ADDFUNC *const routines[] = {
    AddLofiBytesStereo, AddLofiWordStereo, AddLofiWordsStereo,
    AddLofiByteMono, AddLofiBytesMono, AddLofiWordMono, AddLofiWordsMono
  };
#elif defined(MIX_WORD_HELPERS)
  static ADDFUNC *const routines[] = {
    AddLofiBytesStereo, AddLofiWordStereo, AddLofiWordsStereo
  };
#else
  static ADDFUNC *const routines[] = { AddLofiBytesStereo };
#endif
  static const Fixed64 adds[] = {
    0x180000000LL, 0x200000000LL, 0x2b9f01234LL, 0x300000000LL
  };
  unsigned s, k, n;
  int distance;

  for(s = 0; s < sizeof routines / sizeof *routines; ++s)
  for(k = 0; k < sizeof adds / sizeof *adds; ++k)
  for(distance = -8; distance <= 96; distance += 2)
  for(n = 3; n <= 9; ++n)
  {
    struct AHIPrivAudioCtrl ac;
    struct AHIChannelData cd;
    UBYTE *model_source = (UBYTE *)original + 300;
    UBYTE *data = (UBYTE *)optimized + 300;
    void *a = model_source + distance, *b = data + distance;
    Fixed64 start = ((Fixed64)4 << 32) | 0x40005678, phase = start;
    LONG l = 0x12345678, r = 0x76543210, expected, actual;
    unsigned i;

    for(i = 0; i < sizeof original; ++i)
      ((UBYTE *)original)[i] = ((UBYTE *)optimized)[i] = (UBYTE)(i * 19 + 2);
    memset(&ac, 0, sizeof ac);
    memset(&cd, 0, sizeof cd);
    memset(cache, 0, sizeof cache);
    ac.ac.ahiac_Channels = 1;
    ac.ahiac_MixTables = cache;
    cd.cd_AddRoutine = (APTR)routines[s];
    /* Gains the byte tables and muls.w both take. */
    cd.cd_ScaleLeft = 0x2345;
    cd.cd_ScaleRight = 0x789a;
    cd.cd_DataStart = data;
    cd.cd_Add = adds[k];
    cd.cd_Offset = start;
    cd.cd_TempStartPointL = l;
    cd.cd_TempStartPointR = r;
    expected = routines[s](n, cd.cd_ScaleLeft, cd.cd_ScaleRight, &l, &r,
                           model_source, &a, 4, adds[k], &phase, FALSE);
    actual = AddChannelSamples(&ac, &cd, n, &b, FALSE, FALSE);
    if(expected != actual || phase != cd.cd_Offset ||
       (UBYTE *)a - (UBYTE *)original != (UBYTE *)b - (UBYTE *)optimized ||
       l != cd.cd_TempStartPointL || r != cd.cd_TempStartPointR ||
       memcmp(original, optimized, sizeof original))
    {
      printf("FAIL step overlap routine%u add%u distance%d count%u\n",
             s, k, distance, n);
      return 1;
    }
    ++checks;
  }
  return 0;
}

/* Whether a table path considers this side audible. */
#define table_side( gain, words ) ( (words) ? (gain) != 0 : (WORD) ((gain) >> 3) != 0 )

static int
format_tests(void)
{
  static const LONG byte_gains[][2] = {
    {0, 0}, {0, 0x1234}, {0x1234, 0}, {0x1234, -0x5600}, {257, 255},
    {0x7fff00, 0x800100}, {(LONG)0x80000000UL, 0x7fffffff}, {0x100, 0x1ff}
  };
  static const LONG word_gains[][2] = {
    {0, 0}, {0, 0x12345}, {0x12345, 0}, {0x12345, -0x56789},
    {0x10001, 0x100ff}, {0x7fffffff, (LONG)0x80000000UL},
    {0x10000, 0x1ffff}, {1, -1},
    /* Gains muls.w takes, at both ends of each range, with a silent left
       side, and pairs that straddle the ranges. */
    {0x5c29, 0x3d70}, {0x7fff, -0x8000}, {-0x8000, 0}, {0x8000, 0x7fff},
    {0x8000, 0x8000}, {0x10000, 0x17fff}, {0x17fff, 0}, {0x9999, 0x6666},
    {0x18000, 0x8000}, {0, 0x5c29}, {0, 0x8000}
  };
  static const Fixed64 adds[] = {
    0, 0x40000000LL, 0xb9f00000LL, 0x180000000LL, 0x100000000LL,
    0x200000000LL, 0x2b9f01234LL
  };
  static const LONG counts[] = {1, 3, 4, 5, 17, 100};
  const LONG (*gains)[2] = byte_gains;
  unsigned g, r, n, s, w, i;

  for(i = 0; i < sizeof pair_source; ++i) pair_source[i] = (UBYTE)(i * 7 + 1);
  for(i = 0; i < 2048; ++i)
  {
    word_source[i] = (WORD)(i * 3863);
    words_source[i] = (WORD)(i * 2657 + 31);
  }

  /* The first frames every case reads hold both endpoints of each table. */
  for(i = 0; i < 8; ++i)
  {
    static const WORD edges[8] = { 0x8000, 0xffff, 0x7fff, 0x00ff,
                                   0xff00, 0x80ff, 0x7f00, 0x0100 };
    word_source[300 + i] = edges[i];
    words_source[150 + i] = edges[i];
    pair_source[300 + 2 * i] = (UBYTE)(edges[i] >> 8);
    pair_source[301 + 2 * i] = (UBYTE)edges[i];
  }
  for(w = 0; w < 4; ++w)
  {
    ADDFUNC *routines[2];
    APTR sources[2];
    unsigned words = w & 1;

    switch(w)
    {
      case 0:
        routines[0] = routines[1] = AddLofiBytesStereo;
        sources[0] = pair_source;
        sources[1] = pair_source + 1;     /* byte pairs may start anywhere */
        break;
#ifdef MIX_WORD_HELPERS
      case 1:
        routines[0] = AddLofiWordStereo;
        routines[1] = AddLofiWordsStereo;
        sources[0] = word_source;
        sources[1] = words_source;
        break;
#endif
#ifdef AHI_MIX_MONO_TABLES
      case 2:
        routines[0] = AddLofiByteMono;
        routines[1] = AddLofiBytesMono;
        sources[0] = pair_source;
        sources[1] = pair_source + 1;
        break;
      case 3:
        routines[0] = AddLofiWordMono;
        routines[1] = AddLofiWordsMono;
        sources[0] = word_source;
        sources[1] = words_source;
        break;
#endif
      default:
        continue;               /* mono output keeps the 68020 assembly */
    }
    gains = words ? word_gains : byte_gains;
    for(g = 0; g < (words ? sizeof word_gains : sizeof byte_gains)
                   / sizeof *byte_gains; ++g)
    for(r = 0; r < 7; ++r)
    for(n = 0; n < 6; ++n)
    for(s = 0; s < 2; ++s)
    {
      LONG gl = gains[g][0], gr = gains[g][1];

      if(format_case(routines[s], sources[s], 0, gl, gr, adds[r], counts[n],
                     FALSE, FALSE, TRUE, words, "add")) return 1;
      /* The mixer only initializes a segment whose channel is audible,
         and 16-bit sources only at gains muls.w takes. */
      if(
#ifdef AHI_MIX_WORD_MULS
         ( !words || mul_gains(routines[s], gl, gr) ) &&
#endif
         ( table_side( gl, words )
           || ( !single_routine(routines[s]) && table_side( gr, words ) ) ) &&
         format_case(routines[s], sources[s], 0, gl, gr, adds[r], counts[n],
                     TRUE, FALSE, TRUE, words, "write")) return 1;
      /* Zero-crossing search and a missing allocation keep the routine. */
      if(format_case(routines[s], sources[s], 0, gl, gr, adds[r], counts[n],
                     FALSE, TRUE, TRUE, words, "stop at zero")) return 1;
      if(format_case(routines[s], sources[s], 0, gl, gr, adds[r], counts[n],
                     FALSE, FALSE, FALSE, words, "no tables")) return 1;
      /* A source based inside the output, and output written over its
         own source: the latter keeps the configured routine. */
      if(format_case(routines[s], sources[s], 1, gl, gr, adds[r], counts[n],
                     FALSE, FALSE, TRUE, words, "source in output")) return 1;
      if(format_case(routines[s], sources[s], 2, gl, gr, adds[r], counts[n],
                     FALSE, FALSE, TRUE, words, "overlap")) return 1;
    }
    /* Both routines, a quarter step and a whole step. */
    for(r = 0; r < 2; ++r)
      if(format_large(routines[r], words && r ? 4 : 2, 0x12345, 0x6789a,
                      r ? 0x100000000LL : 0x40000000LL, "large") ||
         ( words && ( format_large(routines[r], r ? 4 : 2, 0x5c29, -0x3d70,
                                   r ? 0x100000000LL : 0x40000000LL,
                                   "large word gains")
                      || format_large(routines[r], r ? 4 : 2, 0x8000, 0x10000,
                                      r ? 0x100000000LL : 0x40000000LL,
                                      "large high word gains") ) ))
        return 1;
  }
  /* A reversed source never reaches a table. */
  if(format_case(AddLofiBytesStereoB, pair_source, 0, 0x10000, 0x8000,
                 0x100000000LL, 17, FALSE, FALSE, TRUE, 0, "reverse"))
    return 1;
  return 0;
}

/* A sound hook that changes the channel, as AHI_SetSound() would: the next
   end of sound copies the channel's fields again. */
static void __attribute__((used))
StreamChange(struct Hook *hook, APTR audioctrl, UWORD *channel)
{
  (void) audioctrl;
  ++((struct AHIChannelData *)hook->h_Data)[*channel].cd_Changes;
}

extern void StreamHookEntry(void);
__asm__(".text\n"
        ".globl _StreamHookEntry\n"
        "_StreamHookEntry:\n"
        "movem.l d0-d7/a0-a6,-(sp)\n"
        "move.l a1,-(sp)\n"
        "move.l a2,-(sp)\n"
        "move.l a0,-(sp)\n"
        "jsr _StreamChange\n"
        "lea 12(sp),sp\n"
        "movem.l (sp)+,d0-d7/a0-a6\n"
        "rts\n");

/* Consecutive Mix() calls of four looping voices, as a player drives them,
   without tables, with them, and with them and a hook that changes each
   channel at every end of sound: every buffer must match, mono and
   stereo. The first two repeat the sound without copying its fields. */
static int stream_tests(void)
{
  static const ULONG rates[4] = { 8000, 11025, 16000, 20000 };
  static const LONG scales[4][2] = {
    { 0x800, 0 }, { 0x600, 0x200 }, { 0x200, 0x600 }, { 0, 0x800 }
  };
  /* Mono output from 8-bit samples, then stereo output from 8-bit,
     8-bit pairs, 16-bit and 16-bit pairs. */
  static ADDFUNC *const routines[5] = {
    AddLofiByteMono, AddLofiByteStereo, AddLofiBytesStereo,
    AddLofiWordStereo, AddLofiWordsStereo
  };
  static const ULONG types[5] = {
    AHIST_M8S, AHIST_M8S, AHIST_S8S, AHIST_M16S, AHIST_S16S
  };
  static WORD wave[512];
  static UWORD out[3][2 * 882 + 8];
  unsigned kind, coarse, pass, channel, call, i;

  for(i = 0; i < 512; ++i) wave[i] = (WORD)(i * 9277 ^ (i >> 3) * 4111);
  for(kind = 0; kind < 5; ++kind)
  for(coarse = 0; coarse < 2; ++coarse)
  {
    struct AHIPrivAudioCtrl ac[3];
    struct AHIChannelData cd[3][4];
    struct Hook hook;
    struct AHIMixTable tables[8];
    BOOL stereo = kind != 0;

    memset(ac, 0, sizeof ac);
    memset(cd, 0, sizeof cd);
    memset(tables, 0, sizeof tables);
    memset(&hook, 0, sizeof hook);
    hook.h_Entry = (HOOKFUNC)StreamHookEntry;
    hook.h_Data = cd[2];
    for(pass = 0; pass < 3; ++pass)
    {
      struct AHIPrivAudioCtrl *a = &ac[pass];
      a->ac.ahiac_Channels = 4;
      a->ac.ahiac_BuffType = stereo ? AHIST_S16S : AHIST_M16S;
      a->ac.ahiac_BuffSamples = 882;
      a->ahiac_BuffSizeNow = 882 * (stereo ? 4 : 2);
      a->ahiac_SetMasterVolume = 0x10000;
      a->ahiac_MixTables = pass ? tables : NULL;
      a->ahiac_WetList = &cd[pass][0];
      a->ac.ahiac_SoundFunc = pass == 2 ? &hook : NULL;
      for(channel = 0; channel < 4; ++channel)
      {
        struct AHIChannelData *c = &cd[pass][channel];
        /* 16-bit pairs reach gains beyond a WORD on two voices. */
        LONG gain = kind == 4 && (channel == 0 || channel == 3) ? 0x30 : 1;
        c->cd_Succ = channel < 3 ? c + 1 : NULL;
        c->cd_ChannelNo = channel;
        c->cd_FreqOK = c->cd_NextFreqOK = TRUE;
        c->cd_SoundOK = c->cd_NextSoundOK = TRUE;
        c->cd_DataStart = c->cd_NextDataStart = wave;
        c->cd_Type = c->cd_NextType = types[kind];
        c->cd_AddRoutine = c->cd_NextAddRoutine = (APTR)routines[kind];
        /* Steps as ahi.device sets them, 16.16, which the helpers wrap
           themselves, and full precision. */
        c->cd_Add = c->cd_NextAdd = coarse
          ? (Fixed64)((rates[channel] << 16) / 22050) << 16
          : ((Fixed64)rates[channel] << 32) / 22050;
        c->cd_LastOffset = c->cd_NextLastOffset = ((Fixed64)256 << 32) - 1;
        /* With full precision each voice repeats from its own first
           frame, as an offset passed to AHI_SetSound() makes it. */
        c->cd_Offset = c->cd_NextOffset = coarse ? 0 : (Fixed64)(channel * 3) << 32;
        c->cd_FirstOffsetI = coarse ? 0 : channel * 3;
        c->cd_Samples = CalcSamples(c->cd_Add, c->cd_Type, c->cd_LastOffset,
                                    c->cd_Offset);
        c->cd_ScaleLeft = c->cd_NextScaleLeft = gain * (stereo
          ? scales[channel][0] : scales[channel][0] + scales[channel][1]);
        c->cd_ScaleRight = c->cd_NextScaleRight =
          stereo ? gain * scales[channel][1] : 0;
      }
    }
    for(call = 0; call < 6; ++call)
    {
      memset(out, 0xa5, sizeof out);
      for(pass = 0; pass < 3; ++pass)
        Mix(NULL, &ac[pass], out[pass]);
      for(pass = 1; pass < 3; ++pass)
      {
        if(memcmp(out[0], out[pass], sizeof out[0]))
        {
          for(i = 0; i < 2 * 882 && out[0][i] == out[pass][i]; ++i);
          printf("FAIL stream kind%u coarse%u call%u pass%u word%u %04x %04x\n",
                 kind, coarse, call, pass, i, out[0][i], out[pass][i]);
          return 1;
        }
        ++checks;
      }
      for(channel = 0; channel < 4; ++channel)
      {
        struct AHIChannelData *c = &cd[1][channel], *f = &cd[2][channel];
        if(c->cd_Offset != f->cd_Offset || c->cd_Samples != f->cd_Samples ||
           c->cd_DelayedSamples != f->cd_DelayedSamples ||
           c->cd_FirstOffsetI != f->cd_FirstOffsetI)
        {
          printf("FAIL stream kind%u coarse%u call%u channel%u state\n",
                 kind, coarse, call, channel);
          return 1;
        }
        ++checks;
      }
    }
  }
  return 0;
}

int main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  if(segment_tests() || master_tests() || silence_tests() ||
     allocation_tests() || large_count_tests() || sample_count_tests() ||
     next_sample_tests() ||
     alias_tests() || mix_tests() || table_build_tests() || shared_cache_tests() ||
     alignment_tests() || initialization_tests() || backend_tests() ||
     format_tests() || step_overlap_tests() || stream_tests())
    return 20;
  printf("PASS mixertest %u comparisons\n", checks);
  return 0;
}
