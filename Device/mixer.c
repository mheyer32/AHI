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

#include <string.h>
#include <stddef.h>

#include <dos/dos.h>
#include <dos/dostags.h>
#include <exec/execbase.h>
#include <exec/memory.h>

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/utility.h>
#define __NOLIBBASE__
#define __NOGLOBALIFACE__
#include <proto/ahi.h>
#undef  __NOLIBBASE__
#undef  __NOGLOBALIFACE__

#include "ahi_def.h"
#include "mixertables.h"

#include "addroutines.h"
#include "debug.h"
#include "dsp.h"
#include "header.h"
#include "misc.h"
#include "mixer.h"
#include "sound.h"

#if defined( ENABLE_WARPUP )
# include "warpup.h"
#endif

#define min(a,b) (((a)<(b))?(a):(b))
#define max(a,b) (((a)>(b))?(a):(b))

/******************************************************************************
** Prototypes *****************************************************************
******************************************************************************/

void
CallSoundHook( struct AHIPrivAudioCtrl *audioctrl,
               void* arg )
{
  // Read once: the program can take it away now, if the driver mixes in a task
  struct Hook *hook = audioctrl->ac.ahiac_SoundFunc;

  if( hook == NULL )
  {
    return;
  }

  switch( MixBackend )
  {
    case MB_NATIVE:
      CallHookPkt( hook,
                   audioctrl,
                   arg );
      break;

#if defined( ENABLE_WARPUP )
    case MB_WARPUP:
      WarpUpCallSoundHook( audioctrl, arg );
      break;
#endif
  }
}


void
MixerFunc( struct Hook*             hook,
           struct AHIPrivAudioCtrl* audioctrl,
           void*                    dst )
{
  switch( MixBackend )
  {
    case MB_NATIVE:
      Mix( hook, audioctrl, dst );
      DoMasterVolume( dst, audioctrl );
      DoOutputBuffer( dst, audioctrl );
      DoChannelInfo( audioctrl );
      break;
      
#if defined( ENABLE_WARPUP )
    case MB_WARPUP:
      WarpUpCallMixer( audioctrl, dst );
      DoOutputBuffer( dst, audioctrl );
      DoChannelInfo( audioctrl );
      break;
#endif
  }
}

/* Output buffers the table helpers write: stereo, and mono on the 68000
   and 68010. */
#ifdef AHI_MIX_MONO_TABLES
#define TABLE_BUFFER( type ) ( (type) == AHIST_S16S || (type) == AHIST_M16S )
#else
#define TABLE_BUFFER( type ) ( (type) == AHIST_S16S )
#endif

/******************************************************************************
** InitMixroutine *************************************************************
******************************************************************************/

// This function is used to initialize the mixer routine (called from 
// AHI_AllocAudio()).

BOOL
InitMixroutine( struct AHIPrivAudioCtrl *audioctrl )
{
  BOOL rc = FALSE;

  // Allocate and initialize the AHIChannelData structures
  // This structure could be accessed from from interrupts!

  ULONG data_flags = MEMF_ANY;
  
  switch( MixBackend )
  {
    case MB_NATIVE:
      data_flags = MEMF_PUBLIC | MEMF_CLEAR;
      break;
      
#if defined( ENABLE_WARPUP )
    case MB_WARPUP:
      // Non-cached from both the PPC and m68k side
      data_flags = MEMF_PUBLIC | MEMF_CLEAR | MEMF_CHIP;
      break;
#endif
  }

  audioctrl->ahiac_ChannelDatas = AHIAllocVec(
      audioctrl->ac.ahiac_Channels * sizeof( struct AHIChannelData ),
      data_flags );

  // Allocate and initialize the AHISoundData structures
  // This structure could be accessed from from interrupts!

  audioctrl->ahiac_SoundDatas = AHIAllocVec(
      audioctrl->ac.ahiac_Sounds * sizeof( struct AHISoundData ),
      data_flags );

  audioctrl->ahiac_MixTables = NULL;
  audioctrl->ahiac_NextMixTable = 0;
  if( audioctrl->ahiac_ChannelDatas == NULL
      || audioctrl->ahiac_SoundDatas == NULL )
    return FALSE;
#if defined(__mc68000__)
  /* Optional acceleration: low-memory machines retain the original mixer. */
  if( MixBackend == MB_NATIVE && TABLE_BUFFER( audioctrl->ac.ahiac_BuffType ) )
    audioctrl->ahiac_MixTables = AHIAllocVec(
        2UL * audioctrl->ac.ahiac_Channels * sizeof( struct AHIMixTable ),
        data_flags );
#endif

  // Now link the list and fill in the channel number for each structure.

  if( audioctrl->ahiac_ChannelDatas != NULL
      && audioctrl->ahiac_SoundDatas != NULL )
  {
    struct AHIChannelData *cd;
    struct AHISoundData   *sd;
    int                    i;

    cd = audioctrl->ahiac_ChannelDatas;

    audioctrl->ahiac_WetList = cd;
    audioctrl->ahiac_DryList = NULL;

    for(i = 0; i < audioctrl->ac.ahiac_Channels - 1; i++)
    {
      // Set Channel No
      cd->cd_ChannelNo = i;

      // Set link to next channel
      cd->cd_Succ = cd + 1;
      cd++;
    }

    // Set the last No
    cd->cd_ChannelNo = i;

    // Clear the last link;
    cd->cd_Succ = NULL;


    sd = audioctrl->ahiac_SoundDatas;

    for( i = 0; i < audioctrl->ac.ahiac_Sounds; i++)
    {
      sd->sd_Type = AHIST_NOTYPE;
      sd++;
    }
  }
  else
  {
    return FALSE;       // AHI_FreeAudio() calls CleanUpMixroutine()
  }


  switch( MixBackend )
  {
    case MB_NATIVE:
      rc = TRUE;
      break;
      
#if defined( ENABLE_WARPUP )
    case MB_WARPUP:
      rc = WarpUpInit( audioctrl );
      break;
#endif
  }

  return rc;
}


/******************************************************************************
** CleanUpMixroutine **********************************************************
******************************************************************************/

// This function is used to clean up after the mixer routine (called from 
// AHI_FreeAudio()).

void
CleanUpMixroutine( struct AHIPrivAudioCtrl *audioctrl )
{
  switch( MixBackend )
  {
    case MB_NATIVE:
      break;
      
#if defined( ENABLE_WARPUP )
    case MB_WARPUP:
      WarpUpCleanUp( audioctrl );
      break;
#endif
  }

  AHIFreeVec( audioctrl->ahiac_SoundDatas );
  audioctrl->ahiac_SoundDatas = NULL;

  AHIFreeVec( audioctrl->ahiac_ChannelDatas );
  audioctrl->ahiac_ChannelDatas = NULL;

  AHIFreeVec( audioctrl->ahiac_MixTables );
  audioctrl->ahiac_MixTables = NULL;
}


/******************************************************************************
** SelectAddRoutine ***********************************************************
******************************************************************************/

// This routine gets called each time there is reason to believe that a new
// add-routine should be used (new sound selected, volume changed,
// mastervolume changed)

// Based on VolumeLeft, VolumeRight and SampleType, fill in ScaleLeft,
// ScaleRight and AddRoutine.

void
SelectAddRoutine ( Fixed     VolumeLeft,
                   Fixed     VolumeRight,
                   ULONG     SampleType,
                   struct    AHIPrivAudioCtrl *audioctrl,
                   LONG     *ScaleLeft,
                   LONG     *ScaleRight,
                   ADDFUNC **AddRoutine )

