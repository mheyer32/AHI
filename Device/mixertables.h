#ifndef AHI_MIXERTABLES_H
#define AHI_MIXERTABLES_H

/* Shared cache for exact signed-word gains in the native byte mixer.
   Zero marks an unused entry; zero-volume channels need no table. */
struct AHIMixTable
{
  WORD gain;
  WORD samples[256];
};

void BuildMixTable( WORD *samples, LONG gain );

/* A sound that repeats during one helper call: at each end of sound the
   helper moves the source back by bytes and mixes the next round, of
   samples frames, or one fewer when the phase word exceeds compare. The
   helper writes left, round, wraps (ends passed) and rest (frames left
   in the last round). Offsets are fixed in mixertables_68k.i. */
struct TableLoop
{
  LONG left;
  LONG round;
  LONG samples;
  LONG compare;
  LONG bytes;
  LONG wraps;
  LONG rest;
};

#if defined(__mc68000__)
static struct AHIMixTable *
FindMixTable( struct AHIPrivAudioCtrl *audioctrl, WORD gain,
              struct AHIMixTable *pinned )
{
  struct AHIMixTable *entry;
  ULONG i, count;
  count = 2UL * audioctrl->ac.ahiac_Channels;
  entry = audioctrl->ahiac_MixTables;
  for( i = 0; i < count; ++i, ++entry )
    if( entry->gain == gain )
      return entry;

  i = audioctrl->ahiac_NextMixTable;
  entry = &audioctrl->ahiac_MixTables[i];
  if( entry == pinned )
  {
    if( ++i == count ) i = 0;
    entry = &audioctrl->ahiac_MixTables[i];
  }
  audioctrl->ahiac_NextMixTable = i + 1 == count ? 0 : i + 1;
  BuildMixTable( entry->samples, gain );
  entry->gain = gain;
  return entry;
}
#endif

#ifdef AHI_MIXERTABLE_REFERENCE
/* The native helper retains Offset's low 16 fractional bits. */
static LONG
AddLofiByteStereoTableC( LONG samples, const WORD *left, const WORD *right,
                        const UBYTE *src, void **destination,
                        Fixed64 add, Fixed64 *offset )
{
  UWORD *dst = *destination;
  ULONG integer = (ULONG) (*offset >> 32);
  ULONG fraction = ((ULONG) *offset) >> 16;
  ULONG add_integer = (ULONG) (add >> 32);
  ULONG add_fraction = ((ULONG) add) >> 16;
  ULONG low = (ULONG) *offset & 0xffff;
  LONG i;

  for( i = 0; i < samples; ++i )
  {
    UBYTE sample = src[integer];
    if( left ) dst[0] = (UWORD) (dst[0] + left[sample]);
    if( right ) dst[1] = (UWORD) (dst[1] + right[sample]);
    dst += 2;
    fraction += add_fraction;
    integer += add_integer + (fraction >> 16);
    fraction &= 0xffff;
  }
  *destination = dst;
  *offset = ((Fixed64) integer << 32) | (fraction << 16) | low;
  return i;
}
#endif

LONG AddLofiByteStereoTable( LONG samples, const WORD *left, const WORD *right,
                            const UBYTE *src, void **destination,
                            Fixed64 add, Fixed64 *offset, LONG channels,
                            struct TableLoop *loop );
/* Initialize complete stereo frames, including a zero-gain side. Unlike Add,
   Write is only used for an unwritten, nonaliasing first-wet-channel segment. */
LONG WriteLofiByteStereoTable( LONG samples, const WORD *left, const WORD *right,
                              const UBYTE *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels,
                              struct TableLoop *loop );

LONG AddLofiBytesStereoTable( LONG samples, const WORD *left, const WORD *right,
                              const UBYTE *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels,
                              struct TableLoop *loop );
