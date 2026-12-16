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

#ifndef AHI_MIXERTIMER_H
#define AHI_MIXERTIMER_H

#include <proto/timer.h>
#include "ahi_def.h"

static inline BOOL
PreTimer( struct AHIPrivAudioCtrl* audioctrl )
{
  ULONG pretimer_period;
  ULONG mixer_time;

  if( TimerBase == NULL )
  {
    return FALSE;
  }

  mixer_time = (audioctrl->ahiac_Timer.ExitTime.ev_lo -
                audioctrl->ahiac_Timer.EntryTime.ev_lo);
  pretimer_period = audioctrl->ahiac_Timer.EntryTime.ev_lo;
  ReadEClock( &audioctrl->ahiac_Timer.EntryTime );
  pretimer_period = audioctrl->ahiac_Timer.EntryTime.ev_lo - pretimer_period;

  if( pretimer_period != 0 )
  {
    audioctrl->ahiac_UsedCPU = ( mixer_time << 8 ) / pretimer_period;
    return ( audioctrl->ahiac_UsedCPU > audioctrl->ahiac_MaxCPU );
  }
  return FALSE;
}

static inline void
PostTimer( struct AHIPrivAudioCtrl* audioctrl )
{
  if( TimerBase != NULL )
  {
    ReadEClock( &audioctrl->ahiac_Timer.ExitTime );
  }
}

#endif