{
  // This version only cares about the sample format and does not use any
  // optimized add-routines.

  // Scale the volume. The factors cancel when the master volume matches
  // the channels per hardware channel, as in device mode at 0 dB; the
  // multiplication and division would cost a 68000 two library calls.

  {
    LONG master  = audioctrl->ahiac_MasterVolume >> 8;
    LONG divisor = audioctrl->ahiac_Channels2 << 8;

    if( master != divisor )
    {
      VolumeLeft  = VolumeLeft  * master / divisor;
      VolumeRight = VolumeRight * master / divisor;
    }
  }

  // First, select HiFi or LoFi...

  if( audioctrl->ac.ahiac_Flags & AHIACF_HIFI )
  {

    // Then, check the output format...

    switch(audioctrl->ac.ahiac_BuffType)
    {

      case AHIST_M32S:

        // ...and then the source format.

        switch(SampleType)
        {
          case AHIST_M8S:
          case AHIST_BW|AHIST_M8S:
            *ScaleLeft  = VolumeLeft + VolumeRight;
            *ScaleRight = 0;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddByteMonoBPtr;
            else
              *AddRoutine = AddByteMonoPtr;
            break;

          case AHIST_S8S:
          case AHIST_BW|AHIST_S8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddBytesMonoBPtr;
            else
              *AddRoutine = AddBytesMonoPtr;
            break;

          case AHIST_M16S:
          case AHIST_BW|AHIST_M16S:
            *ScaleLeft  = VolumeLeft + VolumeRight;
            *ScaleRight = 0;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddWordMonoBPtr;
            else
              *AddRoutine = AddWordMonoPtr;
            break;

          case AHIST_S16S:
          case AHIST_BW|AHIST_S16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddWordsMonoBPtr;
            else
              *AddRoutine = AddWordsMonoPtr;
            break;

#ifndef AHI_MIX_NO_32BIT_71
          case AHIST_M32S:
          case AHIST_BW|AHIST_M32S:
            *ScaleLeft  = VolumeLeft + VolumeRight;
            *ScaleRight = 0;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLongMonoBPtr;
            else
              *AddRoutine = AddLongMonoPtr;
            break;

          case AHIST_S32S:
          case AHIST_BW|AHIST_S32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLongsMonoBPtr;
            else
              *AddRoutine = AddLongsMonoPtr;
            break;

          case AHIST_L7_1:
          case AHIST_BW|AHIST_L7_1:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = Add71MonoBPtr;
            else
              *AddRoutine = Add71MonoPtr;
            break;
#endif

          default:
            *ScaleLeft  = 0;
            *ScaleRight = 0;
            *AddRoutine = NULL;
            break;
        }
        break;

      case AHIST_S32S:

        // ...and then the source format.

        switch(SampleType)
        {
          case AHIST_M8S:
          case AHIST_BW|AHIST_M8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddByteStereoBPtr;
            else
              *AddRoutine = AddByteStereoPtr;
            break;

          case AHIST_S8S:
          case AHIST_BW|AHIST_S8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddBytesStereoBPtr;
            else
              *AddRoutine = AddBytesStereoPtr;
            break;

          case AHIST_M16S:
          case AHIST_BW|AHIST_M16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddWordStereoBPtr;
            else
              *AddRoutine = AddWordStereoPtr;
            break;

          case AHIST_S16S:
          case AHIST_BW|AHIST_S16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddWordsStereoBPtr;
            else
              *AddRoutine = AddWordsStereoPtr;
            break;

#ifndef AHI_MIX_NO_32BIT_71
          case AHIST_M32S:
          case AHIST_BW|AHIST_M32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLongStereoBPtr;
            else
              *AddRoutine = AddLongStereoPtr;
            break;

          case AHIST_S32S:
          case AHIST_BW|AHIST_S32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLongsStereoBPtr;
            else
              *AddRoutine = AddLongsStereoPtr;
            break;

          case AHIST_L7_1:
          case AHIST_BW|AHIST_L7_1:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = Add71StereoBPtr;
            else
              *AddRoutine = Add71StereoPtr;
            break;
#endif

          default:
            *ScaleLeft  = 0;
            *ScaleRight = 0;
            *AddRoutine = NULL;
            break;
        }
        break;

#ifndef AHI_MIX_NO_32BIT_71
      case AHIST_L7_1:

        // ...and then the source format.

        switch(SampleType)
        {
          case AHIST_M8S:
          case AHIST_BW|AHIST_M8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
	      *AddRoutine = AddByte71BPtr;
	    else
	      *AddRoutine = AddByte71Ptr;
            break;

          case AHIST_S8S:
          case AHIST_BW|AHIST_S8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
	      *AddRoutine = AddBytes71BPtr;
	    else
	      *AddRoutine = AddBytes71Ptr;
            break;

          case AHIST_M16S:
          case AHIST_BW|AHIST_M16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
	      *AddRoutine = AddWord71BPtr;
	    else
	      *AddRoutine = AddWord71Ptr;
            break;

          case AHIST_S16S:
          case AHIST_BW|AHIST_S16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
	      *AddRoutine = AddWords71BPtr;
	    else
	      *AddRoutine = AddWords71Ptr;
            break;

          case AHIST_M32S:
          case AHIST_BW|AHIST_M32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
	      *AddRoutine = AddLong71BPtr;
	    else
	      *AddRoutine = AddLong71Ptr;
            break;

          case AHIST_S32S:
          case AHIST_BW|AHIST_S32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
	      *AddRoutine = AddLongs71BPtr;
	    else
	      *AddRoutine = AddLongs71Ptr;
            break;

          case AHIST_L7_1:
          case AHIST_BW|AHIST_L7_1:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
	      *AddRoutine = Add7171BPtr;
	    else
	      *AddRoutine = Add7171Ptr;
            break;
	    
          default:
            *ScaleLeft  = 0;
            *ScaleRight = 0;
            *AddRoutine = NULL;
            break;
        }
        break;
	
#endif
      default:
        *ScaleLeft  = 0;
        *ScaleRight = 0;
        *AddRoutine = NULL;
        break;
    }
  }
  else
  {

    // Then, check the output format...

    switch(audioctrl->ac.ahiac_BuffType)
    {

      case AHIST_M16S:

        // ...and then the source format.

        switch(SampleType)
        {
          case AHIST_M8S:
          case AHIST_BW|AHIST_M8S:
            *ScaleLeft  = VolumeLeft + VolumeRight;
            *ScaleRight = 0;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiByteMonoBPtr;
            else
              *AddRoutine = AddLofiByteMonoPtr;
            break;

          case AHIST_S8S:
          case AHIST_BW|AHIST_S8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiBytesMonoBPtr;
            else
              *AddRoutine = AddLofiBytesMonoPtr;
            break;

          case AHIST_M16S:
          case AHIST_BW|AHIST_M16S:
            *ScaleLeft  = VolumeLeft + VolumeRight;
            *ScaleRight = 0;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiWordMonoBPtr;
            else
              *AddRoutine = AddLofiWordMonoPtr;
            break;

          case AHIST_S16S:
          case AHIST_BW|AHIST_S16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiWordsMonoBPtr;
            else
              *AddRoutine = AddLofiWordsMonoPtr;
            break;

#ifndef AHI_MIX_NO_32BIT_71
          case AHIST_M32S:
          case AHIST_BW|AHIST_M32S:
            *ScaleLeft  = VolumeLeft + VolumeRight;
            *ScaleRight = 0;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiLongMonoBPtr;
            else
              *AddRoutine = AddLofiLongMonoPtr;
            break;

          case AHIST_S32S:
          case AHIST_BW|AHIST_S32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiLongsMonoBPtr;
            else
              *AddRoutine = AddLofiLongsMonoPtr;
            break;
#endif

          default:
            *ScaleLeft  = 0;
            *ScaleRight = 0;
            *AddRoutine = NULL;
            break;
        }
        break;

      case AHIST_S16S:

        // ...and then the source format.

        switch(SampleType)
        {
          case AHIST_M8S:
          case AHIST_BW|AHIST_M8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiByteStereoBPtr;
            else
              *AddRoutine = AddLofiByteStereoPtr;
            break;

          case AHIST_S8S:
          case AHIST_BW|AHIST_S8S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiBytesStereoBPtr;
            else
              *AddRoutine = AddLofiBytesStereoPtr;
            break;

          case AHIST_M16S:
          case AHIST_BW|AHIST_M16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiWordStereoBPtr;
            else
              *AddRoutine = AddLofiWordStereoPtr;
            break;

          case AHIST_S16S:
          case AHIST_BW|AHIST_S16S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiWordsStereoBPtr;
            else
              *AddRoutine = AddLofiWordsStereoPtr;
            break;

#ifndef AHI_MIX_NO_32BIT_71
          case AHIST_M32S:
          case AHIST_BW|AHIST_M32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiLongStereoBPtr;
            else
              *AddRoutine = AddLofiLongStereoPtr;
            break;

          case AHIST_S32S:
          case AHIST_BW|AHIST_S32S:
            *ScaleLeft  = VolumeLeft;
            *ScaleRight = VolumeRight;
            if(SampleType & AHIST_BW)
              *AddRoutine = AddLofiLongsStereoBPtr;
            else
              *AddRoutine = AddLofiLongsStereoPtr;
            break;
#endif

          default:
            *ScaleLeft  = 0;
            *ScaleRight = 0;
            *AddRoutine = NULL;
            break;
        }
        break;

      default:
        *ScaleLeft  = 0;
        *ScaleRight = 0;
        *AddRoutine = NULL;
        break;
    }
  }
}


