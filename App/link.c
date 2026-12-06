//******************************************************************************
//  @file link.c
//
//  @details PanelMCU: when to send which frame(docs/PROTOCOL.md section 5)
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "link.h"

// *****************************************************************************
// ***   Global: initial state   ***********************************************
// *****************************************************************************
void link_init(link_t* l)
{
  memset(l, 0, sizeof(*l));
}

// *****************************************************************************
// ***   Global: frame to send now, returns its size or 0   *****************
// *****************************************************************************
size_t link_poll(link_t* l, uint32_t now_ms, const panel_status_t* s, const panel_hello_t* h,
                 uint8_t* out, size_t out_size)
{
  size_t size = 0u;
  uint8_t payload[PANEL_PROTO_MAX_PAYLOAD];
  if(!l->hello_sent || ((uint32_t)(now_ms - l->hello_ms) >= PANEL_HELLO_INTERVAL_MS))
  {
    size = panel_frame_build(out, out_size, PANEL_TYPE_HELLO, l->seq, payload, panel_hello_encode(h, payload));
    if(size != 0u)
    {
      l->hello_sent = true;
      l->hello_ms = now_ms;
    }
  }
  else
  {
    uint8_t len = panel_status_encode(s, payload);
    uint32_t since = (uint32_t)(now_ms - l->status_ms);
    bool changed = !l->status_sent || (memcmp(payload, l->last, PANEL_STATUS_LEN) != 0);
    bool due = !l->status_sent || (since >= PANEL_STATUS_MAX_INTERVAL_MS) ||
               ((changed || l->repeat) && (since >= PANEL_STATUS_MIN_INTERVAL_MS));
    if(due)
    {
      size = panel_frame_build(out, out_size, PANEL_TYPE_STATUS, l->seq, payload, len);
      if(size != 0u)
      {
        l->repeat = changed;
        l->status_sent = true;
        l->status_ms = now_ms;
        memcpy(l->last, payload, PANEL_STATUS_LEN);
      }
    }
  }
  if(size != 0u)
  {
    l->seq++;
  }
  return size;
}
