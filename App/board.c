//******************************************************************************
//  @file board.c
//
//  @details PanelMCU: hardware access on the STM32F411 BlackPill
//
//  @section LICENSE
//
//   SPDX-License-Identifier: BSD-3-Clause
//
//******************************************************************************

// *****************************************************************************
// ***   Includes   ************************************************************
// *****************************************************************************
#include "board.h"
#include "stm32f4xx_hal.h"

// *****************************************************************************
// ***   Hardware handles   ****************************************************
// *****************************************************************************
static UART_HandleTypeDef huart1;
static DMA_HandleTypeDef hdma_usart1_tx;
static TIM_HandleTypeDef htim4;
static IWDG_HandleTypeDef hiwdg;

static uint8_t reset_cause = 0u;
static bool hse_failed = false;
static bool tx_busy = false;
static uint32_t tx_start_ms = 0u;
static uint32_t tx_faults = 0u;

static GPIO_TypeDef* const ports[CFG_PORT_COUNT] = {GPIOA, GPIOB, GPIOC};

// *****************************************************************************
// ***   Private: 96 MHz from the 25 MHz crystal, or from HSI if it fails   **
// *****************************************************************************
// Both give the same clocks, so the UART baud rate is right either way; HSI
// is only less accurate(1 %), which 115200 baud tolerates.
static void ClockInit(void)
{
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_LSI;
  osc.HSEState = RCC_HSE_ON;
  osc.LSIState = RCC_LSI_ON;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLM = 25u;
  osc.PLL.PLLN = 192u;
  osc.PLL.PLLP = RCC_PLLP_DIV2;
  osc.PLL.PLLQ = 4u;
  if(HAL_RCC_OscConfig(&osc) != HAL_OK)
  {
    hse_failed = true;
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSI;
    osc.HSEState = RCC_HSE_OFF;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM = 16u;
    (void)HAL_RCC_OscConfig(&osc); // on failure HSI 16 MHz stays the clock: slow, but running
  }
  clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV2;
  clk.APB2CLKDivider = RCC_HCLK_DIV1;
  (void)HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3);
}

// *****************************************************************************
// ***   Private: read and clear the reset flags   ****************************
// *****************************************************************************
static void ReadResetCause(void)
{
  uint32_t csr = RCC->CSR;
  if((csr & RCC_CSR_PORRSTF) != 0u) reset_cause |= PANEL_RESET_POWER;
  if((csr & RCC_CSR_PINRSTF) != 0u) reset_cause |= PANEL_RESET_PIN;
  if((csr & RCC_CSR_IWDGRSTF) != 0u) reset_cause |= PANEL_RESET_IWDG;
  if((csr & RCC_CSR_WWDGRSTF) != 0u) reset_cause |= PANEL_RESET_WWDG;
  if((csr & RCC_CSR_SFTRSTF) != 0u) reset_cause |= PANEL_RESET_SOFTWARE;
  if((csr & RCC_CSR_BORRSTF) != 0u) reset_cause |= PANEL_RESET_BROWNOUT;
  if((csr & RCC_CSR_LPWRRSTF) != 0u) reset_cause |= PANEL_RESET_LOW_POWER;
  RCC->CSR |= RCC_CSR_RMVF;
}

// *****************************************************************************
// ***   Private: one input pin with pull-up   *********************************
// *****************************************************************************
static void InitInput(const cfg_input_t* in)
{
  GPIO_InitTypeDef g = {0};
  g.Pin = (uint32_t)(1u << in->pin);
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_PULLUP;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(ports[in->port], &g);
}

// *****************************************************************************
// ***   Private: GPIO: inputs, LED   *****************************************
// *****************************************************************************
static void GpioInit(void)
{
  GPIO_InitTypeDef g = {0};
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  for(uint_fast8_t i = 0u; i < PANEL_BTN_COUNT; i++)
  {
    InitInput(&cfg_buttons[i]);
  }
  for(uint_fast8_t s = 0u; s < PANEL_SEL_COUNT; s++)
  {
    for(uint_fast8_t n = 0u; n < cfg_selectors[s].bits; n++)
    {
      InitInput(&cfg_selectors[s].bit[n]);
    }
  }
  // Status LED PC13, active low: off
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
  g.Pin = GPIO_PIN_13;
  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &g);
}

