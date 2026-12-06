//******************************************************************************
//  @file link.h
//
//  @details PanelMCU: when to send which frame(docs/PROTOCOL.md section 5)
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************
//
//  Pure logic: link_poll() is called whenever the transmitter is free and
//  returns the frame to send now, if any:
//   - HELLO first after start, then every PANEL_HELLO_INTERVAL_MS;
//   - STATUS when its payload changed, not sooner than
//     PANEL_STATUS_MIN_INTERVAL_MS after the previous STATUS;
//   - once more PANEL_STATUS_MIN_INTERVAL_MS after a changed STATUS, so the
//     pendant can confirm the change with the next frame;
//   - at the latest PANEL_STATUS_MAX_INTERVAL_MS after the previous STATUS.
//
//******************************************************************************

#ifndef link_h
#define link_h

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "PanelProtocol.h"

// *****************************************************************************
// ***   Types   ***************************************************************
// *****************************************************************************
typedef struct
{
  uint32_t status_ms;                       // time of the last STATUS
  uint32_t hello_ms;                        // time of the last HELLO
  uint8_t  last[PANEL_STATUS_LEN];          // payload of the last STATUS
  uint8_t  seq;
  bool     hello_sent;
  bool     status_sent;
  bool     repeat;                          // the last STATUS was a change: send it once more
} link_t;

// *****************************************************************************
// ***   Global: initial state   ***********************************************
// *****************************************************************************
void link_init(link_t* l);

// *****************************************************************************
// ***   Global: frame to send now, returns its size or 0   *****************
// *****************************************************************************
size_t link_poll(link_t* l, uint32_t now_ms, const panel_status_t* s, const panel_hello_t* h,
                 uint8_t* out, size_t out_size);

#endif
