/**
 * @file    bsp_gpio.c
 * @brief   [L1 BSP / Chip] STM32F411 GPIO (보드 핀 테이블 기반)
 * @details 핀 배치는 board_gpio.c 테이블에서 받고, 여기서는 레지스터 설정만 한다.
 *          출력은 BSRR(원자적 쓰기)로 다른 핀에 영향 없이 바꾼다.
 */
#include "chip.h"
#include "bsp_gpio.h"

#define BSP_GPIO_FIELD2_MASK    (0x3UL)     /* MODER, OSPEEDR, PUPDR : 핀당 2bit */
#define BSP_GPIO_FIELD4_MASK    (0xFUL)     /* AFR : 핀당 4bit */
#define BSP_GPIO_AFR_PINS       (8U)        /* AFR[0] : 0~7, AFR[1] : 8~15 */
#define BSP_GPIO_BSRR_RESET_POS (16U)
#define BSP_GPIO_PORT_STRIDE    (GPIOB_BASE - GPIOA_BASE)

/* 포트 주소 -> RCC AHB1ENR GPIOxEN 비트 (GPIOA = bit0, ... GPIOH = bit7) */
static uint32_t Bsp_Gpio_Get_Clock_Bit(const GPIO_TypeDef *port)
{
    uint32_t index = ((uint32_t)port - GPIOA_BASE) / BSP_GPIO_PORT_STRIDE;

    return (1UL << (RCC_AHB1ENR_GPIOAEN_Pos + index));
}

static void Bsp_Gpio_Set_Pin_Config(const chipGpioCfg_s *p_stCfg)
{
    GPIO_TypeDef *port   = p_stCfg->port;
    uint32_t      pin    = (uint32_t)p_stCfg->pin;
    uint32_t      shift2 = pin * 2U;
    uint32_t      shift4 = (pin % BSP_GPIO_AFR_PINS) * 4U;
    uint32_t      afrIdx = pin / BSP_GPIO_AFR_PINS;

    if (p_stCfg->mode == CHIP_GPIO_MODE_OUT)
    {
        /* 출력 모드로 바꾸기 전에 출력값을 먼저 정한다 (글리치 방지) */
        port->BSRR    = (p_stCfg->initLevel != 0U) ? (1UL << pin) : (1UL << (pin + BSP_GPIO_BSRR_RESET_POS));
        port->OTYPER &= ~(1UL << pin);                                   /* Push-Pull */
        port->OSPEEDR &= ~(BSP_GPIO_FIELD2_MASK << shift2);              /* Low speed */
    }
    else if (p_stCfg->mode == CHIP_GPIO_MODE_AF)
    {
        port->AFR[afrIdx] = (port->AFR[afrIdx] & ~(BSP_GPIO_FIELD4_MASK << shift4)) |
                            (((uint32_t)p_stCfg->af & BSP_GPIO_FIELD4_MASK) << shift4);
    }
    else
    {
        /* 입력 : 추가 설정 없음 */
    }

    port->PUPDR = (port->PUPDR & ~(BSP_GPIO_FIELD2_MASK << shift2)) | ((uint32_t)p_stCfg->pull << shift2);
    port->MODER = (port->MODER & ~(BSP_GPIO_FIELD2_MASK << shift2)) | ((uint32_t)p_stCfg->mode << shift2);
}

void Bsp_Gpio_Init(void)
{
    uint32_t i;

    for (i = 0U; i < (uint32_t)BSP_GPIO_PIN_COUNT; i++)
    {
        RCC->AHB1ENR |= Bsp_Gpio_Get_Clock_Bit(stBoardGpioTable[i].port);
    }
    (void)RCC->AHB1ENR;   /* 클럭 인가 후 레지스터 접근 전 지연 */

    for (i = 0U; i < (uint32_t)BSP_GPIO_PIN_COUNT; i++)
    {
        Bsp_Gpio_Set_Pin_Config(&stBoardGpioTable[i]);
    }
}

uint8_t Bsp_Gpio_Get_Level(bspGpioPin_e id)
{
    const chipGpioCfg_s *p_stCfg = &stBoardGpioTable[id];

    return (uint8_t)((p_stCfg->port->IDR >> p_stCfg->pin) & 1UL);
}

void Bsp_Gpio_Set_Level(bspGpioPin_e id, uint8_t level)
{
    const chipGpioCfg_s *p_stCfg = &stBoardGpioTable[id];
    uint32_t             pin     = (uint32_t)p_stCfg->pin;

    p_stCfg->port->BSRR = (level != 0U) ? (1UL << pin) : (1UL << (pin + BSP_GPIO_BSRR_RESET_POS));
}
