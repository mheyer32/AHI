/* Narrow native regression: link with the unchanged 68k add routines.
   Include the implementation to exercise its private segment dispatcher. */
#define AHI_MIXERTABLE_REFERENCE
#define AHIAllocVec FixtureAllocVec
#define AHIFreeVec FixtureFreeVec
#include "../../Device/mixer.c"
#include <stdio.h>
#include <stdlib.h>

static struct AHIMixTable cache[2];
static UBYTE source[4096];
static UWORD original[1100], optimized[1100], reference[1100];
static unsigned checks;

static int segment_tests(void)
{
  static const LONG gains[] = {0, 1, 255, 256, 257, 32768, 65536,
                               -1, -256, 0x7fff00, 0x800000, 0x800100,
                               0x7fffffff, (LONG)0x80000000UL};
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
                    ((WORD)(gains[g] >> 8) != 0 || (WORD)(gains[r] >> 8) != 0);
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
    if(AddLofiByteStereoTable(0, NULL, NULL, NULL, &dst, 0, &offset, 3) != 0 ||
       WriteLofiByteStereoTable(0, NULL, NULL, NULL, &dst, 0, &offset, 3) != 0 ||
       dst != original || offset != 0x123456789abcdefLL) return 1;
    ++checks;
  }
  return 0;
}

static int master_tests(void)
{
  static const ULONG types[] = {AHIST_M16S, AHIST_S16S, AHIST_M32S,
                                AHIST_S32S, AHIST_L7_1};
  static const LONG volumes[] = {0,1,15,16,0x8000,0xffff,0x10000,0x1000f,
                                 0x100ff,0x10100,0x20000,0x40000};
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
    for(i = 0; i < words; ++i)
    {
      LONG sample = t < 2 ? expected.w[i] * (volumes[v] >> 4)
                         : (expected.l[i] >> 12) * (volumes[v] >> 8);
      if(sample > 0x07ffffff) sample = 0x07ffffff;
      if(sample < (LONG)0xf8000000UL) sample = (LONG)0xf8000000UL;
      if(t < 2) expected.w[i] = sample >> 12;
      else expected.l[i] = (ULONG)sample << 4;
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
    if(routines[r](3, 0, 0, &start_l, &start_r, NULL, &dst,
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
    if(hifi[r](3, 0, 0, &start_l, &start_r, NULL, &dst,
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
  unsigned failure;
  for(failure = 0; failure <= 3; ++failure)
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
    if(initialized != (failure == 0 || failure == 3))
    {
      printf("FAIL allocation %u\n", failure);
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
      cd->cd_ScaleLeft = 0x1234;
      cd->cd_ScaleRight = 0x5678;
      cd->cd_DataStart = source;
      cd->cd_Add = (Fixed64)1 << 32;
      AddLofiByteStereo(8, cd->cd_ScaleLeft, cd->cd_ScaleRight,
                        &l, &r, source, &a, 0, cd->cd_Add, &phase, FALSE);
      if(AddChannelSamples(&ac, cd, 8, &b, FALSE, FALSE) != 8 ||
         cd->cd_Offset != phase || memcmp(original, optimized, sizeof original))
      {
        printf("FAIL allocation fallback %u\n", failure);
        return 1;
      }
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
  unsigned n, overwrite, rate;
  BuildMixTable(cache[0].samples, 1);
  BuildMixTable(cache[1].samples, 2);
  for(n = 0; n < sizeof counts / sizeof counts[0]; ++n)
  for(overwrite = 0; overwrite < 2; ++overwrite)
  for(rate = 0; rate < 2; ++rate)
  {
    LONG count = counts[n], i;
    UWORD *buffer = calloc(2*count + 4, sizeof(UWORD));
    UBYTE *data = malloc(rate ? count : 1);
    Fixed64 offset = 0xffffabcdLL;
    void *dst;
    if(buffer == NULL || data == NULL)
    {
      free(buffer);
      free(data);
      return 1;
    }
    memset(data, 255, rate ? count : 1);
    buffer[0] = buffer[1] = buffer[2*count+2] = buffer[2*count+3] = 0x5a5a;
    if(overwrite) memset(buffer + 2, 0x5a, count * 4);
    dst = buffer + 2;
    if((overwrite ? WriteLofiByteStereoTable : AddLofiByteStereoTable)(
           count, cache[0].samples, cache[1].samples, data, &dst,
           (Fixed64)rate << 32, &offset, 3) != count ||
       dst != buffer + 2 + 2*count ||
       offset != (((Fixed64)(rate * count) << 32) | 0xffffabcdLL) ||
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
    LONG expected = length < 0 || add == 0 ? 0
                  : (LONG)((ULONG)(length / add) + 1);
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

static int alias_tests(void)
{
  static const unsigned source_offsets[] = {0, 0, 4};
  static const unsigned destination_offsets[] = {0, 4, 0};
  static const Fixed64 adds[] = {0x40000000LL, 0x100000000LL, 0x200000000LL};
  unsigned n, i, rate;
  BuildMixTable(cache[0].samples, 256);
  BuildMixTable(cache[1].samples, 128);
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
                             adds[rate], &bphase, 3) != 32 ||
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
    0, 1, -1, 257, -257, 516, -516, 517, -517, 32767, -32768
  };
  WORD native[258];
  unsigned g, i;
  for(g = 0; g < sizeof gains / sizeof gains[0]; ++g)
  {
    native[0] = native[257] = 0x1234;
    BuildMixTable(native + 1, gains[g]);
    if(native[0] != 0x1234 || native[257] != 0x1234) return 1;
    for(i = 0; i < 256; ++i)
      if(native[i+1] != (WORD)((BYTE)i * gains[g]))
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
  for(scenario = 0; scenario < 19; ++scenario)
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

int main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  if(segment_tests() || master_tests() || silence_tests() ||
     allocation_tests() || large_count_tests() || sample_count_tests() ||
     alias_tests() || mix_tests() || table_build_tests() || shared_cache_tests() ||
     initialization_tests())
    return 20;
  printf("PASS mixertest %u comparisons\n", checks);
  return 0;
}