#if defined(__mc68000__)
#ifdef AHI_MIX_WORD_MULS
/* The muls.w helpers of each 16-bit routine: Add and Write for gains that
   fit a WORD, then for gains from 0x8000 to 0x17fff. */
static const APTR WordStereoMul[4] = {
  (APTR) AddLofiWordStereoMul, (APTR) WriteLofiWordStereoMul,
  (APTR) AddLofiWordStereoMulHigh, (APTR) WriteLofiWordStereoMulHigh
};
static const APTR WordsStereoMul[4] = {
  (APTR) AddLofiWordsStereoMul, (APTR) WriteLofiWordsStereoMul,
  (APTR) AddLofiWordsStereoMulHigh, (APTR) WriteLofiWordsStereoMulHigh
};
static const APTR WordMonoMul[4] = {
  (APTR) AddLofiWordMonoMul, (APTR) WriteLofiWordMonoMul,
  (APTR) AddLofiWordMonoMulHigh, (APTR) WriteLofiWordMonoMulHigh
};
static const APTR WordsMonoMul[4] = {
  (APTR) AddLofiWordsMonoMul, (APTR) WriteLofiWordsMonoMul,
  (APTR) AddLofiWordsMonoMulHigh, (APTR) WriteLofiWordsMonoMulHigh
};

/* Gains the muls.w helpers take: a WORD on both sides, or 0x8000 to
   0x17fff on each audible side. */
#define WORD_GAIN( g ) ( (ULONG) (g) + 0x8000UL < 0x10000UL )
#define HIGH_GAIN( g ) ( (g) == 0 || (ULONG) (g) - 0x8000UL < 0x10000UL )
#define MUL_GAINS( l, r ) ( ( WORD_GAIN( l ) && WORD_GAIN( r ) ) \
                            || ( HIGH_GAIN( l ) && HIGH_GAIN( r ) ) )
#endif

#ifdef AHI_MIX_LONG_MULS
/* The 16-bit helpers of each routine: Add and Write for gains that fit a
   WORD (muls.w), then for any other gain (muls.l). The 68040 and 68060
   add with word stores. */
static const APTR WordStereoMul[4] = {
  (APTR) AddLofiWordStereoMul, (APTR) WriteLofiWordStereoMul,
  (APTR) AddLofiWordStereoMulL, (APTR) WriteLofiWordStereoMulL
};
static const APTR WordsStereoMul[4] = {
  (APTR) AddLofiWordsStereoMul, (APTR) WriteLofiWordsStereoMul,
  (APTR) AddLofiWordsStereoMulL, (APTR) WriteLofiWordsStereoMulL
};
static const APTR WordStereoMul040[4] = {
  (APTR) AddLofiWordStereoMul040, (APTR) WriteLofiWordStereoMul,
  (APTR) AddLofiWordStereoMulL040, (APTR) WriteLofiWordStereoMulL
};
static const APTR WordsStereoMul040[4] = {
  (APTR) AddLofiWordsStereoMul040, (APTR) WriteLofiWordsStereoMul,
  (APTR) AddLofiWordsStereoMulL040, (APTR) WriteLofiWordsStereoMulL
};

#define WORD_GAIN( g ) ( (ULONG) (g) + 0x8000UL < 0x10000UL )
#endif

/* Find the table path of the channel's routine: LoFi routines whose
   forward segments mix through tables, when their tables were allocated.
   Other routines get a frame size of zero and keep the routine. This runs
   only when the routine changes; inlined, it costs the mixing loops
   registers. */
static void __attribute__((noinline))
TableClass( struct AHIPrivAudioCtrl *audioctrl, struct AHIChannelData *cd )
{
  APTR routine = cd->cd_AddRoutine;
#ifdef AHI_MIX_LONG_MULS
  /* The 68040 and 68060 add each output word on its own; the 68020 and
     68030 read and write both words at once. */
  BOOL fast = ( SysBase->AttnFlags & AFF_68040 ) != 0;
#endif

  cd->cd_TableRoutine = routine;
  cd->cd_TableFrame = 0;
  cd->cd_TableWords = FALSE;
  cd->cd_TableSingle = FALSE;
  if( audioctrl->ahiac_MixTables != NULL )
  {
    if( routine == (APTR) AddLofiByteStereo )
    {
      cd->cd_TableFrame = 1;
      cd->cd_TableAdd = (APTR) AddLofiByteStereoTable;
      cd->cd_TableWrite = (APTR) WriteLofiByteStereoTable;
#ifdef AHI_MIX_LONG_MULS
      if( fast )
        cd->cd_TableAdd = (APTR) AddLofiByteStereoTable040;
#endif
    }
    else if( routine == (APTR) AddLofiBytesStereo )
    {
      cd->cd_TableFrame = 2;
      cd->cd_TableAdd = (APTR) AddLofiBytesStereoTable;
      cd->cd_TableWrite = (APTR) WriteLofiBytesStereoTable;
#ifdef AHI_MIX_LONG_MULS
      if( fast )
        cd->cd_TableAdd = (APTR) AddLofiBytesStereoTable040;
#endif
    }
#ifdef AHI_MIX_MONO_TABLES
    else if( routine == (APTR) AddLofiByteMono )
    {
      cd->cd_TableFrame = 1;
      cd->cd_TableSingle = TRUE;
      cd->cd_TableAdd = (APTR) AddLofiByteMonoTable;
      cd->cd_TableWrite = (APTR) WriteLofiByteMonoTable;
    }
    else if( routine == (APTR) AddLofiBytesMono )
    {
      cd->cd_TableFrame = 2;
      cd->cd_TableAdd = (APTR) AddLofiBytesMonoTable;
      cd->cd_TableWrite = (APTR) WriteLofiBytesMonoTable;
    }
#endif
  }
#ifdef AHI_MIX_LONG_MULS
  /* 16-bit sources need no table; they follow the byte tables' switch. */
  if( cd->cd_TableFrame == 0 && audioctrl->ahiac_MixTables != NULL )
  {
    if( routine == (APTR) AddLofiWordStereo )
    {
      cd->cd_TableFrame = 2;
      cd->cd_TableWords = TRUE;
      cd->cd_TableMul = fast ? WordStereoMul040 : WordStereoMul;
    }
    else if( routine == (APTR) AddLofiWordsStereo )
    {
      cd->cd_TableFrame = 4;
      cd->cd_TableWords = TRUE;
      cd->cd_TableMul = fast ? WordsStereoMul040 : WordsStereoMul;
    }
  }
#endif
#ifdef AHI_MIX_WORD_MULS
  /* 16-bit sources need no table; they follow the byte tables' switch. */
  if( cd->cd_TableFrame == 0 && audioctrl->ahiac_MixTables != NULL )
  {
    cd->cd_TableWords = TRUE;
    if( routine == (APTR) AddLofiWordStereo )
    {
      cd->cd_TableFrame = 2;
      cd->cd_TableMul = WordStereoMul;
    }
    else if( routine == (APTR) AddLofiWordsStereo )
    {
      cd->cd_TableFrame = 4;
      cd->cd_TableMul = WordsStereoMul;
    }
    else if( routine == (APTR) AddLofiWordMono )
    {
      cd->cd_TableFrame = 2;
      cd->cd_TableSingle = TRUE;
      cd->cd_TableMul = WordMonoMul;
    }
    else if( routine == (APTR) AddLofiWordsMono )
    {
      cd->cd_TableFrame = 4;
      cd->cd_TableMul = WordsMonoMul;
    }
    else
      cd->cd_TableWords = FALSE;
  }
#endif
}

