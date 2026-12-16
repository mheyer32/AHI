/*
     AHI - Hardware independent audio subsystem
     Copyright (C) 1996-2005 Martin Blom <martin@blom.org>
     
     This library is free software; you can redistribute it and/or
     modify it under the terms of the GNU Library General Public
     License as published by the Free Software Foundation; either
     version 2 of the License, or (at your option) any later version.
     
     This library is distributed in the hope that it will be useful,
     but WITHOUT ANY WARRANTY; without even the implied warranty of
     MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
     Library General Public License for more details.
     
     You should have received a copy of the GNU Library General Public
     License along with this library; if not, write to the
     Free Software Foundation, Inc., 59 Temple Place - Suite 330, Cambridge,
     MA 02139, USA.
*/

#include <config.h>

#include "addroutines.h"

/******************************************************************************
** Add-Routines ***************************************************************
******************************************************************************/

#if defined( __mc68000__ ) && !defined( __mc68020__ ) && \
    !defined( __mc68030__ ) && !defined( __mc68040__ ) && !defined( __mc68060__ )

/* The 68000 and 68010 use these routines in place of addroutines_68k.s and
   mix exactly as that assembly does, so that every m68k build produces the
   same output:
   - The phase has 16 fractional bits: the low word of Add is ignored and
     the low word of Offset is kept.
   - Byte sources multiply by the word of the scale with 13 fractional
     bits and drop 5 bits of the product, rounding down.
   - Stereo word sources mixed to mono scale each side before adding.
   - A reverse position lies in (integer, integer + 1], so fraction 0 is its
     upper end.  It is biased while mixing to let offseti remain its index. */

#define LOFI_STEP( add )                 ( ( add ) & ~ (Fixed64) 0xffff )
#define LOFI_BYTE( byte )                byte
#define LOFI_BYTE_GAIN( scale, sample )  ( ( (WORD) ( scale >> 3 ) * (WORD) sample ) >> 5 )
#define LOFI_BYTE_SUM( products )        ( products )
#define LOFI_WORDS_MONO( left, right )   ( ( ( left ) >> 16 ) + ( ( right ) >> 16 ) )
#define LOFI_REVERSE_START( offset )     LofiReverseStart( offset )
#define LOFI_REVERSE_END( offset )       LofiReverseEnd( offset )

static inline Fixed64
LofiReverseStart( Fixed64 offset )
{
  return offset + ( ( (ULONG) offset >> 16 ) != 0
                    ? - (Fixed64) 0x10000 : (Fixed64) 0xffff0000UL );
}

static inline Fixed64
LofiReverseEnd( Fixed64 offset )
{
  return offset + ( ( (ULONG) offset >> 16 ) == 0xffff
                    ? - (Fixed64) 0xffff0000UL : (Fixed64) 0x10000 );
}

#else

/* The expansions below are the original portable expressions. */

#define LOFI_STEP( add )                 add
#define LOFI_BYTE( byte )                byte << 8
#define LOFI_BYTE_GAIN( scale, sample )  scale * sample
#define LOFI_BYTE_SUM( products )        ( products ) >> 16
#define LOFI_WORDS_MONO( left, right )   ( left + right ) >> 16
#define LOFI_REVERSE_START( offset )     offset
#define LOFI_REVERSE_END( offset )       offset

#endif

/* Forward mixing code */

#define offseti ( (long) ( offset >> 32 ) )

LONG
AddLofiByteMono( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sample = LOFI_BYTE( src[ offseti ] );

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sample ) );

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}


LONG
AddLofiByteStereo( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code
  
  for( i = 0; i < Samples; i++)
  {
    sample = LOFI_BYTE( src[ offseti ] );

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sample ) );
    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleRight, sample ) );

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}


LONG
AddLofiBytesMono( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = LOFI_BYTE( src[ offseti * 2 + 0 ] );
    sampleR = LOFI_BYTE( src[ offseti * 2 + 1 ] );

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sampleL ) + LOFI_BYTE_GAIN( ScaleRight, sampleR ) );

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}


LONG
AddLofiBytesStereo( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = LOFI_BYTE( src[ offseti * 2 + 0 ] );
    sampleR = LOFI_BYTE( src[ offseti * 2 + 1 ] );

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sampleL ) );
    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleRight, sampleR ) );

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}


