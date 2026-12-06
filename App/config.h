//******************************************************************************
//  @file config.h
//
//  @details PanelMCU: pin map, active levels, Gray code tables and timings
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Everything that depends on the panel wiring is here and in config.c, so a
//  different pin map or selector switch is a change of tables, not of code.
//  The pin map is option P1 of docs/PINMAP.md section 2.2. The Gray tables
//  are the standard reflected binary code: VERIFY against the real switches
//  at commissioning (docs/TEST_PLAN.md). The HELLO frame carries a CRC of all
//  of this(config_crc()), so the pendant shows which configuration runs.
//
//******************************************************************************

#ifndef config_h
#define config_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelProtocol.h"

// *****************************************************************************
// ***   Firmware version   ****************************************************
// *****************************************************************************
#define FW_VERSION_MAJOR        0u
#define FW_VERSION_MINOR        1u
#define FW_VERSION_PATCH        0u

// *****************************************************************************
// ***   Timings   *************************************************************
// *****************************************************************************
#define CFG_DEBOUNCE_MS         15u   // a button level must be stable this long(10-20 ms)
#define CFG_SEL_SAMPLE_MS       5u    // selector sampling period
#define CFG_SEL_STABLE_SAMPLES  3u    // equal samples before a selector code counts
#define CFG_SETTLE_MS           50u   // STARTUP lasts until inputs are stable this long
#define CFG_STARTUP_MAX_MS      1000u // ...or at most this long(a chattering input can't hold it)
#define CFG_TX_TIMEOUT_MS       50u   // a frame transfer taking longer is a UART fault
#define CFG_IWDG_RELOAD         250u  // IWDG at 1 kHz(LSI/32): about 250 ms(LSI: 170-470 ms)

// *****************************************************************************
// ***   Ports   ***************************************************************
// *****************************************************************************
#define CFG_PORT_A              0u
#define CFG_PORT_B              1u
#define CFG_PORT_C              2u
#define CFG_PORT_COUNT          3u

// One input pin. active_high: 1 - the input is active when the pin is high
// (the NC E-stop contact: open = high through the pull-up), 0 - active low
// (an NO contact closing to GND).
typedef struct
{
  uint8_t port;
  uint8_t pin;
  uint8_t active_high;
} cfg_input_t;

// One Gray code selector. Bit n of the code is bit[n] active. pos_of_code[]
// gives the position(1-based) of every code, 0 for a code the switch never
// produces - it reads as PANEL_SEL_INVALID.
typedef struct
{
  uint8_t bits;
  cfg_input_t bit[4];
  uint8_t pos_of_code[16];
} cfg_selector_t;

extern const cfg_input_t cfg_buttons[PANEL_BTN_COUNT];
extern const cfg_selector_t cfg_selectors[PANEL_SEL_COUNT];

// Push buttons: active at the end of STARTUP means stuck or shorted ->
// INPUT_FAULT until released. Toggle switches(B2, B3, B9) and the E-stop
// contact may be legitimately active at power-on and aren't in this mask.
#define CFG_PUSH_MASK ((uint16_t)((1u << PANEL_BTN_RESET) | (1u << PANEL_BTN_RAPID) | (1u << PANEL_BTN_JOG_PLUS) | \
                                  (1u << PANEL_BTN_JOG_MINUS) | (1u << PANEL_BTN_CYCLE_START) |                     \
                                  (1u << PANEL_BTN_FEED_HOLD) | (1u << PANEL_BTN_TOOL_DECLAMP) | (1u << PANEL_BTN_LUBE)))

// *****************************************************************************
// ***   Global: pin levels of the three ports -> active inputs   ************
// *****************************************************************************
// idr[] holds the input data registers of GPIOA, GPIOB and GPIOC. Gives the
// active button bits and the raw code of each selector.
void cfg_read_inputs(const uint16_t idr[CFG_PORT_COUNT], uint16_t* buttons, uint8_t codes[PANEL_SEL_COUNT]);

// *****************************************************************************
// ***   Global: code of a selector position, 0xFF if the table has none   ****
// *****************************************************************************
uint8_t cfg_code_of_position(uint_fast8_t sel, uint8_t position);

// *****************************************************************************
// ***   Global: CRC-16 of the pin map, tables and timings   *****************
// *****************************************************************************
uint16_t cfg_crc(void);

#endif