/* The source frame size of the channel's table path, or zero. */
static LONG
TableFrameSize( struct AHIPrivAudioCtrl *audioctrl, struct AHIChannelData *cd )
{
  if( cd->cd_TableRoutine != cd->cd_AddRoutine )
    TableClass( audioctrl, cd );
  return cd->cd_TableFrame;
}

/* The gains of a table path: the scale itself for 16-bit sources, the
   word that the byte routines multiply by (the scale with 13 fractional
   bits) for byte sources. A single-source mono routine mixes with the
   left scale only. Call after TableFrameSize(). */
static void
TableGains( struct AHIChannelData *cd, LONG *left, LONG *right )
{
  *left = cd->cd_ScaleLeft;
  *right = cd->cd_TableSingle ? 0 : cd->cd_ScaleRight;
  if( !cd->cd_TableWords )
  {
    *left = (WORD) ( *left >> 3 );
    *right = (WORD) ( *right >> 3 );
  }
}

/* The helpers for wider frames read each frame after writing the previous
   one. Output that overlaps the source therefore keeps the configured
   routine, which reads a frame before it writes. A step above one skips
   source frames and its fraction adds at most one more frame per step, so
   the extent is wider than the last byte a call can read. */
static BOOL
TableOverlap( struct AHIChannelData *cd, LONG frame, void **dst, LONG samples )
{
  ULONG step   = 1 + (ULONG) ( cd->cd_Add >> 32 );
  ULONG first  = (ULONG) cd->cd_DataStart + frame * (ULONG) ( cd->cd_Offset >> 32 );
  ULONG dest   = (ULONG) *dst;
  ULONG extent = frame * ( (ULONG) samples * step + 1 );

  return first < dest + 4 * (ULONG) samples
         && dest < first + extent;
}

/* A channel's table helper call: the helper, the addresses of its gains
   or tables, the output channels it writes, and a repeating sound to
   wrap, if any. The gains it addresses live here. */
struct TableCall
{
  APTR              helper;
  const void       *left;
  const void       *right;
  LONG              channels;
  struct TableLoop *loop;
  LONG              gains[2];
  WORD              words[2];
};

/* The 16-bit part of TablePrepare(), out of line so that the byte path
   keeps its gains in registers. */
static BOOL __attribute__((noinline))
TablePrepareWords( struct AHIChannelData *cd, LONG left, LONG right,
                   BOOL initialize, struct TableCall *call )
{
#ifdef AHI_MIX_WORD_MULS
  /* One muls.w per sample. Gains from 0x8000 are multiplied less 0x10000,
     and the helpers add the sample back; a silent side takes either form.
     Other gains keep the routine, and Mix() does not initialize through
     them. */
  ULONG high = !( WORD_GAIN( left ) && WORD_GAIN( right ) );

  if( !MUL_GAINS( left, right ) )
    return FALSE;
  call->words[0] = (WORD) ( (ULONG) left - ( high ? 0x10000UL : 0 ) );
  call->words[1] = (WORD) ( (ULONG) right - ( high ? 0x10000UL : 0 ) );
  call->left = &call->words[0];
  call->right = &call->words[1];
  call->helper = cd->cd_TableMul[2 * high + ( initialize ? 1 : 0 )];
#endif
#ifdef AHI_MIX_LONG_MULS
  /* One muls.w per sample at gains that fit a WORD, as with most channel
     counts, and one muls.l by the scales otherwise. */
  ULONG wide = !( WORD_GAIN( left ) && WORD_GAIN( right ) );

  call->helper = cd->cd_TableMul[2 * wide + ( initialize ? 1 : 0 )];
  if( wide )
  {
    call->gains[0] = left;
    call->gains[1] = right;
    call->left = &call->gains[0];
    call->right = &call->gains[1];
  }
  else
  {
    call->words[0] = (WORD) left;
    call->words[1] = (WORD) right;
    call->left = &call->words[0];
    call->right = &call->words[1];
  }
#endif
  return TRUE;
}

/* Prepare the table path for a segment of the channel. FALSE leaves the
   segment to the configured routine: no table path, zero-crossing search,
   a silent channel, or output over the source. Mix() initializes only
   through an audible table path. */
static __inline__ BOOL __attribute__((always_inline))
TablePrepare( struct AHIPrivAudioCtrl *audioctrl, struct AHIChannelData *cd,
              LONG samples, void **dst, BOOL stop_at_zero, BOOL initialize,
              struct TableCall *call )
{
  LONG frame = TableFrameSize( audioctrl, cd );
  LONG left, right;

  if( frame == 0 || ( stop_at_zero && !initialize ) )
    return FALSE;
  TableGains( cd, &left, &right );
  if( !initialize
      && ( ( left == 0 && right == 0 )
           || ( frame != 1 && TableOverlap( cd, frame, dst, samples ) ) ) )
    return FALSE;
  call->channels = left == 0 ? 2 : ( right == 0 ? 1 : 3 );
  call->loop = NULL;
  if( cd->cd_TableWords )
    return TablePrepareWords( cd, left, right, initialize, call );
  else
  {
    /* A different channel can evict either reference between segments. */
    if( left == 0 )
      cd->cd_LeftTable = NULL;
    else if( cd->cd_LeftTable == NULL || cd->cd_LeftTable->gain != left )
      cd->cd_LeftTable = FindMixTable( audioctrl, (WORD) left, NULL );
    if( right == 0 )
      cd->cd_RightTable = NULL;
    else if( cd->cd_RightTable == NULL || cd->cd_RightTable->gain != right )
      cd->cd_RightTable = FindMixTable( audioctrl, (WORD) right,
                                        cd->cd_LeftTable );
    call->left = cd->cd_LeftTable ? cd->cd_LeftTable->samples : NULL;
    call->right = cd->cd_RightTable ? cd->cd_RightTable->samples : NULL;
    call->helper = initialize ? cd->cd_TableWrite : cd->cd_TableAdd;
  }
  return TRUE;
}

static __inline__ LONG __attribute__((always_inline))
TableInvoke( struct AHIChannelData *cd, const struct TableCall *call,
             LONG samples, void **dst )
{
  return ((LONG (*)( LONG, const void *, const void *, const void *,
                     void **, Fixed64, Fixed64 *, LONG, struct TableLoop * ))
          call->helper)(
      samples, call->left, call->right,
      cd->cd_DataStart, dst, cd->cd_Add, &cd->cd_Offset, call->channels,
      call->loop );
}

/* Let the helper wrap the channel's repeating sound itself for the rest
   of the buffer: cd_Samples frames to the next end of sound, then whole
   rounds. Only for a 16.16 step below one, which the helpers take whole,
   a sound from its first frame to the end of a frame, NextSamples()
   having counted this sound, and output apart from the sound's frames. */
static BOOL
TableLoopSetup( struct AHIChannelData *cd, LONG samplesleft, void **dst,
                struct TableLoop *loop )
{
  ULONG remainder = (ULONG) cd->cd_LoopRemainder;
  ULONG frames = (ULONG) ( ( cd->cd_LastOffset + 1 ) >> 32 );
  ULONG start = (ULONG) cd->cd_DataStart;
  ULONG dest = (ULONG) *dst;

