/**
 * @file    bsp_tick.c
 * @brief   [L1 BSP / Chip] SysTick 1ms 시간 기준 + DWT 사이클 카운터 us 대기
 * @details SysTick 클럭 = HCLK, 1ms마다 인터럽트로 카운터 증가.
 *          us 대기는 Cortex-M4 DWT CYCCNT(HCLK 사이클 카운터)를 사용해 타이머를 따로 쓰지 않는다.
 */
#include "chip.h"
#include "bsp_tick.h"

#define BSP_TICK_HZ             (1000UL)
#define BSP_TICK_RELOAD         ((BOARD_HCLK_HZ / BSP_TICK_HZ) - 1UL)
#define BSP_TICK_CYCLE_PER_US   (BOARD_HCLK_HZ / 1000000UL)

static volatile uint32_t bspTickMs = 0U;

void Bsp_Tick_Init(void)
{
    bspTickMs = 0U;

    SysTick->CTRL = 0U;
    SysTick->LOAD = BSP_TICK_RELOAD;
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |   /* 프로세서 클럭(HCLK) */
                    SysTick_CTRL_TICKINT_Msk   |   /* 인터럽트 사용 */
                    SysTick_CTRL_ENABLE_Msk;

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* DWT 사용 허용 */
    DWT->CYCCNT       = 0U;
    DWT->CTRL        |= DWT_CTRL_CYCCNTENA_Msk;
}

/* 32bit 읽기는 원자적이므로 인터럽트 차단 불필요 */
uint32_t Bsp_Tick_Get_Ms(void)
{
    return bspTickMs;
}

/* 짧은 펄스 전용 (수십 us 이하). CYCCNT 0 복귀는 부호 없는 뺄셈으로 처리 */
void Bsp_Tick_Delay_Us(uint32_t delayUs)
{
    uint32_t startCycle = DWT->CYCCNT;
    uint32_t waitCycle  = delayUs * BSP_TICK_CYCLE_PER_US;

    while ((uint32_t)(DWT->CYCCNT - startCycle) < waitCycle)
    {
    }
}

/* 벡터 테이블 지정 함수명이라 명명규칙 예외 */
void SysTick_Handler(void)
{
    bspTickMs++;
}