// *****************************************************************************
// ***   Private: TIM4 encoder mode on PB6/PB7(MPG A/B)   ********************
// *****************************************************************************
static void EncoderInit(void)
{
  GPIO_InitTypeDef g = {0};
  TIM_Encoder_InitTypeDef enc = {0};
  __HAL_RCC_TIM4_CLK_ENABLE();
  g.Pin = GPIO_PIN_6 | GPIO_PIN_7;
  g.Mode = GPIO_MODE_AF_PP;
  g.Pull = GPIO_PULLUP;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  g.Alternate = GPIO_AF2_TIM4;
  HAL_GPIO_Init(GPIOB, &g);
  htim4.Instance = TIM4;
  htim4.Init.Prescaler = 0u;
  htim4.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim4.Init.Period = 0xFFFFu;
  htim4.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  // x4: both edges of both channels(400 counts per turn of a 100 PPR wheel)
  enc.EncoderMode = TIM_ENCODERMODE_TI12;
  enc.IC1Polarity = TIM_ICPOLARITY_RISING;
  enc.IC1Selection = TIM_ICSELECTION_DIRECTTI;
  enc.IC1Prescaler = TIM_ICPSC_DIV1;
  enc.IC1Filter = 0x0Fu; // 8 samples at fDTS/32: rejects spikes shorter than about 3 us
  enc.IC2Polarity = TIM_ICPOLARITY_RISING;
  enc.IC2Selection = TIM_ICSELECTION_DIRECTTI;
  enc.IC2Prescaler = TIM_ICPSC_DIV1;
  enc.IC2Filter = 0x0Fu;
  (void)HAL_TIM_Encoder_Init(&htim4, &enc);
  (void)HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL);
}

// *****************************************************************************
// ***   Private: USART1 TX on PA9 with DMA2 Stream7 channel 4   **************
// *****************************************************************************
// TX only: PA10, the USART1 RX pin, is an input of the panel(option P1).
static void UartInit(void)
{
  GPIO_InitTypeDef g = {0};
  __HAL_RCC_USART1_CLK_ENABLE();
  __HAL_RCC_DMA2_CLK_ENABLE();
  g.Pin = GPIO_PIN_9;
  g.Mode = GPIO_MODE_AF_PP;
  g.Pull = GPIO_PULLUP;
  g.Speed = GPIO_SPEED_FREQ_HIGH;
  g.Alternate = GPIO_AF7_USART1;
  HAL_GPIO_Init(GPIOA, &g);

  hdma_usart1_tx.Instance = DMA2_Stream7;
  hdma_usart1_tx.Init.Channel = DMA_CHANNEL_4;
  hdma_usart1_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
  hdma_usart1_tx.Init.PeriphInc = DMA_PINC_DISABLE;
  hdma_usart1_tx.Init.MemInc = DMA_MINC_ENABLE;
  hdma_usart1_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
  hdma_usart1_tx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
  hdma_usart1_tx.Init.Mode = DMA_NORMAL;
  hdma_usart1_tx.Init.Priority = DMA_PRIORITY_LOW;
  hdma_usart1_tx.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
  (void)HAL_DMA_Init(&hdma_usart1_tx);

  huart1.Instance = USART1;
  huart1.Init.BaudRate = PANEL_PROTO_BAUD;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  (void)HAL_UART_Init(&huart1);
  __HAL_LINKDMA(&huart1, hdmatx, hdma_usart1_tx);

  HAL_NVIC_SetPriority(DMA2_Stream7_IRQn, 5u, 0u);
  HAL_NVIC_EnableIRQ(DMA2_Stream7_IRQn);
  HAL_NVIC_SetPriority(USART1_IRQn, 5u, 0u);
  HAL_NVIC_EnableIRQ(USART1_IRQn);
}

