// Host test of the PanelMCU logic modules(everything except board.c and
// main.c): config tables, debounce, press counters, selector stability,
// STARTUP, stuck push buttons, frame scheduling, the encoder count extension,
// the LED patterns and a full PANEL_SIM period run through the real receiver
// of PanelProtocol.h. Built by run.sh as C11 under ASan/UBSan, warnings as
// errors.
#include <stdio.h>
#include <stdlib.h>
#include "config.h"
#include "inputs.h"
#include "led.h"
#include "link.h"
#include "mpg.h"
#include "sim.h"

static int failures = 0;
#define CHECK(c) do { if(!(c)) { printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while(0)

static int section_start = 0;
static void Section(const char* name)
{
  printf("PanelMCU %s %s\n", name, (failures == section_start) ? "passed" : "FAILED");
  section_start = failures;
}

// Selector codes for positions(through the config tables)
static void Codes(uint8_t codes[PANEL_SEL_COUNT], const uint8_t pos[PANEL_SEL_COUNT])
{
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++) codes[s] = cfg_code_of_position(s, pos[s]);
}

static void Run(inputs_t* in, uint32_t ms, uint16_t buttons, const uint8_t codes[PANEL_SEL_COUNT])
{
  for(uint32_t i = 0u; i < ms; i++) inputs_tick(in, buttons, codes);
}

// ***   Config tables   *******************************************************
static void ConfigTests(void)
{
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    const cfg_selector_t* sel = &cfg_selectors[s];
    unsigned codes = 1u << sel->bits;
    CHECK(sel->bits >= 2u && sel->bits <= 4u);
    CHECK(codes >= panel_sel_positions(s));
    // Every position appears exactly once; unused codes are 0
    for(unsigned p = 1u; p <= panel_sel_positions(s); p++)
    {
      unsigned seen = 0u;
      for(unsigned c = 0u; c < 16u; c++) if(sel->pos_of_code[c] == p) seen++;
      CHECK(seen == 1u);
      uint8_t code = cfg_code_of_position(s, (uint8_t)p);
      CHECK(code < codes && sel->pos_of_code[code] == p);
      // Default tables: reflected binary Gray code
      CHECK(code == (uint8_t)((p - 1u) ^ ((p - 1u) >> 1)));
    }
    for(unsigned c = codes; c < 16u; c++) CHECK(sel->pos_of_code[c] == 0u);
    CHECK(cfg_code_of_position(s, 0u) == 0xFFu);
    CHECK(cfg_code_of_position(s, (uint8_t)(panel_sel_positions(s) + 1u)) == 0xFFu);
  }
  // No pin is used twice, none is SWD(PA13/PA14) or the LED(PC13)
  unsigned used[CFG_PORT_COUNT] = {0u, 0u, 0u};
  unsigned count = 0u;
  for(uint_fast8_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    CHECK((used[cfg_buttons[i].port] & (1u << cfg_buttons[i].pin)) == 0u);
    used[cfg_buttons[i].port] |= 1u << cfg_buttons[i].pin;
    count++;
  }
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    for(uint_fast8_t n = 0u; n < cfg_selectors[s].bits; n++)
    {
      const cfg_input_t* in = &cfg_selectors[s].bit[n];
      CHECK((used[in->port] & (1u << in->pin)) == 0u);
      used[in->port] |= 1u << in->pin;
      count++;
    }
  }
  CHECK(count == 28u);
  CHECK((used[CFG_PORT_A] & ((1u << 13) | (1u << 14) | (1u << 9))) == 0u); // SWD, UART TX
  CHECK((used[CFG_PORT_B] & ((1u << 6) | (1u << 7))) == 0u);              // MPG timer
  CHECK((used[CFG_PORT_C] & (1u << 13)) == 0u);                           // LED

  // Pin levels: all high = every NO contact open and the NC E-stop open(active)
  uint16_t idr[CFG_PORT_COUNT] = {0xFFFFu, 0xFFFFu, 0xFFFFu};
  uint16_t buttons;
  uint8_t codes[PANEL_SEL_COUNT];
  cfg_read_inputs(idr, &buttons, codes);
  CHECK(buttons == (1u << PANEL_BTN_ESTOP));
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++) CHECK(codes[s] == 0u);
  idr[0] = idr[1] = idr[2] = 0u;
  cfg_read_inputs(idr, &buttons, codes);
  CHECK(buttons == (PANEL_BUTTONS_MASK & ~(1u << PANEL_BTN_ESTOP)));
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++) CHECK(codes[s] == (1u << cfg_selectors[s].bits) - 1u);
  // One pin each: Jog + is PB15, mode bit 1 is PA5
  idr[0] = 0xFFFFu; idr[1] = (uint16_t)~(1u << 15); idr[2] = 0xFFFFu;
  cfg_read_inputs(idr, &buttons, codes);
  CHECK(buttons == ((1u << PANEL_BTN_ESTOP) | (1u << PANEL_BTN_JOG_PLUS)));
  idr[0] = (uint16_t)~(1u << 5); idr[1] = 0xFFFFu;
  cfg_read_inputs(idr, &buttons, codes);
  CHECK(codes[PANEL_SEL_MODE] == 2u);
  CHECK(cfg_crc() == cfg_crc());
  Section("config tests");
}

