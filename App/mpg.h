//******************************************************************************
//  @file mpg.h
//
//  @details PanelMCU: 16-bit encoder timer count -> 32-bit cumulative count
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  TIM4 counts the handwheel in hardware(encoder mode, x4), so no pulse is
//  lost however late the main loop runs. Its counter has 16 bits; it is read
//  every loop and the signed difference added up, which is correct as long as
//  the wheel turns less than 32767 counts between two reads(80 turns of a
//  100 PPR wheel - the loop runs every millisecond).
//
//******************************************************************************

#ifndef mpg_h
#define mpg_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include <stdint.h>

// *****************************************************************************
// ***   Types   ***************************************************************
// *****************************************************************************
typedef struct
{
  uint16_t last;  // timer count at the last update
  int32_t count;  // cumulative, wraps
} mpg_t;

// *****************************************************************************
// ***   Global: start from the current timer count   ************************
// *****************************************************************************
static inline void mpg_init(mpg_t* m, uint16_t timer)
{
  m->last = timer;
  m->count = 0;
}

// *****************************************************************************
// ***   Global: add the counts since the last update   **********************
// *****************************************************************************
static inline void mpg_update(mpg_t* m, uint16_t timer)
{
  // Difference modulo 2^16 read as signed, added modulo 2^32: no overflow UB
  int16_t delta = (int16_t)(uint16_t)(timer - m->last);
  m->count = (int32_t)((uint32_t)m->count + (uint32_t)(int32_t)delta);
  m->last = timer;
}

#endif
