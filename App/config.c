//******************************************************************************
//  @file config.c
//
//  @details PanelMCU: pin map and Gray code tables(docs/PINMAP.md, option P1)
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "config.h"

// *****************************************************************************
// ***   Buttons and switches   ************************************************
// *****************************************************************************
const cfg_input_t cfg_buttons[PANEL_BTN_COUNT] =
{
  {CFG_PORT_B, 12u, 1u}, // B0  E-stop status, NC: open(high) = active
  {CFG_PORT_A,  0u, 0u}, // B1  Reset(shares the on-board KEY button)
  {CFG_PORT_A, 12u, 0u}, // B2  Optional Stop toggle(panel USB D+)
  {CFG_PORT_B,  8u, 0u}, // B3  Block Delete toggle
  {CFG_PORT_A, 10u, 0u}, // B4  Manual Rapid
  {CFG_PORT_B, 15u, 0u}, // B5  Jog +
  {CFG_PORT_A,  8u, 0u}, // B6  Jog -
  {CFG_PORT_B, 14u, 0u}, // B7  Cycle Start
  {CFG_PORT_B, 13u, 0u}, // B8  Feed Hold
  {CFG_PORT_A, 11u, 0u}, // B9  Coolant toggle(panel USB D-)
  {CFG_PORT_B,  9u, 0u}, // B10 Tool Declamp
  {CFG_PORT_B,  2u, 0u}, // B11 Lubrication Inch(BOOT1)
};

// *****************************************************************************
// ***   Selectors   ***********************************************************
// *****************************************************************************
// Standard reflected binary Gray code, position p(1-based) = code
// gray(p - 1) = (p - 1) ^ ((p - 1) >> 1). VERIFY against the switches.
#define GRAY2 {1u, 2u, 4u, 3u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u}
#define GRAY3 {1u, 2u, 4u, 3u, 8u, 7u, 5u, 6u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u}
#define GRAY4 {1u, 2u, 4u, 3u, 8u, 7u, 5u, 6u, 16u, 15u, 13u, 14u, 9u, 10u, 12u, 11u}

const cfg_selector_t cfg_selectors[PANEL_SEL_COUNT] =
{
  // Axis, 8 positions(DPP03 007N20R)
  {3u, {{CFG_PORT_A, 1u, 0u}, {CFG_PORT_A, 2u, 0u}, {CFG_PORT_A, 3u, 0u}, {0u, 0u, 0u}}, GRAY3},
  // Mode, 8 positions(DPP03 007N20R)
  {3u, {{CFG_PORT_A, 4u, 0u}, {CFG_PORT_A, 5u, 0u}, {CFG_PORT_A, 6u, 0u}, {0u, 0u, 0u}}, GRAY3},
  // Feed override, 16 positions(DPP03 015J20R)
  {4u, {{CFG_PORT_A, 7u, 0u}, {CFG_PORT_B, 0u, 0u}, {CFG_PORT_B, 1u, 0u}, {CFG_PORT_B, 10u, 0u}}, GRAY4},
  // Rapid / MPG step, 4 positions(DPP03 003N20R), on the LSE crystal pins
  {2u, {{CFG_PORT_C, 14u, 0u}, {CFG_PORT_C, 15u, 0u}, {0u, 0u, 0u}, {0u, 0u, 0u}}, GRAY2},
  // Spindle override, 16 positions(DPP03 015J20R), PA15/PB3/PB4 are JTAG pins at reset
  {4u, {{CFG_PORT_A, 15u, 0u}, {CFG_PORT_B, 3u, 0u}, {CFG_PORT_B, 4u, 0u}, {CFG_PORT_B, 5u, 0u}}, GRAY4},
};

// *****************************************************************************
// ***   Private: is one input active   ****************************************
// *****************************************************************************
static uint8_t InputActive(const uint16_t idr[CFG_PORT_COUNT], const cfg_input_t* in)
{
  uint8_t level = (uint8_t)((idr[in->port] >> in->pin) & 1u);
  return (level == in->active_high) ? 1u : 0u;
}

// *****************************************************************************
// ***   Global: pin levels of the three ports -> active inputs   ************
// *****************************************************************************
void cfg_read_inputs(const uint16_t idr[CFG_PORT_COUNT], uint16_t* buttons, uint8_t codes[PANEL_SEL_COUNT])
{
  uint16_t b = 0u;
  for(uint_fast8_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    b = (uint16_t)(b | (uint16_t)((uint16_t)InputActive(idr, &cfg_buttons[i]) << i));
  }
  *buttons = b;
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    uint8_t code = 0u;
    for(uint_fast8_t n = 0u; n < cfg_selectors[s].bits; n++)
    {
      code = (uint8_t)(code | (uint8_t)(InputActive(idr, &cfg_selectors[s].bit[n]) << n));
    }
    codes[s] = code;
  }
}

// *****************************************************************************
// ***   Global: code of a selector position, 0xFF if the table has none   ****
// *****************************************************************************
uint8_t cfg_code_of_position(uint_fast8_t sel, uint8_t position)
{
  uint8_t code = 0xFFu;
  if((sel < PANEL_SEL_COUNT) && (position != 0u))
  {
    for(uint_fast8_t c = 0u; c < (1u << cfg_selectors[sel].bits); c++)
    {
      if(cfg_selectors[sel].pos_of_code[c] == position)
      {
        code = (uint8_t)c;
        break;
      }
    }
  }
  return code;
}

// *****************************************************************************
// ***   Private: add the bytes of one input to the CRC   *********************
// *****************************************************************************
static uint16_t CrcInput(uint16_t crc, const cfg_input_t* in)
{
  crc = panel_crc16_add(crc, in->port);
  crc = panel_crc16_add(crc, in->pin);
  return panel_crc16_add(crc, in->active_high);
}

// *****************************************************************************
// ***   Global: CRC-16 of the pin map, tables and timings   *****************
// *****************************************************************************
// Field by field, so padding bytes never take part
uint16_t cfg_crc(void)
{
  static const uint16_t timings[] = {CFG_DEBOUNCE_MS, CFG_SEL_SAMPLE_MS, CFG_SEL_STABLE_SAMPLES, CFG_SETTLE_MS,
                                     CFG_STARTUP_MAX_MS, CFG_TX_TIMEOUT_MS, CFG_IWDG_RELOAD, CFG_PUSH_MASK};
  uint16_t crc = 0xFFFFu;
  for(uint_fast8_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    crc = CrcInput(crc, &cfg_buttons[i]);
  }
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    crc = panel_crc16_add(crc, cfg_selectors[s].bits);
    for(uint_fast8_t n = 0u; n < 4u; n++)
    {
      crc = CrcInput(crc, &cfg_selectors[s].bit[n]);
    }
    for(uint_fast8_t c = 0u; c < 16u; c++)
    {
      crc = panel_crc16_add(crc, cfg_selectors[s].pos_of_code[c]);
    }
  }
  for(size_t i = 0u; i < sizeof(timings) / sizeof(timings[0]); i++)
  {
    crc = panel_crc16_add(crc, (uint8_t)(timings[i] & 0xFFu));
    crc = panel_crc16_add(crc, (uint8_t)(timings[i] >> 8));
  }
  return crc;
}
