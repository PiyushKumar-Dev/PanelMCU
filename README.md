# PanelMCU

Firmware for the operator panel MCU (STM32F411CEU6 BlackPill) of the SmartPendant Machine Control Panel.
It reads the panel buttons, switches, Gray-code selectors and MPG handwheel and streams their state to
SmartPendant over UART. It never talks to the grblHAL controller and never controls motors.

Protocol, pin map and build instructions: see `../docs/` (PROTOCOL.md, PINMAP.md, BUILD_FLASH.md).
