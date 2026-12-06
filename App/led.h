//******************************************************************************
//  @file led.h
//
//  @details PanelMCU: status LED blink patterns
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  | State          | Pattern                         |
//  |----------------|---------------------------------|
//  | OK             | short flash once a second       |
//  | STARTUP        | fast blink, 10 Hz               |
//  | SELECTOR       | a selector reads invalid: 2 Hz  |
//  | INPUT_FAULT    | double flash once a second      |
//  | UART_FAULT     | on                              |
//
//******************************************************************************

#ifndef led_h
#define led_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include <stdbool.h>
#include <stdint.h>

// *****************************************************************************
// ***   Types   ***************************************************************
// *****************************************************************************
typedef enum
{
  LED_OK = 0,
  LED_STARTUP,
  LED_SELECTOR,
  LED_INPUT_FAULT,
  LED_UART_FAULT
} led_state_t;

// *****************************************************************************
// ***   Global: should the LED be on now   ***********************************
// *****************************************************************************
static inline bool led_is_on(led_state_t state, uint32_t now_ms)
{
  uint32_t t = now_ms % 1000u;
  bool on = false;
  switch(state)
  {
    case LED_STARTUP:
      on = ((now_ms % 100u) < 50u);
      break;
    case LED_SELECTOR:
      on = ((now_ms % 500u) < 250u);
      break;
    case LED_INPUT_FAULT:
      on = (t < 100u) || ((t >= 200u) && (t < 300u));
      break;
    case LED_UART_FAULT:
      on = true;
      break;
    case LED_OK:
    default:
      on = (t < 50u);
      break;
  }
  return on;
}

#endif
