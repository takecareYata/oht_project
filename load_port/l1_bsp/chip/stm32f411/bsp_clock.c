/**
 * @file    bsp_clock.c
 * @brief   [L1 BSP / Chip] 시스템 클럭 설정 (HSI -> PLL)
 * @details 1601.DMA_EX clock.c와 같은 절차를 레지스터 비트 이름으로 다시 작성.
 *          분주값·PLL 계수는 board.h에서 받는다.
 *          1) HSI ON  2) Flash 캐시 리셋 후 Prefetch·캐시·대기 사이클 설정
 *          3) PLL 설정·ON  4) 버스 분주  5) SYSCLK = PLL
 */
#include "chip.h"

/* APB 분주값 -> CFGR PPREx 필드 (1 : 0xx, 2 : 100, 4 : 101, 8 : 110, 16 : 111) */
static uint32_t Bsp_Clock_Get_Ppre(uint32_t div)
{
    uint32_t field;

    switch (div)
    {
        case 2U:  field = 4U; break;
        case 4U:  field = 5U; break;
        case 8U:  field = 6U; break;
        case 16U: field = 7U; break;
        default:  field = 0U; break;   /* 1 */
    }

    return field;
}

void Bsp_Clock_Init(void)
{
    RCC->CR |= RCC_CR_HSION;
    while ((RCC->CR & RCC_CR_HSIRDY) == 0U)
    {
    }

    FLASH->ACR = FLASH_ACR_DCRST | FLASH_ACR_ICRST;
    FLASH->ACR = FLASH_ACR_DCEN | FLASH_ACR_ICEN | FLASH_ACR_PRFTEN |
                 ((uint32_t)BOARD_FLASH_LATENCY << FLASH_ACR_LATENCY_Pos);

    /* PLLSRC = HSI(0), PLLP 필드 = P / 2 - 1 */
    RCC->PLLCFGR = ((uint32_t)BOARD_PLL_Q << RCC_PLLCFGR_PLLQ_Pos) |
                   ((uint32_t)((BOARD_PLL_P / 2U) - 1U) << RCC_PLLCFGR_PLLP_Pos) |
                   ((uint32_t)BOARD_PLL_N << RCC_PLLCFGR_PLLN_Pos) |
                   ((uint32_t)BOARD_PLL_M << RCC_PLLCFGR_PLLM_Pos);

    RCC->CR |= RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) == 0U)
    {
    }

    /* AHB /1 (HPRE = 0) */
    RCC->CFGR = (Bsp_Clock_Get_Ppre(BOARD_APB2_DIV) << RCC_CFGR_PPRE2_Pos) |
                (Bsp_Clock_Get_Ppre(BOARD_APB1_DIV) << RCC_CFGR_PPRE1_Pos);

    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
    {
    }
}