// *****************************************************************************
// ***   Private: independent watchdog, about 250 ms   ************************
// *****************************************************************************
static void WatchdogInit(void)
{
  __HAL_DBGMCU_FREEZE_IWDG(); // stops while a debugger halts the core
  hiwdg.Instance = IWDG;
  hiwdg.Init.Prescaler = IWDG_PRESCALER_32;
  hiwdg.Init.Reload = CFG_IWDG_RELOAD;
  (void)HAL_IWDG_Init(&hiwdg);
}

// *****************************************************************************
// ***   Global: clock, pins, timer, UART, watchdog   ************************
// *****************************************************************************
void board_init(void)
{
  ReadResetCause();
  (void)HAL_Init();
  ClockInit();
  GpioInit();
  EncoderInit();
  UartInit();
  WatchdogInit();
}

// *****************************************************************************
// ***   Global: PANEL_RESET_* bits of this start   ****************************
// *****************************************************************************
uint8_t board_reset_cause(void)
{
  return reset_cause;
}

// *****************************************************************************
// ***   Global: true if the 25 MHz crystal didn't start(running on HSI)   ****
// *****************************************************************************
bool board_hse_failed(void)
{
  return hse_failed;
}

// *****************************************************************************
// ***   Global: milliseconds since start   ************************************
// *****************************************************************************
uint32_t board_ms(void)
{
  return HAL_GetTick();
}

// *****************************************************************************
// ***   Global: input data registers of GPIOA, GPIOB, GPIOC   ****************
// *****************************************************************************
void board_read_ports(uint16_t idr[CFG_PORT_COUNT])
{
  for(uint_fast8_t p = 0u; p < CFG_PORT_COUNT; p++)
  {
    idr[p] = (uint16_t)ports[p]->IDR;
  }
}

// *****************************************************************************
// ***   Global: handwheel timer count   ***************************************
// *****************************************************************************
uint16_t board_encoder(void)
{
  return (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
}

// *****************************************************************************
// ***   Global: can a frame be sent now   *************************************
// *****************************************************************************
bool board_tx_ready(void)
{
  if(tx_busy)
  {
    if(huart1.gState == HAL_UART_STATE_READY)
    {
      tx_busy = false;
    }
    else if((uint32_t)(HAL_GetTick() - tx_start_ms) >= CFG_TX_TIMEOUT_MS)
    {
      // A frame takes 2.7 ms; a transfer still running after 50 ms hangs
      (void)HAL_UART_AbortTransmit(&huart1);
      tx_faults++;
      tx_busy = false;
    }
    else
    {
      ; // Do nothing - MISRA rule
    }
  }
  return !tx_busy;
}

// *****************************************************************************
// ***   Global: send a frame by DMA, the data must stay valid until ready   **
// *****************************************************************************
bool board_tx_start(const uint8_t* data, size_t len)
{
  bool ok = !tx_busy && (len <= UINT16_MAX) && (HAL_UART_Transmit_DMA(&huart1, data, (uint16_t)len) == HAL_OK);
  if(ok)
  {
    tx_busy = true;
    tx_start_ms = HAL_GetTick();
  }
  else
  {
    tx_faults++;
  }
  return ok;
}

// *****************************************************************************
// ***   Global: number of transfers aborted or refused   ********************
// *****************************************************************************
uint32_t board_tx_faults(void)
{
  return tx_faults;
}

// *****************************************************************************
// ***   Global: status LED   **************************************************
// *****************************************************************************
void board_led(bool on)
{
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

// *****************************************************************************
// ***   Global: refresh the independent watchdog   *************************
// *****************************************************************************
void board_watchdog(void)
{
  (void)HAL_IWDG_Refresh(&hiwdg);
}

// *****************************************************************************
// ***   Interrupt handlers   **************************************************
// *****************************************************************************
// Faults(HardFault and the others) keep the startup file's endless loop: the
// watchdog then resets the panel, and the next HELLO reports it.
void SysTick_Handler(void);
void DMA2_Stream7_IRQHandler(void);
void USART1_IRQHandler(void);

void SysTick_Handler(void)
{
  HAL_IncTick();
}

void DMA2_Stream7_IRQHandler(void)
{
  HAL_DMA_IRQHandler(&hdma_usart1_tx);
}

void USART1_IRQHandler(void)
{
  HAL_UART_IRQHandler(&huart1);
}
