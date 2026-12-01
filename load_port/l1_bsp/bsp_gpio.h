/**
 * @file    bsp_gpio.h
 * @brief   [L1 BSP] GPIO (논리 핀 ID 기반)
 * @details 상위 계층은 포트·핀 번호 대신 아래 논리 ID만 사용한다.
 *          ID -> 실제 핀(포트, 번호, 모드, 풀업/다운, AF) 매핑은
 *          l1_bsp/board/<보드>/board_gpio.c 의 테이블 한 곳에서만 정한다.
 *          Get_Level/Set_Level은 전기적 레벨(0 = LOW, 1 = HIGH)이며, 신호 극성 해석은 L2 드라이버가 한다.
 */
#ifndef BSP_GPIO_H
#define BSP_GPIO_H

#include <stdint.h>

typedef enum
{
    /* E84 입력 (OHT Active -> Load Port) */
    BSP_GPIO_PIN_E84_VALID = 0,
    BSP_GPIO_PIN_E84_CS_0,
    BSP_GPIO_PIN_E84_TR_REQ,
    BSP_GPIO_PIN_E84_BUSY,
    BSP_GPIO_PIN_E84_COMPT,

    /* E84 출력 (Load Port -> OHT Active) */
    BSP_GPIO_PIN_E84_L_REQ,
    BSP_GPIO_PIN_E84_U_REQ,
    BSP_GPIO_PIN_E84_READY,
    BSP_GPIO_PIN_E84_HO_AVBL,
    BSP_GPIO_PIN_E84_ES,

    /* HC-SR04 초음파 센서 */
    BSP_GPIO_PIN_US_TRIG,
    BSP_GPIO_PIN_US_ECHO,          /* 입력캡처 타이머 채널 (AF) */

    BSP_GPIO_PIN_COUNT
} bspGpioPin_e;

void    Bsp_Gpio_Init(void);
uint8_t Bsp_Gpio_Get_Level(bspGpioPin_e id);
void    Bsp_Gpio_Set_Level(bspGpioPin_e id, uint8_t level);

#endif /* BSP_GPIO_H */
