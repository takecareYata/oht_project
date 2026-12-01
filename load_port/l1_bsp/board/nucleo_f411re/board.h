/**
 * @file    board.h
 * @brief   [L1 BSP / Board] NUCLEO-F411RE 보드 설정 (클럭, 타이머 배정, 워치독)
 * @details 같은 MCU(STM32F411)에서 보드·배선만 바뀌면 이 폴더(board/<보드>/)만 새로 만든다.
 *            - 핀 배치 : board_gpio.c
 *            - 클럭, 타이머·IRQ 배정, 워치독 : 이 파일
 *          이 헤더는 l1_bsp/chip/ 구현에서만 include한다. (L2 이상에서 include 금지)
 */
#ifndef BOARD_H
#define BOARD_H

#include "stm32f4xx.h"

/* ---------------------------------------------------------------------------
 * 클럭 : HSI 16MHz -> PLL -> SYSCLK 96MHz
 *   VCO  = HSI / PLLM * PLLN = 16 / 8 * 192 = 384MHz
 *   SYSCLK = VCO / PLLP = 384 / 4 = 96MHz, USB/SDIO = VCO / PLLQ = 48MHz
 *   AHB /1 = 96MHz, APB1 /2 = 48MHz (최대 50MHz), APB2 /1 = 96MHz
 * ------------------------------------------------------------------------- */
#define BOARD_HSI_HZ            (16000000UL)
#define BOARD_PLL_M             (8U)
#define BOARD_PLL_N             (192U)
#define BOARD_PLL_P             (4U)        /* 2, 4, 6, 8 중 하나 */
#define BOARD_PLL_Q             (8U)
#define BOARD_AHB_DIV           (1U)        /* 1 고정 (HCLK = SYSCLK) */
#define BOARD_APB1_DIV          (2U)        /* 1, 2, 4, 8, 16 */
#define BOARD_APB2_DIV          (1U)        /* 1, 2, 4, 8, 16 */
#define BOARD_FLASH_LATENCY     (3U)        /* 96MHz @3.3V : 3WS */

#define BOARD_SYSCLK_HZ         ((BOARD_HSI_HZ / BOARD_PLL_M) * BOARD_PLL_N / BOARD_PLL_P)
#define BOARD_HCLK_HZ           (BOARD_SYSCLK_HZ / BOARD_AHB_DIV)
#define BOARD_PCLK1_HZ          (BOARD_HCLK_HZ / BOARD_APB1_DIV)
/* APB 분주가 1이 아니면 타이머 클럭은 PCLK x2 */
#define BOARD_TIM_APB1_HZ       ((BOARD_APB1_DIV == 1U) ? BOARD_PCLK1_HZ : (BOARD_PCLK1_HZ * 2UL))

/* ---------------------------------------------------------------------------
 * HC-SR04 ECHO 입력캡처 : TIM4_CH1 (PB6, AF2) / 1 tick = 1us
 *   ECHO 핀 자체(PB6, AF2)는 board_gpio.c 테이블에서 설정한다.
 *   채널은 CH1 고정 (bsp_icap.c), 다른 채널을 쓰려면 bsp_icap.c 수정 필요.
 * ------------------------------------------------------------------------- */
#define BOARD_US_ECHO_TIM           TIM4
#define BOARD_US_ECHO_TIM_HZ        BOARD_TIM_APB1_HZ
#define BOARD_US_ECHO_TIM_MAX       (0xFFFFUL)                  /* TIM4는 16bit 카운터 */
#define BOARD_US_ECHO_TIM_CLK_EN()  (RCC->APB1ENR |= RCC_APB1ENR_TIM4EN)
#define BOARD_US_ECHO_IRQN          TIM4_IRQn
#define BOARD_US_ECHO_IRQ_HANDLER   TIM4_IRQHandler

/* ---------------------------------------------------------------------------
 * 워치독 (IWDG, LSI 약 32kHz)
 *   0 : 미사용 / 1 ~ 4095 : 타임아웃(ms)  ※ 사용 여부 추후 결정, 현재 미사용
 * ------------------------------------------------------------------------- */
#define BOARD_WDG_TIMEOUT_MS    (0U)

#endif /* BOARD_H */
