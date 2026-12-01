/**
 * @file    bsp_wdg.c
 * @brief   [L1 BSP / Chip] 독립 워치독(IWDG)
 * @details BOARD_WDG_TIMEOUT_MS = 0 이면 미사용 (현재 설정, 사용 여부 추후 결정).
 *          사용 시 : LSI 약 32kHz / 32 = 약 1kHz -> 1 count 약 1ms, 최대 4095ms.
 *          IWDG는 한번 시작하면 리셋 전까지 멈출 수 없다. 디버거 정지 중에는 멈추도록 설정한다.
 */
#include "chip.h"
#include "bsp_wdg.h"

#define BSP_WDG_KEY_UNLOCK      (0x5555UL)
#define BSP_WDG_KEY_REFRESH     (0xAAAAUL)
#define BSP_WDG_KEY_START       (0xCCCCUL)
#define BSP_WDG_PRESCALER_32    (3UL)       /* PR = 011 : /32 */
#define BSP_WDG_RELOAD_MAX      (0x0FFFUL)

void Bsp_Wdg_Init(void)
{
    uint32_t reload;

    if (BOARD_WDG_TIMEOUT_MS != 0U)
    {
        reload = (uint32_t)BOARD_WDG_TIMEOUT_MS;
        if (reload > BSP_WDG_RELOAD_MAX)
        {
            reload = BSP_WDG_RELOAD_MAX;
        }

        DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP;

        IWDG->KR  = BSP_WDG_KEY_UNLOCK;
        IWDG->PR  = BSP_WDG_PRESCALER_32;
        IWDG->RLR = reload;
        IWDG->KR  = BSP_WDG_KEY_REFRESH;
        IWDG->KR  = BSP_WDG_KEY_START;
    }
}

void Bsp_Wdg_Refresh(void)
{
    if (BOARD_WDG_TIMEOUT_MS != 0U)
    {
        IWDG->KR = BSP_WDG_KEY_REFRESH;
    }
}