// ***   Debounce, presses, STARTUP, stuck buttons   ***************************
static void InputTests(void)
{
  inputs_t in;
  panel_status_t s;
  uint8_t pos[PANEL_SEL_COUNT] = {1u, 3u, 10u, 3u, 11u};
  uint8_t codes[PANEL_SEL_COUNT];
  Codes(codes, pos);
  memset(&s, 0, sizeof(s));

  // STARTUP: at least CFG_SETTLE_MS, content blanked
  inputs_init(&in);
  Run(&in, CFG_SETTLE_MS - 1u, 0u, codes);
  inputs_fill(&in, &s);
  CHECK(in.startup && (s.flags & PANEL_FLAG_STARTUP) != 0u);
  CHECK(s.buttons == 0u && s.sel[PANEL_SEL_MODE] == PANEL_SEL_INVALID);
  Run(&in, 20u, 0u, codes);
  inputs_fill(&in, &s);
  CHECK(!in.startup && s.flags == 0u);
  CHECK(memcmp(s.sel, pos, sizeof(pos)) == 0);

  // A pulse shorter than the debounce time is ignored, a longer one is a press
  Run(&in, CFG_DEBOUNCE_MS - 1u, 1u << PANEL_BTN_CYCLE_START, codes);
  Run(&in, 30u, 0u, codes);
  inputs_fill(&in, &s);
  CHECK(s.press_cnt[PANEL_BTN_CYCLE_START] == 0u && s.buttons == 0u);
  Run(&in, CFG_DEBOUNCE_MS, 1u << PANEL_BTN_CYCLE_START, codes);
  inputs_fill(&in, &s);
  CHECK(s.press_cnt[PANEL_BTN_CYCLE_START] == 1u && s.buttons == (1u << PANEL_BTN_CYCLE_START));
  // Contact bounce on release and on the next press: one release, one press
  for(unsigned i = 0u; i < 5u; i++)
  {
    Run(&in, 2u, 0u, codes);
    Run(&in, 2u, 1u << PANEL_BTN_CYCLE_START, codes);
  }
  Run(&in, 40u, 0u, codes);
  for(unsigned i = 0u; i < 5u; i++)
  {
    Run(&in, 2u, 1u << PANEL_BTN_CYCLE_START, codes);
    Run(&in, 2u, 0u, codes);
  }
  Run(&in, 40u, 1u << PANEL_BTN_CYCLE_START, codes);
  inputs_fill(&in, &s);
  CHECK(s.press_cnt[PANEL_BTN_CYCLE_START] == 2u);
  Run(&in, 40u, 0u, codes);
  // The counter wraps
  for(unsigned i = 0u; i < 300u; i++)
  {
    Run(&in, 20u, 1u << PANEL_BTN_RESET, codes);
    Run(&in, 20u, 0u, codes);
  }
  inputs_fill(&in, &s);
  CHECK(s.press_cnt[PANEL_BTN_RESET] == (uint8_t)300u);

  // Selector: a new position needs CFG_SEL_STABLE_SAMPLES equal samples,
  // and reads invalid in between
  pos[PANEL_SEL_MODE] = 4u;
  Codes(codes, pos);
  Run(&in, 1u, 0u, codes);
  inputs_fill(&in, &s);
  CHECK(s.sel[PANEL_SEL_MODE] == PANEL_SEL_INVALID || s.sel[PANEL_SEL_MODE] == 3u);
  Run(&in, CFG_SEL_SAMPLE_MS * CFG_SEL_STABLE_SAMPLES, 0u, codes);
  inputs_fill(&in, &s);
  CHECK(s.sel[PANEL_SEL_MODE] == 4u);
  // A code that never settles stays invalid
  for(unsigned i = 0u; i < 100u; i++)
  {
    codes[PANEL_SEL_AXIS] = (uint8_t)((i + 1u) % 2u); // starts with a code other than the settled one
    Run(&in, CFG_SEL_SAMPLE_MS, 0u, codes);
    inputs_fill(&in, &s);
    CHECK(s.sel[PANEL_SEL_AXIS] == PANEL_SEL_INVALID);
  }

  // Stuck push button at power-on: INPUT_FAULT, reported released, until released
  Codes(codes, pos);
  inputs_init(&in);
  Run(&in, 100u, (1u << PANEL_BTN_JOG_PLUS) | (1u << PANEL_BTN_COOLANT) | (1u << PANEL_BTN_ESTOP), codes);
  inputs_fill(&in, &s);
  CHECK(!in.startup);
  CHECK((s.flags & PANEL_FLAG_INPUT_FAULT) != 0u);
  CHECK(s.buttons == ((1u << PANEL_BTN_COOLANT) | (1u << PANEL_BTN_ESTOP))); // toggle and E-stop are legitimate
  CHECK(s.press_cnt[PANEL_BTN_JOG_PLUS] == 0u);
  Run(&in, 1000u, (1u << PANEL_BTN_JOG_PLUS) | (1u << PANEL_BTN_COOLANT), codes);
  inputs_fill(&in, &s);
  CHECK((s.flags & PANEL_FLAG_INPUT_FAULT) != 0u && (s.buttons & (1u << PANEL_BTN_JOG_PLUS)) == 0u);
  Run(&in, 30u, 1u << PANEL_BTN_COOLANT, codes); // released
  inputs_fill(&in, &s);
  CHECK((s.flags & PANEL_FLAG_INPUT_FAULT) == 0u && s.press_cnt[PANEL_BTN_JOG_PLUS] == 0u);
  Run(&in, 30u, (1u << PANEL_BTN_JOG_PLUS) | (1u << PANEL_BTN_COOLANT), codes); // pressed again: works
  inputs_fill(&in, &s);
  CHECK(s.press_cnt[PANEL_BTN_JOG_PLUS] == 1u && (s.buttons & (1u << PANEL_BTN_JOG_PLUS)) != 0u);

  // A chattering input can't hold STARTUP beyond CFG_STARTUP_MAX_MS
  inputs_init(&in);
  for(unsigned i = 0u; i < CFG_STARTUP_MAX_MS / 4u - 1u; i++)
  {
    Run(&in, 2u, 1u << PANEL_BTN_LUBE, codes);
    Run(&in, 2u, 0u, codes);
  }
  CHECK(in.startup);
  Run(&in, 4u, 0u, codes);
  CHECK(!in.startup);
  Section("input tests");
}

