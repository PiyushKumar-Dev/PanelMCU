# PanelMCU

Firmware for the operator panel MCU (STM32F411CEU6 BlackPill) of the SmartPendant Machine Control Panel.
It reads the panel buttons, switches, Gray-code selectors and MPG handwheel and streams their state to
SmartPendant over UART. It never talks to the grblHAL controller and never controls motors.

Protocol, pin map and build instructions: see `../SmartPendant/docs/` (PROTOCOL.md, PINMAP.md, BUILD_FLASH.md).

`App/PanelProtocol.h` is the link protocol header shared with SmartPendant
(`SmartPendant/Application/PanelProtocol.h`). The two copies must stay identical:
edit both, then run `../SmartPendant/tools/check_shared.sh`. Its host test is
`SmartPendant/Tests/host/panel_protocol.c`, which compiles the header as C11 and C++17.

## Build (Linux / WSL, arm-none-eabi-gcc, CMake, Ninja)

```
mkdir build-release && cd build-release
cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=../cmake/arm_none_eabi_gcc.cmake -DCMAKE_BUILD_TYPE=Release ..
ninja                      # PanelMCU.elf / .hex / .bin
```

`-DPANEL_SIM=ON` builds the bench test version: it ignores the panel pins and plays the
scripted pattern of `App/sim.h` (every frame carries the SIM flag). **It presses Jog,
Cycle Start and the aux buttons: connect it only to a controller without motors, spindle
or aux loads.** Flash with an ST-Link over SWD (the panel's USB pins are inputs, option P1).

## Layout

| File | What |
|---|---|
| `App/config.h`, `App/config.c` | Pin map (../SmartPendant/docs/PINMAP.md, option P1), Gray tables, timings - change wiring here |
| `App/inputs.*` | Debounce, press counters, selector stability, STARTUP, stuck push buttons |
| `App/link.*` | When to send HELLO / STATUS (../SmartPendant/docs/PROTOCOL.md section 5) |
| `App/mpg.h` | 16-bit encoder timer -> 32-bit count |
| `App/led.h` | Status LED patterns |
| `App/sim.*` | PANEL_SIM pattern |
| `App/board.*` | The only hardware code: clock, GPIO, TIM4 encoder, USART1 TX DMA, IWDG |
| `App/main.c` | Super-loop |
| `Drivers/`, `Startup/`, `STM32F411CEUX_FLASH.ld`, `Core/` | ST CMSIS/HAL, startup and linker script, copied from SmartPendant (same MCU) |

## Tests

`Tests/host/run.sh` (Linux/WSL) builds everything but `board.c`/`main.c` on the PC under
ASan/UBSan with warnings as errors and checks the tables, debounce, stuck buttons,
selector stability, frame timing, the encoder count and one full PANEL_SIM period
through the real receiver.