  if( cd->cd_Add >= ( (Fixed64) 1 << 32 ) || ( cd->cd_Add & 0xffff ) != 0
      || (ULONG) ( cd->cd_LastOffset + 1 ) != 0 || cd->cd_NextOffset != 0
      || ( cd->cd_Type & AHIST_BW ) || samplesleft > 65536
      || cd->cd_LoopAdd != cd->cd_Add
      || cd->cd_LoopLastOffset != cd->cd_LastOffset
      || cd->cd_LoopSamples < 2
      || ( start < dest + 4 * (ULONG) samplesleft
           && dest < start + cd->cd_TableFrame * frames ) )
    return FALSE;
  loop->round = cd->cd_Samples;
  loop->samples = cd->cd_LoopSamples;
  /* The phase after an end of sound is below one step: its fraction word
     and Offset's low 16 bits, which the helpers keep, against the
     remainder of NextSamples(). */
  if( ( cd->cd_LoopRemainder >> 32 ) != 0 )
    loop->compare = 0x7fffffff;
  else
    loop->compare = (LONG) ( remainder >> 16 )
                    - ( ( (ULONG) cd->cd_Offset & 0xffff )
                        > ( remainder & 0xffff ) ? 1 : 0 );
  loop->bytes = cd->cd_TableFrame * frames;
  return TRUE;
}
#endif

/* The configured routine, which also searches for zero crossings and
   mixes what the table helpers leave. */
static LONG
RoutineSamples( struct AHIPrivAudioCtrl *audioctrl,
                struct AHIChannelData *cd, LONG samples,
                void **dst, BOOL stop_at_zero )
{
  if( audioctrl->ac.ahiac_Flags & AHIACF_HIFI )
  {
    cd->cd_TempStartPointL   = cd->cd_StartPointL;
    cd->cd_TempStartPointR   = cd->cd_StartPointR;
    cd->cd_TempStartPointRL  = cd->cd_StartPointRL;
    cd->cd_TempStartPointRR  = cd->cd_StartPointRR;
    cd->cd_TempStartPointSL  = cd->cd_StartPointSL;
    cd->cd_TempStartPointSR  = cd->cd_StartPointSR;
    cd->cd_TempStartPointC   = cd->cd_StartPointC;
    cd->cd_TempStartPointLFE = cd->cd_StartPointLFE;
  }
  return ((ADDFUNC *) cd->cd_AddRoutine)( samples,
      cd->cd_ScaleLeft, cd->cd_ScaleRight,
      &cd->cd_TempStartPointL, &cd->cd_TempStartPointR,
      cd->cd_DataStart, dst, cd->cd_FirstOffsetI,
      cd->cd_Add, &cd->cd_Offset, stop_at_zero );
}

/* Table helpers keep each m68k backend's gain and phase precision and
   leave its zero-crossing and silent paths to the configured routine. */
static LONG
AddChannelSamples( struct AHIPrivAudioCtrl *audioctrl,
                   struct AHIChannelData *cd, LONG samples,
                   void **dst, BOOL stop_at_zero, BOOL initialize )
{
#if defined(__mc68000__)
  struct TableCall call;

  if( TablePrepare( audioctrl, cd, samples, dst, stop_at_zero, initialize,
                    &call ) )
    return TableInvoke( cd, &call, samples, dst );
#endif
  return RoutineSamples( audioctrl, cd, samples, dst, stop_at_zero );
}

static void
FinishMixInitialization( UBYTE **unwritten, UBYTE *end )
{
  if( *unwritten != NULL )
  {
    if( *unwritten != end )
      memset( *unwritten, 0, end - *unwritten );
    *unwritten = NULL;
  }
}

/* NextSamples() without its count at hand: counts the sound from offset
   zero and keeps that count when the offset is below one step. */
static LONG __attribute__((noinline))
NextSamplesCount( struct AHIChannelData *cd )
{
  if( !( cd->cd_Type & AHIST_BW )
      && cd->cd_Offset >= 0 && cd->cd_Offset < cd->cd_Add )
  {
    LONG samples = CalcSamples( cd->cd_Add, cd->cd_Type,
                                cd->cd_LastOffset, 0 );

    if( samples > 0 )
    {
      cd->cd_LoopAdd        = cd->cd_Add;
      cd->cd_LoopLastOffset = cd->cd_LastOffset;
      cd->cd_LoopSamples    = samples;
      cd->cd_LoopRemainder  = cd->cd_LastOffset
                              - (Fixed64) ( samples - 1 ) * cd->cd_Add;
      return samples - ( cd->cd_Offset > cd->cd_LoopRemainder );
    }
  }
  return CalcSamples( cd->cd_Add, cd->cd_Type, cd->cd_LastOffset,
                      cd->cd_Offset );
}

/* CalcSamples() for the sound that follows an end of sound. A looping
   sound starts again less than one step past its first frame, with the
   same step and length: the count from offset zero, kept with the
   remainder of that division, answers without dividing again. */
static __inline__ LONG __attribute__((always_inline))
NextSamples( struct AHIChannelData *cd )
{
  if( !( cd->cd_Type & AHIST_BW )
      && cd->cd_Offset >= 0 && cd->cd_Offset < cd->cd_Add
      && cd->cd_LoopAdd == cd->cd_Add
      && cd->cd_LoopLastOffset == cd->cd_LastOffset )
  {
    /* An offset past the remainder ends one frame earlier. */
    return cd->cd_LoopSamples - ( cd->cd_Offset > cd->cd_LoopRemainder );
  }
  return NextSamplesCount( cd );
}

/* A sound of length 0 ends before it starts. */
static __inline__ BOOL __attribute__((always_inline))
EmptySound( const struct AHIChannelData *cd )
{
  return !( cd->cd_Type & AHIST_BW )
         && (ULONG) ( cd->cd_LastOffset >> 32 ) + 1
            == (ULONG) cd->cd_FirstOffsetI;
}

#if defined(__mc68000__)
/* Whether Mix() writes the channel's segment into the buffer instead of
   clearing the buffer first: an audible table path whose source lies
   outside the buffer. */
static BOOL
MixInitializes( struct AHIPrivAudioCtrl *audioctrl, struct AHIChannelData *cd,
                UBYTE *buffer_start, UBYTE *buffer_end )
{
  ULONG source = (ULONG) cd->cd_DataStart;
  LONG frame = TableFrameSize( audioctrl, cd );
  LONG left, right;

  TableGains( cd, &left, &right );
  return frame != 0 && ( left != 0 || right != 0 )
#ifdef AHI_MIX_WORD_MULS
         /* Other gains leave 16-bit sources to the routine. */
         && ( !cd->cd_TableWords || MUL_GAINS( left, right ) )
#endif
         && !( source < (ULONG) buffer_end
               && source + frame * ( (ULONG) ( cd->cd_LastOffset >> 32 ) + 1 )
                  > (ULONG) buffer_start );
}
#endif

/******************************************************************************
** Mix ************************************************************************
******************************************************************************/

// This is the function that the driver calls each time it want more data
// to play. 

