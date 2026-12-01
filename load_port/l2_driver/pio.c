/**
 * @file    pio.c
 * @brief   [L2 Driver] E84 PIO 입출력 드라이버
 * @details 극성 : Active-High (ON = HIGH, OFF = LOW)
 *          핀 설정(입력 풀다운, 출력 Push-Pull·초기 LOW)은 Bsp_Gpio_Init()에서 끝난 상태로 시작한다.
 *          이 파일은 레지스터·핀 번호를 모르고, 논리 핀 ID(bsp_gpio.h)만 사용한다.
 */
#include "bsp_gpio.h"
#include "pio.h"

#define PIO_SIGNAL_COUNT    (5U)
#define PIO_LEVEL_ON        (1U)    /* Active-High */
#define PIO_LEVEL_OFF       (0U)

/* 비트 순서(bit0 ~ bit4) = 아래 배열 순서 */
static const bspGpioPin_e pioInPin[PIO_SIGNAL_COUNT] =
{
    BSP_GPIO_PIN_E84_VALID, BSP_GPIO_PIN_E84_CS_0, BSP_GPIO_PIN_E84_TR_REQ, BSP_GPIO_PIN_E84_BUSY, BSP_GPIO_PIN_E84_COMPT
};

static const bspGpioPin_e pioOutPin[PIO_SIGNAL_COUNT] =
{
    BSP_GPIO_PIN_E84_L_REQ, BSP_GPIO_PIN_E84_U_REQ, BSP_GPIO_PIN_E84_READY, BSP_GPIO_PIN_E84_HO_AVBL, BSP_GPIO_PIN_E84_ES
};

static uint8_t pioOutState = 0U;

/* 출력 전체 OFF, 상태 초기화 (핀 설정은 Bsp_Gpio_Init에서 완료) */
void Pio_Init_Output(void)
{
    pioOutState = PIO_OUT_ALL;
    Pio_Set_Output(PIO_OUT_ALL, false);
}

/* 입력 5핀을 읽어 비트마스크로 반환 (bit = 1 : ON) */
uint8_t Pio_Get_Input(void)
{
    uint8_t  inMask = 0U;
    uint32_t i;

    for (i = 0U; i < PIO_SIGNAL_COUNT; i++)
    {
        if (Bsp_Gpio_Get_Level(pioInPin[i]) == PIO_LEVEL_ON)
        {
            inMask = (uint8_t)(inMask | (uint8_t)(1U << i));
        }
    }

    return inMask;
}

/* outMask에 포함된 출력 핀을 ON/OFF (포함되지 않은 핀은 그대로) */
void Pio_Set_Output(uint8_t outMask, bool on)
{
    uint8_t  level = (on == true) ? PIO_LEVEL_ON : PIO_LEVEL_OFF;
    uint32_t i;

    for (i = 0U; i < PIO_SIGNAL_COUNT; i++)
    {
        if ((outMask & (uint8_t)(1U << i)) != 0U)
        {
            Bsp_Gpio_Set_Level(pioOutPin[i], level);
        }
    }

    if (on == true)
    {
        pioOutState = (uint8_t)(pioOutState | (outMask & PIO_OUT_ALL));
    }
    else
    {
        pioOutState = (uint8_t)(pioOutState & (uint8_t)(~outMask));
    }
}

/* 현재 출력 상태 비트마스크 반환 (디버깅용) */
uint8_t Pio_Get_Output(void)
{
    return pioOutState;
}