// ***   Frame scheduling   ****************************************************
static size_t PollAt(link_t* l, uint32_t t, const panel_status_t* s, const panel_hello_t* h, panel_frame_t* f)
{
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  panel_rx_t rx;
  size_t size = link_poll(l, t, s, h, frame, sizeof(frame));
  if(size != 0u)
  {
    panel_rx_init(&rx);
    for(size_t i = 0u; i < size; i++) CHECK(panel_rx_put(&rx, frame[i]));
    CHECK(panel_rx_get(&rx, f));
  }
  return size;
}

static void LinkTests(void)
{
  link_t l;
  panel_status_t s;
  panel_hello_t h = {PANEL_PROTO_REVISION, 0u, 1u, 0u, 0xBEEFu, PANEL_RESET_POWER};
  panel_frame_t f;
  memset(&s, 0, sizeof(s));
  memset(s.sel, PANEL_SEL_INVALID, sizeof(s.sel));
  link_init(&l);
  CHECK(PollAt(&l, 0u, &s, &h, &f) == 14u && f.type == PANEL_TYPE_HELLO && f.seq == 0u);
  CHECK(PollAt(&l, 0u, &s, &h, &f) == 31u && f.type == PANEL_TYPE_STATUS && f.seq == 1u);
  // The first STATUS is a change too: repeated once after the minimum interval
  for(uint32_t t = 1u; t < 5u; t++) CHECK(PollAt(&l, t, &s, &h, &f) == 0u);
  CHECK(PollAt(&l, 5u, &s, &h, &f) == 31u && f.seq == 2u);
  // Unchanged: the next STATUS after exactly the maximum interval
  for(uint32_t t = 6u; t < 25u; t++) CHECK(PollAt(&l, t, &s, &h, &f) == 0u);
  CHECK(PollAt(&l, 25u, &s, &h, &f) == 31u && f.seq == 3u);
  // A change 1 ms later waits for the minimum interval, then is repeated once
  s.buttons = 1u << PANEL_BTN_FEED_HOLD;
  for(uint32_t t = 26u; t < 30u; t++) CHECK(PollAt(&l, t, &s, &h, &f) == 0u);
  CHECK(PollAt(&l, 30u, &s, &h, &f) == 31u);
  panel_status_t d;
  CHECK(panel_status_decode(f.payload, f.len, &d) && d.buttons == s.buttons);
  for(uint32_t t = 31u; t < 35u; t++) CHECK(PollAt(&l, t, &s, &h, &f) == 0u);
  CHECK(PollAt(&l, 35u, &s, &h, &f) == 31u); // the repeat
  for(uint32_t t = 36u; t < 55u; t++) CHECK(PollAt(&l, t, &s, &h, &f) == 0u);
  CHECK(PollAt(&l, 55u, &s, &h, &f) == 31u);
  // HELLO every second, ahead of STATUS; STATUS keeps its 20 ms limit
  uint32_t last_status = 55u;
  for(uint32_t t = 56u; t < 1000u; t++)
  {
    if(PollAt(&l, t, &s, &h, &f) != 0u) { CHECK(f.type == PANEL_TYPE_STATUS); last_status = t; }
    CHECK(t - last_status <= PANEL_STATUS_MAX_INTERVAL_MS);
  }
  CHECK(PollAt(&l, 1000u, &s, &h, &f) == 14u && f.type == PANEL_TYPE_HELLO);
  panel_hello_t dh;
  CHECK(panel_hello_decode(f.payload, f.len, &dh) && dh.config_crc == 0xBEEFu);
  // Time wraps at 2^32 ms without a stall
  link_init(&l);
  CHECK(PollAt(&l, 0xFFFFFFF0u, &s, &h, &f) == 14u);
  CHECK(PollAt(&l, 0xFFFFFFF0u, &s, &h, &f) == 31u);
  CHECK(PollAt(&l, 0x00000004u, &s, &h, &f) == 31u); // 20 ms later across the wrap
  Section("link tests");
}