void
Mix( struct Hook*             unused_Hook, 
     struct AHIPrivAudioCtrl* audioctrl,
     void*                    dst )
{
  struct AHIChannelData	*cd;
  void                  *dstptr;
  LONG                   samplesleft;
  int                    empties;

  UBYTE *buffer_start = dst;
  UBYTE *buffer_end = buffer_start + audioctrl->ahiac_BuffSizeNow;
  UBYTE *unwritten = NULL;

#if defined(__mc68000__)
  if( MixBackend == MB_NATIVE
      && audioctrl->ahiac_MixTables != NULL
      && TABLE_BUFFER( audioctrl->ac.ahiac_BuffType )
      && audioctrl->ahiac_WetList != NULL )
    unwritten = buffer_start;
  else
#endif
    memset( dst, 0, audioctrl->ahiac_BuffSizeNow );
  /* Mix the samples */

  audioctrl->ahiac_WetOrDry = AHIEDM_WET;

  cd = audioctrl->ahiac_WetList;

  while(TRUE)
  {
    while(cd != NULL) // .nextchannel
    {
      samplesleft = audioctrl->ac.ahiac_BuffSamples;
      dstptr      = dst;
      empties     = 0;

      while(TRUE) // .contchannel
      {
        LONG samples;
        LONG processed;

        /* Call Sound Hook */

        if(cd->cd_EOS)
        {
          cd->cd_EOS = FALSE;
          if(audioctrl->ac.ahiac_SoundFunc != NULL)
          {
            FinishMixInitialization( &unwritten, buffer_end );
            CallSoundHook( audioctrl, &cd->cd_ChannelNo );
          }
        }

        processed = 0;

        if( cd->cd_AntiClickCount > 0 && cd->cd_FreqOK && cd->cd_SoundOK )
        {
          // Sound is ok and we're looking for a zero-crossing.

          LONG try_samples;

          samples     = min( samplesleft, cd->cd_Samples );
          try_samples = min( samples, cd->cd_AntiClickCount );

          if( try_samples > 0 )
          {

            FinishMixInitialization( &unwritten, buffer_end );
            processed = AddChannelSamples( audioctrl, cd, try_samples,
                                           &dstptr, TRUE, FALSE );

            cd->cd_Samples -= processed;
            samplesleft    -= processed;
          }
          else
          {
            processed = 0;
          }

          if( processed != try_samples ||             // Found zero-crossing
              try_samples <= cd->cd_AntiClickCount )  // End-of-sound or
                                                      // max delay reached
          {
            // We either found a zero-crossing, looked as far as
            // we were allowed to or reached the end of sound.
            
            // To be perfect, the we should not run this code if the 
            // end-of-sound was reached. Instead, since cd_Samples is zero
            // and the second cd_AddRoutine call below will have no effect,
            // we should just go onand the cd_Next#? variables will be copied
            // instead. However, that requires two sets of delay variables:
            // The one we have now and one delayed set of "next" variables.
            // I might do that another time, but not today...

            // Now start the delayed sound. The current fields may then
            // differ from the next ones: copy them at the next end of sound.

            cd->cd_LoopChanges = cd->cd_Changes;

            if( cd->cd_VolDelayed )
            {
              cd->cd_VolDelayed = FALSE;
              cd->cd_VolumeLeft  = cd->cd_DelayedVolumeLeft;
              cd->cd_VolumeRight = cd->cd_DelayedVolumeRight;
              cd->cd_ScaleLeft   = cd->cd_DelayedScaleLeft;
              cd->cd_ScaleRight  = cd->cd_DelayedScaleRight;
              cd->cd_AddRoutine  = cd->cd_DelayedAddRoutine;
            }

            if( cd->cd_FreqDelayed )
            {
              cd->cd_FreqDelayed = FALSE;
              cd->cd_FreqOK      = cd->cd_DelayedFreqOK;
              cd->cd_Add         = cd->cd_DelayedAdd;
              
              // Since we have advanced, cd_Samples must be recalculated!
              cd->cd_Samples     = CalcSamples( cd->cd_Add,
                                                cd->cd_Type,
                                                cd->cd_LastOffset,
                                                cd->cd_Offset );
            }

            if( cd->cd_SoundDelayed )
            {
              cd->cd_SoundDelayed = FALSE;

              cd->cd_SoundOK       = cd->cd_DelayedSoundOK;

              memset( &cd->cd_StartPointL, 0, ( CD_LFE + 2 ) * sizeof (LONG) );

              cd->cd_Offset        = cd->cd_DelayedOffset;
              cd->cd_FirstOffsetI  = cd->cd_DelayedFirstOffsetI;
              cd->cd_LastOffset    = cd->cd_DelayedLastOffset;
              cd->cd_DataStart     = cd->cd_DelayedDataStart;

              cd->cd_Type          = cd->cd_DelayedType;
              cd->cd_AddRoutine    = cd->cd_DelayedAddRoutine;

              cd->cd_Samples       = cd->cd_DelayedSamples;

              cd->cd_ScaleLeft     = cd->cd_DelayedScaleLeft;
              cd->cd_ScaleRight    = cd->cd_DelayedScaleRight;
              cd->cd_AddRoutine    = cd->cd_DelayedAddRoutine;
            }
          }

          if( cd->cd_VolDelayed || cd->cd_FreqDelayed || cd->cd_SoundDelayed )
          {
            cd->cd_AntiClickCount -= processed;
          }
          else
          {
            cd->cd_AntiClickCount = 0;
          }
        }

        if( cd->cd_FreqOK && cd->cd_SoundOK )
        {
#if defined(__mc68000__)
          /* The table call of this segment, which repeats of the sound
             below reuse. */
          struct TableCall call;
          struct TableLoop loop;
          BOOL table = FALSE;
#endif
          BOOL initialize = FALSE;

          // Sound is still ok, let's rock'n roll.

          samples = min( samplesleft, cd->cd_Samples );

          if( samples > 0 )
          {
#if defined(__mc68000__)
            if( unwritten != NULL )
            {
              initialize = MixInitializes( audioctrl, cd,
                                           buffer_start, buffer_end );
              if( !initialize )
                FinishMixInitialization( &unwritten, buffer_end );
            }
            table = TablePrepare( audioctrl, cd, samples, &dstptr, FALSE,
                                  initialize, &call );
            if( table && samples < samplesleft
                && (ULONG) ( cd->cd_Add >> 32 ) == 0
                && cd->cd_LoopChanges == cd->cd_Changes + 1
                && audioctrl->ac.ahiac_SoundFunc == NULL
                && cd->cd_AntiClickCount == 0
                && TableLoopSetup( cd, samplesleft, &dstptr, &loop ) )
            {
              /* The sound repeats unchanged through the rest of the
                 buffer: the helper passes its ends of sound itself. */
              call.loop = &loop;
              processed = TableInvoke( cd, &call, samplesleft, &dstptr );
              call.loop = NULL;
              cd->cd_Samples = loop.rest;
              if( !cd->cd_FreqDelayed && !cd->cd_SoundDelayed )
                cd->cd_DelayedSamples = loop.round;
              if( loop.wraps != 0 )
                cd->cd_FirstOffsetI = cd->cd_NextOffset >> 32;
            }
            else
            {
              if( table )
                processed = TableInvoke( cd, &call, samples, &dstptr );
              else
#endif
                processed = RoutineSamples( audioctrl, cd, samples, &dstptr,
                                            FALSE );
              cd->cd_Samples -= processed;
#if defined(__mc68000__)
            }
#endif
            if( initialize )
              unwritten = dstptr;
            samplesleft    -= processed;
          }

          if( cd->cd_Samples == 0 )
          {
            BOOL empty;

            /* Nothing changed the channel since the last end of sound:
               the next sound repeats this one, and the copies below would
               write what the fields already hold. */
            if( cd->cd_LoopChanges == cd->cd_Changes + 1
                && !( audioctrl->ac.ahiac_Flags & AHIACF_HIFI ) )
            {
              for( ;; )
              {
                cd->cd_Offset       -= cd->cd_LastOffset + 1;
                cd->cd_Offset       += cd->cd_NextOffset;
                cd->cd_FirstOffsetI  = cd->cd_NextOffset >> 32;
                cd->cd_Samples       = NextSamples( cd );
                if( !cd->cd_FreqDelayed && !cd->cd_SoundDelayed )
                  cd->cd_DelayedSamples = cd->cd_Samples;
                cd->cd_EOS = TRUE;
                /* An empty sound repeats forever: as below, the second
                   one in a call ends the channel's part of the buffer. */
                if( cd->cd_Samples == 0 && EmptySound( cd ) && empties++ )
                {
                  cd->cd_EOS = FALSE;
                  FinishMixInitialization( &unwritten, buffer_end );
                  CallSoundHook( audioctrl, &cd->cd_ChannelNo );
                  goto next_channel;
                }
#if defined(__mc68000__)
                /* Without a sound hook to call, the next round mixes here
                   through the same table call. Anything else returns to
                   the loop above. */
                samples = min( samplesleft, cd->cd_Samples );
                if( !table || audioctrl->ac.ahiac_SoundFunc != NULL
                    || samples <= 0 || cd->cd_AntiClickCount > 0 )
                  break;
                if( !initialize && cd->cd_TableFrame != 1
                    && TableOverlap( cd, cd->cd_TableFrame, &dstptr,
                                     samples ) )
                  break;
                cd->cd_EOS = FALSE;
                if( samples < samplesleft
                    && TableLoopSetup( cd, samplesleft, &dstptr, &loop ) )
                {
                  /* The ends of sound left in this buffer pass inside the
                     helper; none calls a hook. */
                  call.loop = &loop;
                  processed = TableInvoke( cd, &call, samplesleft, &dstptr );
                  call.loop = NULL;
                  cd->cd_Samples = loop.rest;
                  if( !cd->cd_FreqDelayed && !cd->cd_SoundDelayed )
                    cd->cd_DelayedSamples = loop.round;
                }
                else
                {
                  processed = TableInvoke( cd, &call, samples, &dstptr );
                  cd->cd_Samples -= processed;
                }
                if( initialize )
                  unwritten = dstptr;
                samplesleft    -= processed;
                if( cd->cd_Samples != 0 )
                  break;
#else
                break;
#endif
              }
              continue;
            }

            empty = EmptySound( cd );

            /* Linear interpol. stuff */

            if( audioctrl->ac.ahiac_Flags & AHIACF_HIFI )
            {
	    ULONG lo = (ULONG) (cd->cd_LastOffset >> 32);

	    if( !empty ) switch( cd->cd_Type & ~AHIST_BW ) {

	      case AHIST_M8S:
		cd->cd_StartPointL = ((BYTE*) cd->cd_DataStart)[ lo ] << 8;
		break;

	      case AHIST_S8S:
		cd->cd_StartPointL = ((BYTE*) cd->cd_DataStart)[ lo*2+0 ] << 8;
		cd->cd_StartPointR = ((BYTE*) cd->cd_DataStart)[ lo*2+1 ] << 8;
		break;

	      case AHIST_M16S:
		cd->cd_StartPointL = ((WORD*) cd->cd_DataStart)[ lo ];
		break;

	      case AHIST_S16S:
		cd->cd_StartPointL = ((WORD*) cd->cd_DataStart)[ lo*2+0 ];
		cd->cd_StartPointR = ((WORD*) cd->cd_DataStart)[ lo*2+1 ];
		break;

	      case AHIST_M32S:
		cd->cd_StartPointL = ((LONG*) cd->cd_DataStart)[ lo ] >> 16;
		break;

	      case AHIST_S32S:
		cd->cd_StartPointL = ((LONG*) cd->cd_DataStart)[ lo*2+0 ] >> 16;
		cd->cd_StartPointR = ((LONG*) cd->cd_DataStart)[ lo*2+1 ] >> 16;
		break;

	      case AHIST_L7_1:
	      {
		LONG *last = (LONG*) cd->cd_DataStart + lo*8;
		int   i;

		// cd_StartPoint#? and cd_TempStartPoint#? take turns
		for( i = 0; i < 8; i++ )
		{
		  (&cd->cd_StartPointL)[ i*2 ] = last[ i ] >> 16;
		}
		break;
	      }
	    }
            }

//	    This old code is totally fucked up ... Why didn't anybody
//	    complain?!
//            cd->cd_StartPointL = cd->cd_TempStartPointL;
//            cd->cd_StartPointR = cd->cd_TempStartPointR;

/* 	    KPrintF( "cd->cd_StartPointL=%08lx, cd->cd_StartPointR=%08lx\n", */
/* 		     cd->cd_StartPointL, cd->cd_StartPointR ); */
            /*
            ** Offset always points OUTSIDE the sample after this
            ** call.  Ie, if we read a sample at offset (Offset.I)
            ** now, it does not belong to the sample just played.
            ** This is true for both backward and forward mixing.
            */

/* 	    KPrintF( "cd->cd_Add=0x%08lx:%08lx\n", */
/* 		     (ULONG) (cd->cd_Add >> 32), (ULONG) cd->cd_Add ); */
/* 	    KPrintF( "cd->cd_Offset=0x%08lx:%08lx, " */
/* 		     "cd->cd_LastOffset=0x%08lx:%08lx," */
/* 		     "cd->cd_FirstOffset=%08lx\n", */
/* 		     (ULONG) (cd->cd_Offset >> 32), (ULONG) cd->cd_Offset, */
/* 		     (ULONG) (cd->cd_LastOffset >> 32), (ULONG) cd->cd_LastOffset, */
/* 		     cd->cd_FirstOffsetI ); */
		     
            /* What we do now is to calculate how much futher we have
               advanced. */

              cd->cd_Offset -= cd->cd_LastOffset + 1;

/* 	    KPrintF( "cd->cd_Offset=0x%08lx:%08lx, " */
/* 		     "cd->cd_LastOffset=0x%08lx:%08lx," */
/* 		     "cd->cd_FirstOffset=%08lx\n", */
/* 		     (ULONG) (cd->cd_Offset >> 32), (ULONG) cd->cd_Offset, */
/* 		     (ULONG) (cd->cd_LastOffset >> 32), (ULONG) cd->cd_LastOffset, */
/* 		     cd->cd_FirstOffsetI ); */

            /*
            ** Offset should now be added to the NEXT Offset. Offset
            ** is positive of the sample was mixed forwards, and
            ** negative if the sample was mixed backwards.  There is
            ** one catch, however.  If the direction is about to
            ** change now, Offset should instead be SUBTRACTED.
            ** Let's check:
            */

            if( (cd->cd_Type ^ cd->cd_NextType) & AHIST_BW )
            {
              cd->cd_Offset = -cd->cd_Offset;
            }

            cd->cd_Offset += cd->cd_NextOffset;

//            cd->cd_FirstOffsetI = cd->cd_Offset >> 32;
            cd->cd_FirstOffsetI = cd->cd_NextOffset >> 32;

/* 	    KPrintF( "cd->cd_Offset=0x%08lx:%08lx, " */
/* 		     "cd->cd_LastOffset=0x%08lx:%08lx," */
/* 		     "cd->cd_FirstOffset=%08lx\n", */
/* 		     (ULONG) (cd->cd_Offset >> 32), (ULONG) cd->cd_Offset, */
/* 		     (ULONG) (cd->cd_LastOffset >> 32), (ULONG) cd->cd_LastOffset, */
/* 		     cd->cd_FirstOffsetI ); */
            /*
            ** But what if the next sample is so short that we just
            ** passed it!?  Here is the nice part.  CalcSamples
            ** checks this, and sets cd_Samples to 0 in that case.
            ** And the add routines doesn't do anything when asked to
            ** mix 0 samples.  Assume we have passed a sample with 4
            ** samples, and the next one is only 3.  CalcSamples
            ** returns 0.  The (ADDFUNC) call above does not do
            ** anything at all, OffsetI is still 4.  Now we subtract
            ** LastOffsetI, which is 3.  Result:  We have passed the
            ** sample with 1.  And guess what?  That's in range.
            */

            /* Now, let's copy the rest of the cd_Next#? stuff... */

            cd->cd_FreqOK        = cd->cd_NextFreqOK;
            cd->cd_SoundOK       = cd->cd_NextSoundOK;
            cd->cd_Add           = cd->cd_NextAdd;
            cd->cd_DataStart     = cd->cd_NextDataStart;
            cd->cd_LastOffset    = cd->cd_NextLastOffset;
            cd->cd_ScaleLeft     = cd->cd_NextScaleLeft;
            cd->cd_ScaleRight    = cd->cd_NextScaleRight;
            cd->cd_AddRoutine    = cd->cd_NextAddRoutine;
            cd->cd_VolumeLeft    = cd->cd_NextVolumeLeft;
            cd->cd_VolumeRight   = cd->cd_NextVolumeRight;
            cd->cd_Type          = cd->cd_NextType;

            cd->cd_Samples = NextSamples( cd );

            /* Also update all cd_Delayed#? stuff */

            if( !cd->cd_VolDelayed )
            {
              cd->cd_DelayedVolumeLeft    = cd->cd_NextVolumeLeft;
              cd->cd_DelayedVolumeRight   = cd->cd_NextVolumeRight;
            }

            if( !cd->cd_FreqDelayed )
            {
              cd->cd_DelayedFreqOK        = cd->cd_NextFreqOK;
              cd->cd_DelayedAdd           = cd->cd_NextAdd;
            }

            if( !cd->cd_SoundDelayed )
            {
              cd->cd_DelayedSoundOK       = cd->cd_NextSoundOK;
              cd->cd_DelayedOffset        = cd->cd_NextOffset;
              cd->cd_DelayedFirstOffsetI  = cd->cd_FirstOffsetI;  // See above
              cd->cd_DelayedLastOffset    = cd->cd_NextLastOffset;
              cd->cd_DelayedType          = cd->cd_NextType;
              cd->cd_DelayedDataStart     = cd->cd_NextDataStart;
            }

            if( !cd->cd_VolDelayed && !cd->cd_SoundDelayed )
            {
              cd->cd_DelayedScaleLeft     = cd->cd_NextScaleLeft;
              cd->cd_DelayedScaleRight    = cd->cd_NextScaleRight;
              cd->cd_DelayedAddRoutine    = cd->cd_NextAddRoutine;
            }

            if( !cd->cd_FreqDelayed && !cd->cd_SoundDelayed )
            {
              cd->cd_DelayedSamples       = cd->cd_Samples;
            }

            cd->cd_LoopChanges = cd->cd_Changes + 1;
            cd->cd_EOS = TRUE;      // signal End-Of-Sample

            // Empty sounds can follow each other forever, so after the second
            // one the rest waits for the next call. But not SoundFunc():
            // NewWriter() would link a request to one that has ended.
            if( empty && empties++ )
            {
              cd->cd_EOS = FALSE;
              FinishMixInitialization( &unwritten, buffer_end );
              CallSoundHook( audioctrl, &cd->cd_ChannelNo );
              break;
            }

            continue;               // .contchannel (same channel, new sound)
          }
        } // FreqOK && SoundOK
        break; // .contchannel

      } // while(TRUE)
next_channel:
      FinishMixInitialization( &unwritten, buffer_end );

      cd = cd->cd_Succ;
    } // while(cd)

    if(audioctrl->ahiac_WetOrDry == AHIEDM_WET)
    {
      audioctrl->ahiac_WetOrDry = AHIEDM_DRY;

      /*** AHIET_DSPECHO ***/
      if(audioctrl->ahiac_EffDSPEchoStruct != NULL)
      {
        audioctrl->ahiac_EffDSPEchoStruct->ahiecho_Code(
            audioctrl->ahiac_EffDSPEchoStruct, dst, audioctrl);
      }

      cd = audioctrl->ahiac_DryList;

      if(audioctrl->ac.ahiac_Flags & AHIACF_POSTPROC)
      {
        /*
        ** When AHIACB_POSTPROC is set, the dry data shall be placed
        ** immediate after the wet data. This is done by modifying the
        ** dst pointer
        */

        dst = (char *) dst + audioctrl->ac.ahiac_BuffSamples * 
	  _AHI_SampleFrameSize( audioctrl->ac.ahiac_BuffType, AHIBase );
      }

      continue; /* while(TRUE) */
    }
    else
    {
      if(audioctrl->ac.ahiac_Flags & AHIACF_POSTPROC)
      {
        /*** AHIET_MASTERVOLUME of the dry data; the wet data gets it last ***/

        DoMasterVolume(dst, audioctrl);
      }

      break; /* while(TRUE) */
    }
  } // while(TRUE)

  return;
}


