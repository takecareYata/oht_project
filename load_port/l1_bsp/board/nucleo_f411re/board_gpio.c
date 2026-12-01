/**
 * @file    board_gpio.c
 * @brief   [L1 BSP / Board] NUCLEO-F411RE 핀 배치표
 * @details 논리 핀 ID(bsp_gpio.h) -> 실제 핀 매핑. 배선이 바뀌면 이 표만 수정한다.
 *
 *          E84 입력  : PC0 VALID, PC1 CS_0, PC2 TR_REQ, PC3 BUSY, PC4 COMPT
 *                      Input + Pull-down (선이 빠지면 OFF로 읽힘)
 *          E84 출력  : PC5 L_REQ, PC6 U_REQ, PC7 READY, PC8 HO_AVBL, PC9 ES
 *                      Output Push-Pull, Low speed, 초기값 LOW
 *          HC-SR04   : PA8 TRIG (Output, 초기 LOW)
 *                      PB6 ECHO (AF2 = TIM4_CH1, 5V 입력은 FT핀, 분압 권장)
 */
#include "chip.h"

const chipGpioCfg_s stBoardGpioTable[BSP_GPIO_PIN_COUNT] =
{
    /*                        port   pin  mode               pull                af   init */
    [BSP_GPIO_PIN_E84_VALID]   = { GPIOC, 0U, CHIP_GPIO_MODE_IN,  CHIP_GPIO_PULL_DOWN, 0U, 0U },
    [BSP_GPIO_PIN_E84_CS_0]    = { GPIOC, 1U, CHIP_GPIO_MODE_IN,  CHIP_GPIO_PULL_DOWN, 0U, 0U },
    [BSP_GPIO_PIN_E84_TR_REQ]  = { GPIOC, 2U, CHIP_GPIO_MODE_IN,  CHIP_GPIO_PULL_DOWN, 0U, 0U },
    [BSP_GPIO_PIN_E84_BUSY]    = { GPIOC, 3U, CHIP_GPIO_MODE_IN,  CHIP_GPIO_PULL_DOWN, 0U, 0U },
    [BSP_GPIO_PIN_E84_COMPT]   = { GPIOC, 4U, CHIP_GPIO_MODE_IN,  CHIP_GPIO_PULL_DOWN, 0U, 0U },

    [BSP_GPIO_PIN_E84_L_REQ]   = { GPIOC, 5U, CHIP_GPIO_MODE_OUT, CHIP_GPIO_PULL_NONE, 0U, 0U },
    [BSP_GPIO_PIN_E84_U_REQ]   = { GPIOC, 6U, CHIP_GPIO_MODE_OUT, CHIP_GPIO_PULL_NONE, 0U, 0U },
    [BSP_GPIO_PIN_E84_READY]   = { GPIOC, 7U, CHIP_GPIO_MODE_OUT, CHIP_GPIO_PULL_NONE, 0U, 0U },
    [BSP_GPIO_PIN_E84_HO_AVBL] = { GPIOC, 8U, CHIP_GPIO_MODE_OUT, CHIP_GPIO_PULL_NONE, 0U, 0U },
    [BSP_GPIO_PIN_E84_ES]      = { GPIOC, 9U, CHIP_GPIO_MODE_OUT, CHIP_GPIO_PULL_NONE, 0U, 0U },

    [BSP_GPIO_PIN_US_TRIG]     = { GPIOA, 8U, CHIP_GPIO_MODE_OUT, CHIP_GPIO_PULL_NONE, 0U, 0U },
    [BSP_GPIO_PIN_US_ECHO]     = { GPIOB, 6U, CHIP_GPIO_MODE_AF,  CHIP_GPIO_PULL_NONE, 2U, 0U },
};
