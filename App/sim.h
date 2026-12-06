//******************************************************************************
//  @file sim.h
//
//  @details PanelMCU: PANEL_SIM scripted input pattern for bench tests
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  With the PANEL_SIM build option the firmware ignores the panel pins and
//  feeds this pattern through the same debounce and selector logic, so a bare
//  BlackPill exercises the whole link and the pendant's panel logic. Every
//  frame carries PANEL_FLAG_SIM.
//
//  !!! The pattern presses Jog, Cycle Start, Lube, Tool Declamp and turns the
//  MPG. Connect a pendant running it only to a controller without motors,
//  spindle or aux loads(docs/TEST_PLAN.md). !!!
//
//  Pattern, repeating every SIM_PERIOD_MS(t in ms from the period start):
//     0 - 2000  idle, Mode Cancel, X, feed 100 %, rapid 100 %, spindle 100 %
//  2000         mode Jog
//  3000 - 4000  Jog + held          5000 - 5300  Jog - held
//  6000 - 6500  Jog + and - held    7000 - 8000  Manual Rapid + Jog + held
//  9000         mode MPG, step position 2
// 10000 - 12000 MPG +1 count every 10 ms, 12000 - 14000 -1 every 10 ms
// 15000         Mode Cancel; 15000 - 18200 feed sweep 1..16; then spindle sweep
// 22000 Cycle Start, 23000 Feed Hold, 24000 Reset(200 ms presses)
// 25000 - 27000 Coolant on, 27000 - 29000 Optional Stop on,
// 29000 - 31000 Block Delete on, 31000 - 32000 E-stop active
// 33000 - 34000 axis position 7(reserved), 34000 - 35000 mode code unstable
// 36000 - 37000 Lube held, 37500 - 38000 Tool Declamp held(mode Jog)
//
//******************************************************************************

#ifndef sim_h
#define sim_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "config.h"

#define SIM_PERIOD_MS 40000u

// *****************************************************************************
// ***   Global: inputs of the pattern at a time   ****************************
// *****************************************************************************
// Gives the active buttons, the raw selector codes(through the config tables,
// like real switches) and the handwheel count. Stateless: a function of time.
void sim_inputs(uint32_t now_ms, uint16_t* buttons, uint8_t codes[PANEL_SEL_COUNT], int32_t* mpg);

#endif