/******************************************************************************
** DoMasterVolume *************************************************************
******************************************************************************/

/*
** The samples are limited before the multiplication, to what the volume
** lifts to full scale. Then it can't overflow.
*/

void
DoMasterVolume( void *buffer,
                struct AHIPrivAudioCtrl *audioctrl )
{
  int   cnt;
  LONG  vol = audioctrl->ahiac_SetMasterVolume;
  LONG  sample, min, max;

  if(vol == 0x10000)
  {
    return;
  }

  cnt = audioctrl->ac.ahiac_BuffSamples;

  switch(audioctrl->ac.ahiac_BuffType)
  {

    case AHIST_M16S:
    case AHIST_M32S:
      break;

    case AHIST_S16S:
    case AHIST_S32S:
      cnt *= 2;
      break;

    case AHIST_L7_1:
      cnt *= 8;
      break;
      
    default:
      return; // Panic
  }

  if( audioctrl->ac.ahiac_BuffType == AHIST_M32S
      || audioctrl->ac.ahiac_BuffType == AHIST_S32S
      || audioctrl->ac.ahiac_BuffType == AHIST_L7_1 )
  {
    LONG *dst = buffer;

    vol >>= 8;
    min = (LONG) 0x80000000 / (vol > 0 ? vol : 1);
    max = (LONG) 0x7fffffff / (vol > 0 ? vol : 1);

    while(cnt > 0)
    {
      cnt--;

      sample = *dst >> 8;

      if(sample > max)
        sample = max;
      else if(sample < min)
        sample = min;

      *dst++ = sample * vol;
    }
  }
  else
  {
    WORD *dst = buffer;

    min = (LONG) 0x80000000 / (vol > 0 ? vol : 1);
    max = (LONG) 0x7fffffff / (vol > 0 ? vol : 1);

    while(cnt > 0)
    {
      cnt--;

      sample = *dst;

      if(sample > max)
        sample = max;
      else if(sample < min)
        sample = min;

      *dst++ = (sample * vol) >> 16;
    }

  }
}