LONG
AddLofiWordMono( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sample = src[ offseti ];

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += ( ScaleLeft * sample ) >> 16;

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}


LONG
AddLofiWordStereo( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code
  
  for( i = 0; i < Samples; i++)
  {
    sample = src[ offseti ];

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += ( ScaleLeft * sample ) >> 16;
    *dst++ += ( ScaleRight * sample ) >> 16;

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}

LONG
AddLofiWordsMono( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = src[ offseti * 2 + 0 ];
    sampleR = src[ offseti * 2 + 1 ];

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += LOFI_WORDS_MONO( ScaleLeft * sampleL, ScaleRight * sampleR );

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}


LONG
AddLofiWordsStereo( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = *Offset;
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = src[ offseti * 2 + 0 ];
    sampleR = src[ offseti * 2 + 1 ];

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += ( ScaleLeft * sampleL ) >> 16;
    *dst++ += ( ScaleRight * sampleR ) >> 16;

    offset += LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = offset;

  return i;
}

/*****************************************************************************/

/* Backward mixing code */

LONG
AddLofiByteMonoB( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sample = LOFI_BYTE( src[ offseti ] );

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sample ) );

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}


LONG
AddLofiByteStereoB( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code
  
  for( i = 0; i < Samples; i++)
  {
    sample = LOFI_BYTE( src[ offseti ] );

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sample ) );
    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleRight, sample ) );

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}


LONG
AddLofiBytesMonoB( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = LOFI_BYTE( src[ offseti * 2 + 0 ] );
    sampleR = LOFI_BYTE( src[ offseti * 2 + 1 ] );

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sampleL ) + LOFI_BYTE_GAIN( ScaleRight, sampleR ) );

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}


LONG
AddLofiBytesStereoB( ADDARGS )
{
  BYTE    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = LOFI_BYTE( src[ offseti * 2 + 0 ] );
    sampleR = LOFI_BYTE( src[ offseti * 2 + 1 ] );

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleLeft, sampleL ) );
    *dst++ += LOFI_BYTE_SUM( LOFI_BYTE_GAIN( ScaleRight, sampleR ) );

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}


LONG
AddLofiWordMonoB( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sample = src[ offseti ];

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += ( ScaleLeft * sample ) >> 16;

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}


LONG
AddLofiWordStereoB( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpoint, sample;

  lastpoint = 0;                      // 0 doesn't affect the StopAtZero code
  
  for( i = 0; i < Samples; i++)
  {
    sample = src[ offseti ];

    if( StopAtZero &&
        ( ( lastpoint < 0 && sample >= 0 ) ||
          ( lastpoint > 0 && sample <= 0 ) ) )
    {
      break;
    }

    lastpoint = sample;

    *dst++ += ( ScaleLeft * sample ) >> 16;
    *dst++ += ( ScaleRight * sample ) >> 16;

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}


LONG
AddLofiWordsMonoB( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = src[ offseti * 2 + 0 ];
    sampleR = src[ offseti * 2 + 1 ];

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += LOFI_WORDS_MONO( ScaleLeft * sampleL, ScaleRight * sampleR );

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}


LONG
AddLofiWordsStereoB( ADDARGS )
{
  WORD    *src    = Src;
  WORD    *dst    = *Dst;
  Fixed64  offset = LOFI_REVERSE_START( *Offset );
  int      i;
  LONG     lastpointL, lastpointR, sampleL, sampleR;

  lastpointL = lastpointR = 0;        // 0 doesn't affect the StopAtZero code

  for( i = 0; i < Samples; i++)
  {
    sampleL = src[ offseti * 2 + 0 ];
    sampleR = src[ offseti * 2 + 1 ];

    if( StopAtZero &&
        ( ( lastpointL < 0 && sampleL >= 0 ) ||
          ( lastpointR < 0 && sampleR >= 0 ) ||
          ( lastpointL > 0 && sampleL <= 0 ) ||
          ( lastpointR > 0 && sampleR <= 0 ) ) )
    {
      break;
    }

    lastpointL = sampleL;
    lastpointR = sampleR;

    *dst++ += ( ScaleLeft * sampleL ) >> 16;
    *dst++ += ( ScaleRight * sampleR ) >> 16;

    offset -= LOFI_STEP( Add );
  }

  *Dst    = dst;
  *Offset = LOFI_REVERSE_END( offset );

  return i;
}

/*****************************************************************************/
