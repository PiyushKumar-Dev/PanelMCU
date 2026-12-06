cmake_minimum_required(VERSION 3.20)

project(PanelMCU
  VERSION 0.1.0
  LANGUAGES ASM C)

# Bench test build: scripted inputs instead of the panel pins(App/sim.h).
# Every frame then carries PANEL_FLAG_SIM. Never on a machine with motors.
option(PANEL_SIM "Generate a scripted input pattern instead of reading the panel" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON) # CMSIS needs the GNU asm keyword

set(APP_SRC
  App/board.c App/config.c App/inputs.c App/link.c App/main.c App/sim.c)
set(HAL_SRC
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_cortex.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_iwdg.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr_ex.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc_ex.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim_ex.c
  Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_uart.c)

add_executable(PanelMCU ${APP_SRC} ${HAL_SRC} Core/Src/system_stm32f4xx.c Startup/startup_stm32f411ceux.s)

target_compile_definitions(PanelMCU PRIVATE $<$<CONFIG:DEBUG>:DEBUG> USE_HAL_DRIVER STM32F411xE
  $<$<BOOL:${PANEL_SIM}>:PANEL_SIM>)
target_compile_options(PanelMCU PRIVATE -ffunction-sections -fdata-sections)
# Own code: warnings are errors. ST's drivers are kept as delivered.
set_source_files_properties(${APP_SRC} PROPERTIES COMPILE_OPTIONS
  "-Wall;-Wextra;-Wshadow;-Wconversion;-Wsign-conversion;-Werror")

target_include_directories(PanelMCU PRIVATE
  App
  Core/Inc
  Drivers/CMSIS/Device/ST/STM32F4xx/Include
  Drivers/CMSIS/Include
  Drivers/STM32F4xx_HAL_Driver/Inc)

target_link_libraries(PanelMCU PRIVATE
  --specs=nano.specs -Wl,--gc-sections,-Map=${PROJECT_NAME}.map
  -T${CMAKE_CURRENT_SOURCE_DIR}/STM32F411CEUX_FLASH.ld)

add_custom_command(TARGET PanelMCU POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_NAME} ${PROJECT_NAME}.elf
  COMMAND ${CMAKE_OBJCOPY} -O ihex ${PROJECT_NAME} ${PROJECT_NAME}.hex
  COMMAND ${CMAKE_OBJCOPY} -O binary ${PROJECT_NAME} ${PROJECT_NAME}.bin
  COMMAND ${CMAKE_SIZE} ${PROJECT_NAME}.elf)
