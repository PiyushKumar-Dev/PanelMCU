//******************************************************************************
//  @file inputs.h
//
//  @details PanelMCU: debounce, press counters, Gray selector decoding,
//           start-up settling and stuck push button detection
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Pure logic, no hardware access: inputs_tick() gets the active button bits
//  and the raw selector codes every millisecond(from the pins, or from the
//  PANEL_SIM pattern) and keeps the state the STATUS frame reports. Host
//  tested by Tests/host/panel_logic.c.
//
//  Rules(docs/PROTOCOL.md section 3.1):
//   - A button changes state when its input has differed from the debounced
//     state for CFG_DEBOUNCE_MS; a change to active outside STARTUP is a press.
//   - A selector is sampled every CFG_SEL_SAMPLE_MS. Its position is valid
//     only after CFG_SEL_STABLE_SAMPLES equal samples and only if the table
//     knows the code; otherwise it is PANEL_SEL_INVALID. Never a guess.
//   - STARTUP lasts at least CFG_SETTLE_MS and until all inputs have been
//     stable for CFG_SETTLE_MS, at most CFG_STARTUP_MAX_MS.
//   - A push button active when STARTUP ends is stuck or shorted: it is
//     reported as INPUT_FAULT, not as held, until it has been released.
//
//******************************************************************************

#ifndef inputs_h
#define inputs_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "config.h"

// *****************************************************************************
// ***   Types   ***************************************************************
// *****************************************************************************
typedef struct
{
  uint32_t ms;                          // milliseconds since inputs_init()
  uint32_t quiet_ms;                    // how long every input has been stable
  uint16_t stable;                      // debounced active bits
  uint16_t fault;                       // push buttons stuck since STARTUP, not released yet
  uint8_t  deb_ms[PANEL_BTN_COUNT];     // how long the input has differed from stable
  uint8_t  press_cnt[PANEL_BTN_COUNT];
  uint8_t  sel_code[PANEL_SEL_COUNT];   // last sampled code
  uint8_t  sel_same[PANEL_SEL_COUNT];   // equal samples in a row
  uint8_t  sel_pos[PANEL_SEL_COUNT];    // position or PANEL_SEL_INVALID
  bool     startup;
} inputs_t;

// *****************************************************************************
// ***   Global: initial state, STARTUP set   **********************************
// *****************************************************************************
void inputs_init(inputs_t* in);

// *****************************************************************************
// ***   Global: one millisecond of input   ************************************
// *****************************************************************************
void inputs_tick(inputs_t* in, uint16_t active, const uint8_t codes[PANEL_SEL_COUNT]);

// *****************************************************************************
// ***   Global: buttons, press counters, selectors and flags for STATUS   ****
// *****************************************************************************
// During STARTUP: buttons and press counters 0, selectors invalid, flag set.
// A faulted push button is reported as released. mpg_count isn't touched.
void inputs_fill(const inputs_t* in, panel_status_t* s);

#endif
