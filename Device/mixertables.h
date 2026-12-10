#ifndef AHI_MIXERTABLES_H
#define AHI_MIXERTABLES_H

/* Shared cache for the 68020 add routine's signed-word gains.
   Zero marks an unused entry; zero-volume channels need no table. */
struct AHIMixTable
{
  WORD gain;
  WORD samples[256];
};

void BuildMixTable( WORD *samples, LONG gain );

#if defined(__mc68020__) || defined(__mc68030__) || \
    defined(__mc68040__) || defined(__mc68060__)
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
                            Fixed64 add, Fixed64 *offset, LONG channels );
/* Initialize complete stereo frames, including a zero-gain side. Unlike Add,
   Write is only used for an unwritten, nonaliasing first-wet-channel segment. */
LONG WriteLofiByteStereoTable( LONG samples, const WORD *left, const WORD *right,
                              const UBYTE *src, void **destination,
                              Fixed64 add, Fixed64 *offset, LONG channels );

#endif