LONG WriteLofiBytesStereoTable( LONG samples, const WORD *left, const WORD *right,
                                const UBYTE *src, void **destination,
                                Fixed64 add, Fixed64 *offset, LONG channels,
                                struct TableLoop *loop );

#ifdef AHI_MIX_MONO_TABLES
/* Mono output, one word per frame, on the 68000 and 68010. */
LONG AddLofiByteMonoTable( LONG samples, const WORD *left, const WORD *right,
                           const UBYTE *src, void **destination,
                           Fixed64 add, Fixed64 *offset, LONG channels,
                           struct TableLoop *loop );
LONG WriteLofiByteMonoTable( LONG samples, const WORD *left, const WORD *right,
                             const UBYTE *src, void **destination,
                             Fixed64 add, Fixed64 *offset, LONG channels,
                             struct TableLoop *loop );
LONG AddLofiBytesMonoTable( LONG samples, const WORD *left, const WORD *right,
                            const UBYTE *src, void **destination,
                            Fixed64 add, Fixed64 *offset, LONG channels,
                            struct TableLoop *loop );
LONG WriteLofiBytesMonoTable( LONG samples, const WORD *left, const WORD *right,
                              const UBYTE *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels,
                              struct TableLoop *loop );
#endif

#if defined(AHI_MIX_WORD_MULS) || defined(AHI_MIX_LONG_MULS)
/* 16-bit sources to stereo output, one muls.w per sample. left and right
   address the gains, from -0x8000 to 0x7fff. */
LONG AddLofiWordStereoMul( LONG samples, const WORD *left, const WORD *right,
                           const WORD *src, void **destination,
                           Fixed64 add, Fixed64 *offset, LONG channels,
                           struct TableLoop *loop );
LONG WriteLofiWordStereoMul( LONG samples, const WORD *left, const WORD *right,
                             const WORD *src, void **destination,
                             Fixed64 add, Fixed64 *offset, LONG channels,
                             struct TableLoop *loop );
LONG AddLofiWordsStereoMul( LONG samples, const WORD *left, const WORD *right,
                            const WORD *src, void **destination,
                            Fixed64 add, Fixed64 *offset, LONG channels,
                            struct TableLoop *loop );
LONG WriteLofiWordsStereoMul( LONG samples, const WORD *left, const WORD *right,
                              const WORD *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels,
                              struct TableLoop *loop );
#endif

#ifdef AHI_MIX_WORD_MULS
/* 16-bit sources to mono output on the 68000 and 68010; the High helpers
   take gains from 0x8000 to 0x17fff, less 0x10000. */
LONG AddLofiWordMonoMul( LONG samples, const WORD *left, const WORD *right,
                         const WORD *src, void **destination,
                         Fixed64 add, Fixed64 *offset, LONG channels,
                         struct TableLoop *loop );
LONG WriteLofiWordMonoMul( LONG samples, const WORD *left, const WORD *right,
                           const WORD *src, void **destination,
                           Fixed64 add, Fixed64 *offset, LONG channels,
                           struct TableLoop *loop );
LONG AddLofiWordsMonoMul( LONG samples, const WORD *left, const WORD *right,
                          const WORD *src, void **destination,
                          Fixed64 add, Fixed64 *offset, LONG channels,
                          struct TableLoop *loop );
LONG WriteLofiWordsMonoMul( LONG samples, const WORD *left, const WORD *right,
                            const WORD *src, void **destination,
                            Fixed64 add, Fixed64 *offset, LONG channels,
                            struct TableLoop *loop );
LONG AddLofiWordStereoMulHigh( LONG samples, const WORD *left, const WORD *right,
                               const WORD *src, void **destination,
                               Fixed64 add, Fixed64 *offset, LONG channels,
                               struct TableLoop *loop );
LONG WriteLofiWordStereoMulHigh( LONG samples, const WORD *left, const WORD *right,
                                 const WORD *src, void **destination,
                                 Fixed64 add, Fixed64 *offset, LONG channels,
                                 struct TableLoop *loop );