/******************************************************************************
** DoOutputBuffer *************************************************************
******************************************************************************/

void
DoOutputBuffer( void *buffer,
                struct AHIPrivAudioCtrl *audioctrl )
{
  struct AHIEffOutputBuffer *ob;

  ob = audioctrl->ahiac_EffOutputBufferStruct;

  if(ob != NULL)
  {
    ob->ahieob_Buffer = buffer;
    ob->ahieob_Length = audioctrl->ac.ahiac_BuffSamples;
    ob->ahieob_Type   = audioctrl->ac.ahiac_BuffType;

    CallHookPkt( ob->ahieob_Func,
                 audioctrl,
                 ob);
  }
}


/******************************************************************************
** DoChannelInfo **************************************************************
******************************************************************************/

void
DoChannelInfo( struct AHIPrivAudioCtrl *audioctrl )
{
  struct AHIEffChannelInfo *ci;
  struct AHIChannelData    *cd;
  ULONG                    *offsets;

  ci = audioctrl->ahiac_EffChannelInfoStruct;

  if(ci != NULL)
  {
    int i;
    
    cd      = audioctrl->ahiac_ChannelDatas;
    offsets = ci->ahieci_Offset;

    for(i = ci->ahieci_Channels; i > 0; i--)
    {
      *offsets++ = cd->cd_Offset >> 32;
      cd++;
    }
    
    CallHookPkt( ci->ahieci_Func,
                 audioctrl,
                 ci );
  }
}


/******************************************************************************
** CalcSamples ****************************************************************
******************************************************************************/

LONG
CalcSamples ( Fixed64 Add,
              ULONG   Type,
              Fixed64 LastOffset,
              Fixed64 Offset )

{
  Fixed64 len;
  ULONG   steps;

  if( Type & AHIST_BW )
  {
    len = Offset - LastOffset; 
  }
  else
  {
    len = LastOffset - Offset;
  }

  if(len < 0 || Add == 0) return 0; // Error!
  if(Add == ((Fixed64)1 << 32))
    steps = (ULONG) (len >> 32);

  /* Public frequency steps are multiples of 2^-16. Removing that common
     factor is exact even when len has low fractional bits. Short sounds
     then need only a 32/32 divide, also supported by the 68060. */
  else if( (Add & 0xffff) == 0 && (Add >> 48) == 0 && (len >> 48) == 0 )
    steps = (ULONG) (len >> 16) / (ULONG) (Add >> 16);
  else
  {
    len /= Add;
    if( len < 0x7fffffff )
      return (LONG) len + 1;
    steps = 0x7fffffff;
  }

  // A sound of more than 2^31 - 1 output samples (13 hours) is cut short
  return steps < 0x7fffffff ? (LONG) steps + 1 : 0x7fffffff;
}
