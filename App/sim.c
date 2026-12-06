//******************************************************************************
//  @file sim.c
//
//  @details PanelMCU: PANEL_SIM scripted input pattern for bench tests
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "sim.h"

// *****************************************************************************
// ***   Private: is t inside [from, to)   *************************************
// *****************************************************************************
static bool In(uint32_t t, uint32_t from, uint32_t to)
{
  return (t >= from) && (t < to);
}

// *****************************************************************************
// ***   Private: button bit   *************************************************
// *****************************************************************************
static uint16_t Bit(uint_fast8_t button)
{
  return (uint16_t)(1u << button);
}

// *****************************************************************************
// ***   Global: inputs of the pattern at a time   ****************************
// *****************************************************************************
void sim_inputs(uint32_t now_ms, uint16_t* buttons, uint8_t codes[PANEL_SEL_COUNT], int32_t* mpg)
{
  uint32_t t = now_ms % SIM_PERIOD_MS;
  uint16_t b = 0u;
  uint8_t pos[PANEL_SEL_COUNT] = {1u, 1u, 10u, 3u, 11u};

  // Mode
  if(In(t, 2000u, 9000u) || In(t, 37000u, 38500u)) pos[PANEL_SEL_MODE] = 3u;  // Jog
  if(In(t, 9000u, 15000u)) pos[PANEL_SEL_MODE] = 4u;                          // MPG
  if(In(t, 9000u, 15000u)) pos[PANEL_SEL_RAPID_STEP] = 2u;
  // Jog buttons
  if(In(t, 3000u, 4000u) || In(t, 6000u, 6500u) || In(t, 7000u, 8000u)) b |= Bit(PANEL_BTN_JOG_PLUS);
  if(In(t, 5000u, 5300u) || In(t, 6000u, 6500u)) b |= Bit(PANEL_BTN_JOG_MINUS);
  if(In(t, 7000u, 8000u)) b |= Bit(PANEL_BTN_RAPID);
  // Override sweeps
  if(In(t, 15000u, 18200u)) pos[PANEL_SEL_FEED] = (uint8_t)(1u + (t - 15000u) / 200u);
  if(In(t, 18200u, 21400u)) pos[PANEL_SEL_SPINDLE] = (uint8_t)(1u + (t - 18200u) / 200u);
  // Push buttons and switches
  if(In(t, 22000u, 22200u)) b |= Bit(PANEL_BTN_CYCLE_START);
  if(In(t, 23000u, 23200u)) b |= Bit(PANEL_BTN_FEED_HOLD);
  if(In(t, 24000u, 24200u)) b |= Bit(PANEL_BTN_RESET);
  if(In(t, 25000u, 27000u)) b |= Bit(PANEL_BTN_COOLANT);
  if(In(t, 27000u, 29000u)) b |= Bit(PANEL_BTN_OPT_STOP);
  if(In(t, 29000u, 31000u)) b |= Bit(PANEL_BTN_BLOCK_DELETE);
  if(In(t, 31000u, 32000u)) b |= Bit(PANEL_BTN_ESTOP);
  if(In(t, 36000u, 37000u)) b |= Bit(PANEL_BTN_LUBE);
  if(In(t, 37500u, 38000u)) b |= Bit(PANEL_BTN_TOOL_DECLAMP);
  // Invalid selectors: a reserved position, then a code that never settles
  if(In(t, 33000u, 34000u)) pos[PANEL_SEL_AXIS] = 7u;
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    uint8_t code = cfg_code_of_position(s, pos[s]);
    codes[s] = (code == 0xFFu) ? 0u : code;
  }
  if(In(t, 34000u, 35000u)) codes[PANEL_SEL_MODE] = (uint8_t)(((t / 3u) % 2u) != 0u ? 1u : 6u);
  *buttons = b;

  // Handwheel: +200 counts, then back to 0 within the period
  if(In(t, 10000u, 12000u)) *mpg = (int32_t)((t - 10000u) / 10u);
  else if(In(t, 12000u, 14000u)) *mpg = 200 - (int32_t)((t - 12000u) / 10u);
  else *mpg = 0;
}
