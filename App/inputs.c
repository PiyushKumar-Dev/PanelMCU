//******************************************************************************
//  @file inputs.c
//
//  @details PanelMCU: debounce, press counters, Gray selector decoding,
//           start-up settling and stuck push button detection
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "inputs.h"

// *****************************************************************************
// ***   Global: initial state, STARTUP set   **********************************
// *****************************************************************************
void inputs_init(inputs_t* in)
{
  memset(in, 0, sizeof(*in));
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    in->sel_pos[s] = PANEL_SEL_INVALID;
  }
  in->startup = true;
}

// *****************************************************************************
// ***   Private: debounce the buttons, returns true if all are stable   ******
// *****************************************************************************
static bool DebounceButtons(inputs_t* in, uint16_t active)
{
  bool quiet = true;
  for(uint_fast8_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    uint16_t bit = (uint16_t)(1u << i);
    if((active & bit) != (in->stable & bit))
    {
      quiet = false;
      in->deb_ms[i]++;
      if(in->deb_ms[i] >= CFG_DEBOUNCE_MS)
      {
        in->deb_ms[i] = 0u;
        in->stable ^= bit;
        if(((in->stable & bit) != 0u) && !in->startup)
        {
          in->press_cnt[i]++;
        }
      }
    }
    else
    {
      in->deb_ms[i] = 0u;
    }
  }
  return quiet;
}

// *****************************************************************************
// ***   Private: sample the selectors, returns true if all are stable   ******
// *****************************************************************************
static bool SampleSelectors(inputs_t* in, const uint8_t codes[PANEL_SEL_COUNT])
{
  bool quiet = true;
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    uint8_t code = (uint8_t)(codes[s] & ((1u << cfg_selectors[s].bits) - 1u));
    if(code == in->sel_code[s])
    {
      if(in->sel_same[s] < UINT8_MAX) in->sel_same[s]++;
    }
    else
    {
      in->sel_code[s] = code;
      in->sel_same[s] = 1u;
    }
    if(in->sel_same[s] >= CFG_SEL_STABLE_SAMPLES)
    {
      uint8_t pos = cfg_selectors[s].pos_of_code[code];
      in->sel_pos[s] = panel_sel_check(s, (pos == 0u) ? (uint8_t)PANEL_SEL_INVALID : pos);
    }
    else
    {
      in->sel_pos[s] = PANEL_SEL_INVALID;
      quiet = false;
    }
  }
  return quiet;
}

// *****************************************************************************
// ***   Global: one millisecond of input   ************************************
// *****************************************************************************
void inputs_tick(inputs_t* in, uint16_t active, const uint8_t codes[PANEL_SEL_COUNT])
{
  bool quiet = DebounceButtons(in, (uint16_t)(active & PANEL_BUTTONS_MASK));
  // Selectors are sampled at the start of each sample period; between
  // samples their stability is what the last sample found
  if((in->ms % CFG_SEL_SAMPLE_MS) == 0u)
  {
    quiet = SampleSelectors(in, codes) && quiet;
  }
  else
  {
    for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
    {
      if(in->sel_same[s] < CFG_SEL_STABLE_SAMPLES) quiet = false;
    }
  }
  in->ms++;
  in->quiet_ms = quiet ? (in->quiet_ms + 1u) : 0u;

  if(in->startup)
  {
    if(((in->ms >= CFG_SETTLE_MS) && (in->quiet_ms >= CFG_SETTLE_MS)) || (in->ms >= CFG_STARTUP_MAX_MS))
    {
      in->startup = false;
      in->fault = (uint16_t)(in->stable & CFG_PUSH_MASK);
    }
  }
  else
  {
    // A stuck button counts as working again once it has been released
    in->fault = (uint16_t)(in->fault & in->stable);
  }
}

// *****************************************************************************
// ***   Global: buttons, press counters, selectors and flags for STATUS   ****
// *****************************************************************************
void inputs_fill(const inputs_t* in, panel_status_t* s)
{
  if(in->startup)
  {
    s->buttons = 0u;
    memset(s->press_cnt, 0, sizeof(s->press_cnt));
    memset(s->sel, PANEL_SEL_INVALID, sizeof(s->sel));
    s->flags = (uint8_t)((s->flags & ~PANEL_FLAG_INPUT_FAULT) | PANEL_FLAG_STARTUP);
  }
  else
  {
    s->buttons = (uint16_t)(in->stable & (uint16_t)~in->fault);
    memcpy(s->press_cnt, in->press_cnt, sizeof(s->press_cnt));
    memcpy(s->sel, in->sel_pos, sizeof(s->sel));
    s->flags = (uint8_t)(s->flags & ~PANEL_FLAG_STARTUP);
    if(in->fault != 0u)
    {
      s->flags |= PANEL_FLAG_INPUT_FAULT;
    }
    else
    {
      s->flags = (uint8_t)(s->flags & ~PANEL_FLAG_INPUT_FAULT);
    }
  }
}