// ***   Encoder count, LED   **************************************************
static void MpgLedTests(void)
{
  mpg_t m;
  mpg_init(&m, 0xFFF0u);
  mpg_update(&m, 0x0010u); // +32 across the wrap
  CHECK(m.count == 32);
  mpg_update(&m, 0xFFF0u); // -32 back
  CHECK(m.count == 0);
  for(unsigned i = 0u; i < 100000u; i++) mpg_update(&m, (uint16_t)(m.last + 30000u));
  CHECK(m.count == 3000000000 - 4294967296); // wraps modulo 2^32
  mpg_init(&m, 5u);
  mpg_update(&m, 5u);
  CHECK(m.count == 0);

  CHECK(led_is_on(LED_UART_FAULT, 123u));
  CHECK(led_is_on(LED_OK, 1000u) && !led_is_on(LED_OK, 1500u));
  CHECK(led_is_on(LED_STARTUP, 10u) && !led_is_on(LED_STARTUP, 60u));
  CHECK(led_is_on(LED_SELECTOR, 100u) && !led_is_on(LED_SELECTOR, 300u));
  CHECK(led_is_on(LED_INPUT_FAULT, 50u) && !led_is_on(LED_INPUT_FAULT, 150u) && led_is_on(LED_INPUT_FAULT, 250u));
  Section("MPG and LED tests");
}

