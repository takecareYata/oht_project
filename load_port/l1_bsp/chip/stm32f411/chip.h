/**
 * @file    chip.h
 * @brief   [L1 BSP / Chip] STM32F411 구현 내부 공통 헤더
 * @details l1_bsp/chip/stm32f411/ 와 l1_bsp/board/<보드>/ 안에서만 include한다.
 *          (L2 이상에서 include 금지 : 레지스터 정의가 노출됨)
 *          MCU 계열이 바뀌면 chip/<새 MCU>/ 폴더를 같은 인터페이스(l1_bsp 폴더의 bsp_xxx.h)로 새로 작성한다.
 */
#ifndef CHIP_H
#define CHIP_H

#include <stdint.h>
#include "stm32f4xx.h"
#include "board.h"
#include "bsp_gpio.h"

/* ---- GPIO 핀 설정 테이블 항목 (board_gpio.c에서 정의) ---- */
typedef enum
{
    CHIP_GPIO_MODE_IN  = 0U,   /* MODER 00 */
    CHIP_GPIO_MODE_OUT = 1U,   /* MODER 01, Push-Pull, Low speed */
    CHIP_GPIO_MODE_AF  = 2U    /* MODER 10 */
} chipGpioMode_e;

typedef enum
{
    CHIP_GPIO_PULL_NONE = 0U,  /* PUPDR 00 */
    CHIP_GPIO_PULL_UP   = 1U,  /* PUPDR 01 */
    CHIP_GPIO_PULL_DOWN = 2U   /* PUPDR 10 */
} chipGpioPull_e;

typedef struct chipGpioCfg_s
{
    GPIO_TypeDef *port;
    uint8_t       pin;         /* 0 ~ 15 */
    chipGpioMode_e  mode;
    chipGpioPull_e  pull;
    uint8_t       af;          /* MODE_AF일 때 AF 번호 0 ~ 15 */
    uint8_t       initLevel;   /* MODE_OUT일 때 초기 출력 레벨 */
} chipGpioCfg_s;

extern const chipGpioCfg_s stBoardGpioTable[BSP_GPIO_PIN_COUNT];

/* ---- chip 내부 전용 함수 (Bsp_Init에서 호출) ---- */
void Bsp_Clock_Init(void);

#endif /* CHIP_H */
