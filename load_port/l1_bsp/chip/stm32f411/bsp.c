/**
 * @file    bsp.c
 * @brief   [L1 BSP / Chip] 보드 기동 순서
 * @details 클럭이 바뀌면 tick·타이머 분주가 달라지므로 반드시 클럭을 먼저 설정한다.
 *          GPIO는 출력 초기 레벨(LOW)을 먼저 쓰고 출력 모드로 바꾼다. (bsp_gpio.c)
 *          워치독은 시작 시점을 서비스(system.c)가 정하도록 여기서 켜지 않는다.
 */
#include "chip.h"
#include "bsp.h"
#include "bsp_tick.h"
#include "bsp_gpio.h"
#include "bsp_icap.h"

#define BSP_CPACR_FPU_FULL  ((3UL << 20) | (3UL << 22))   /* CP10, CP11 Full access */

void Bsp_Init(void)
{
    SCB->CPACR |= BSP_CPACR_FPU_FULL;   /* hard-float ABI : FPU 명령 사용 전 허용 */
    __DSB();
    __ISB();

    Bsp_Clock_Init();
    Bsp_Tick_Init();
    Bsp_Gpio_Init();
    Bsp_Icap_Init();
}