LONG AddLofiWordsStereoMulHigh( LONG samples, const WORD *left, const WORD *right,
                                const WORD *src, void **destination,
                                Fixed64 add, Fixed64 *offset, LONG channels,
                                struct TableLoop *loop );
LONG WriteLofiWordsStereoMulHigh( LONG samples, const WORD *left, const WORD *right,
                                  const WORD *src, void **destination,
                                  Fixed64 add, Fixed64 *offset, LONG channels,
                                  struct TableLoop *loop );
LONG AddLofiWordMonoMulHigh( LONG samples, const WORD *left, const WORD *right,
                             const WORD *src, void **destination,
                             Fixed64 add, Fixed64 *offset, LONG channels,
                             struct TableLoop *loop );
LONG WriteLofiWordMonoMulHigh( LONG samples, const WORD *left, const WORD *right,
                               const WORD *src, void **destination,
                               Fixed64 add, Fixed64 *offset, LONG channels,
                               struct TableLoop *loop );
LONG AddLofiWordsMonoMulHigh( LONG samples, const WORD *left, const WORD *right,
                              const WORD *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels,
                              struct TableLoop *loop );
LONG WriteLofiWordsMonoMulHigh( LONG samples, const WORD *left, const WORD *right,
                                const WORD *src, void **destination,
                                Fixed64 add, Fixed64 *offset, LONG channels,
                                struct TableLoop *loop );
#endif

#ifdef AHI_MIX_LONG_MULS
/* 16-bit sources at other gains from the 68020: left and right address
   the LONG scales. */
LONG AddLofiWordStereoMulL( LONG samples, const LONG *left, const LONG *right,
                            const WORD *src, void **destination,
                            Fixed64 add, Fixed64 *offset, LONG channels,
                            struct TableLoop *loop );
LONG WriteLofiWordStereoMulL( LONG samples, const LONG *left, const LONG *right,
                              const WORD *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels,
                              struct TableLoop *loop );
LONG AddLofiWordsStereoMulL( LONG samples, const LONG *left, const LONG *right,
                             const WORD *src, void **destination,
                             Fixed64 add, Fixed64 *offset, LONG channels,
                             struct TableLoop *loop );
LONG WriteLofiWordsStereoMulL( LONG samples, const LONG *left, const LONG *right,
                               const WORD *src, void **destination,
                               Fixed64 add, Fixed64 *offset, LONG channels,
                               struct TableLoop *loop );
/* Additions for the 68040 and 68060, which store each word on its own. */
LONG AddLofiByteStereoTable040( LONG samples, const WORD *left, const WORD *right,
                                const UBYTE *src, void **destination,
                                Fixed64 add, Fixed64 *offset, LONG channels,
                                struct TableLoop *loop );
LONG AddLofiBytesStereoTable040( LONG samples, const WORD *left, const WORD *right,
                                 const UBYTE *src, void **destination,
                                 Fixed64 add, Fixed64 *offset, LONG channels,
                                 struct TableLoop *loop );
LONG AddLofiWordStereoMul040( LONG samples, const WORD *left, const WORD *right,
                              const WORD *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels,
                              struct TableLoop *loop );
LONG AddLofiWordsStereoMul040( LONG samples, const WORD *left, const WORD *right,
                               const WORD *src, void **destination,
                               Fixed64 add, Fixed64 *offset, LONG channels,
                               struct TableLoop *loop );
LONG AddLofiWordStereoMulL040( LONG samples, const LONG *left, const LONG *right,
                               const WORD *src, void **destination,
                               Fixed64 add, Fixed64 *offset, LONG channels,
                               struct TableLoop *loop );
LONG AddLofiWordsStereoMulL040( LONG samples, const LONG *left, const LONG *right,
                                const WORD *src, void **destination,
                                Fixed64 add, Fixed64 *offset, LONG channels,
                                struct TableLoop *loop );
#endif

#endif
