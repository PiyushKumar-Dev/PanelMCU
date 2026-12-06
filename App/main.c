//******************************************************************************
//  @file main.c
//
//  @details PanelMCU: operator panel firmware, main loop
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Super-loop, no RTOS. Every pass:
//   1. one inputs_tick() per millisecond since the last pass(the inputs are
//      sampled once per pass; a late pass still advances the time correctly);
//   2. the handwheel count from TIM4;
//   3. if the UART is free, link_poll() decides whether a frame goes out;
//   4. status LED, watchdog refresh.
//  Nothing blocks, so the watchdog(about 250 ms) only fires if the firmware
//  hangs. This firmware never talks to the grblHAL controller and never
//  controls a machine: it only reports the panel inputs.
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "board.h"
#include "inputs.h"
#include "led.h"
#include "link.h"
#include "mpg.h"
#if defined(PANEL_SIM)
#include "sim.h"
#endif

// Longest catch-up in one pass: after a stall the debounce time still counts,
// but the loop doesn't spend more than this many ticks at once
#define MAX_TICKS_PER_PASS 20u

static inputs_t inputs;
static link_t link;
static mpg_t mpg;
static panel_status_t status;
static panel_hello_t hello;
static uint8_t tx_frame[PANEL_PROTO_MAX_FRAME]; // read by DMA until board_tx_ready()

// *****************************************************************************
// ***   Private: active buttons and selector codes now   ***********************
// *****************************************************************************
static void ReadInputs(uint32_t now_ms, uint16_t* buttons, uint8_t codes[PANEL_SEL_COUNT], int32_t* sim_mpg)
{
#if defined(PANEL_SIM)
  sim_inputs(now_ms, buttons, codes, sim_mpg);
#else
  uint16_t idr[CFG_PORT_COUNT];
  (void)now_ms;
  board_read_ports(idr);
  cfg_read_inputs(idr, buttons, codes);
  *sim_mpg = 0;
#endif
}

// *****************************************************************************
// ***   Private: which LED pattern   ******************************************
// *****************************************************************************
static led_state_t LedState(uint32_t tx_faults_seen, uint32_t now_ms, uint32_t* last_fault_ms)
{
  static uint32_t faults_before = 0u;
  led_state_t state = LED_OK;
  if(tx_faults_seen != faults_before)
  {
    faults_before = tx_faults_seen;
    *last_fault_ms = now_ms;
  }
  bool uart_fault = (tx_faults_seen != 0u) && ((uint32_t)(now_ms - *last_fault_ms) < 2000u);
  bool invalid = false;
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    if(status.sel[s] == PANEL_SEL_INVALID) invalid = true;
  }
  if(uart_fault) state = LED_UART_FAULT;
  else if((status.flags & PANEL_FLAG_INPUT_FAULT) != 0u) state = LED_INPUT_FAULT;
  else if((status.flags & PANEL_FLAG_STARTUP) != 0u) state = LED_STARTUP;
  else if(invalid) state = LED_SELECTOR;
  else state = LED_OK;
  return state;
}

// *****************************************************************************
// ***   Global: entry point   ***********************************************
// *****************************************************************************
int main(void)
{
  uint32_t last_tick;
  uint32_t last_fault_ms = 0u;
  uint16_t buttons = 0u;
  uint8_t codes[PANEL_SEL_COUNT] = {0u};
  int32_t sim_mpg = 0;

  board_init();
  inputs_init(&inputs);
  link_init(&link);
  mpg_init(&mpg, board_encoder());
  memset(&status, 0, sizeof(status));
  hello.proto_rev = PANEL_PROTO_REVISION;
  hello.fw_major = FW_VERSION_MAJOR;
  hello.fw_minor = FW_VERSION_MINOR;
  hello.fw_patch = FW_VERSION_PATCH;
  hello.config_crc = cfg_crc();
  hello.reset_cause = board_reset_cause();
  last_tick = board_ms();

  while(1)
  {
    uint32_t now = board_ms();
    uint32_t ticks = (uint32_t)(now - last_tick);
    if(ticks > MAX_TICKS_PER_PASS) ticks = MAX_TICKS_PER_PASS;
    last_tick = now;
    if(ticks != 0u)
    {
      ReadInputs(now, &buttons, codes, &sim_mpg);
      for(uint32_t i = 0u; i < ticks; i++)
      {
        inputs_tick(&inputs, buttons, codes);
      }
    }
    mpg_update(&mpg, board_encoder());

    inputs_fill(&inputs, &status);
#if defined(PANEL_SIM)
    status.mpg_count = inputs.startup ? 0 : sim_mpg;
    status.flags |= PANEL_FLAG_SIM;
#else
    status.mpg_count = inputs.startup ? 0 : mpg.count;
#endif
    if((hello.reset_cause & (PANEL_RESET_IWDG | PANEL_RESET_WWDG)) != 0u)
    {
      status.flags |= PANEL_FLAG_WDG_RESET;
    }

    if(board_tx_ready())
    {
      size_t size = link_poll(&link, now, &status, &hello, tx_frame, sizeof(tx_frame));
      if(size != 0u)
      {
        (void)board_tx_start(tx_frame, size);
      }
    }

    board_led(led_is_on(LedState(board_tx_faults(), now, &last_fault_ms), now));
    board_watchdog();
  }
}