// ***   One PANEL_SIM period through inputs, link and the receiver   ********
static void SimTests(void)
{
  inputs_t in;
  link_t l;
  panel_rx_t rx;
  panel_status_t s;
  panel_hello_t h = {PANEL_PROTO_REVISION, FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH, cfg_crc(), 0u};
  uint8_t frame[PANEL_PROTO_MAX_FRAME];
  uint8_t seen_pos[PANEL_SEL_COUNT][17];
  unsigned presses[PANEL_BTN_COUNT];
  uint32_t last_status = 0u, max_gap = 0u, statuses = 0u;
  bool mode_invalid_seen = false, axis_invalid_seen = false, have_prev = false;
  panel_status_t prev;
  int32_t mpg_max = 0;
  memset(seen_pos, 0, sizeof(seen_pos));
  memset(presses, 0, sizeof(presses));
  memset(&s, 0, sizeof(s));
  inputs_init(&in);
  link_init(&l);
  panel_rx_init(&rx);
  for(uint32_t t = 0u; t < SIM_PERIOD_MS + 100u; t++)
  {
    uint16_t buttons;
    uint8_t codes[PANEL_SEL_COUNT];
    int32_t mpg;
    sim_inputs(t, &buttons, codes, &mpg);
    inputs_tick(&in, buttons, codes);
    inputs_fill(&in, &s);
    s.mpg_count = in.startup ? 0 : mpg;
    s.flags |= PANEL_FLAG_SIM;
    size_t size = link_poll(&l, t, &s, &h, frame, sizeof(frame));
    for(size_t i = 0u; i < size; i++)
    {
      panel_frame_t f;
      CHECK(panel_rx_put(&rx, frame[i]));
      while(panel_rx_get(&rx, &f))
      {
        panel_status_t d;
        if(f.type != PANEL_TYPE_STATUS) continue;
        CHECK(panel_status_decode(f.payload, f.len, &d));
        CHECK((d.flags & PANEL_FLAG_SIM) != 0u);
        CHECK((d.flags & PANEL_FLAG_INPUT_FAULT) == 0u);
        if(statuses > 0u && (t - last_status) > max_gap) max_gap = t - last_status;
        last_status = t;
        statuses++;
        if(have_prev && (d.flags & PANEL_FLAG_STARTUP) == 0u && (prev.flags & PANEL_FLAG_STARTUP) == 0u)
        {
          for(uint_fast8_t b = 0u; b < PANEL_BTN_COUNT; b++)
          {
            presses[b] += panel_press_delta(d.press_cnt[b], prev.press_cnt[b]);
          }
        }
        for(uint_fast8_t sel = 0u; sel < PANEL_SEL_COUNT; sel++)
        {
          if(d.sel[sel] != PANEL_SEL_INVALID) seen_pos[sel][d.sel[sel]] = 1u;
        }
        if(t >= 34100u && t < 35000u && d.sel[PANEL_SEL_MODE] == PANEL_SEL_INVALID) mode_invalid_seen = true;
        if(t >= 33100u && t < 34000u && d.sel[PANEL_SEL_AXIS] == 7u) axis_invalid_seen = true;
        if(d.mpg_count > mpg_max) mpg_max = d.mpg_count;
        prev = d;
        have_prev = true;
      }
    }
  }
  CHECK(rx.stats.err_crc == 0u && rx.stats.err_header == 0u && rx.stats.bytes_skipped == 0u);
  CHECK(max_gap <= PANEL_STATUS_MAX_INTERVAL_MS);
  for(uint_fast8_t b = 0u; b < PANEL_BTN_COUNT; b++)
  {
    // Every input is exercised; Jog + three times(alone, both, with Rapid)
    unsigned expected = (b == PANEL_BTN_JOG_PLUS) ? 3u : (b == PANEL_BTN_JOG_MINUS) ? 2u : 1u;
    CHECK(presses[b] == expected);
  }
  for(unsigned p = 1u; p <= 16u; p++) CHECK(seen_pos[PANEL_SEL_FEED][p] && seen_pos[PANEL_SEL_SPINDLE][p]);
  CHECK(seen_pos[PANEL_SEL_MODE][1] && seen_pos[PANEL_SEL_MODE][3] && seen_pos[PANEL_SEL_MODE][4]);
  CHECK(mode_invalid_seen && axis_invalid_seen);
  CHECK(mpg_max == 200 && prev.mpg_count == 0);
  printf("PanelMCU sim: %u STATUS frames in %u ms, longest gap %u ms\n", (unsigned)statuses,
         (unsigned)(SIM_PERIOD_MS + 100u), (unsigned)max_gap);
  Section("PANEL_SIM pattern tests");
}

int main(void)
{
  ConfigTests();
  InputTests();
  LinkTests();
  MpgLedTests();
  SimTests();
  if(failures != 0)
  {
    printf("PanelMCU logic: %d checks FAILED\n", failures);
    return 1;
  }
  printf("PanelMCU logic tests passed\n");
  return 0;
}
