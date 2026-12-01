/**
 * @file    bsp_icap.c
 * @brief   [L1 BSP / Chip] 타이머 입력캡처로 펄스 폭(us) 측정
 * @details 타이머 인스턴스·IRQ는 board.h(BOARD_US_ECHO_*), 채널은 CH1 고정.
 *          타이머 : 1MHz 프리런(1 tick = 1us), CH1 입력캡처(TI1), CC1P=1 + CC1NP=1 -> 양 엣지 캡처
 *          ISR    : 캡처 시점 핀 레벨로 상승/하강 구분 -> 하강 시 폭 계산 후 완료 표시
 *          카운터 오버플로(16bit = 65.5ms)는 부호 없는 뺄셈 + 마스크로 처리
 */
#include <stddef.h>
#include "chip.h"
#include "bsp_gpio.h"
#include "bsp_icap.h"

#define BSP_ICAP_TICK_HZ    (1000000UL)     /* 1 tick = 1us */
#define BSP_ICAP_PSC        ((BOARD_US_ECHO_TIM_HZ / BSP_ICAP_TICK_HZ) - 1UL)

typedef enum
{
    BSP_ICAP_STEP_IDLE = 0,
    BSP_ICAP_STEP_WAIT_RISE,
    BSP_ICAP_STEP_WAIT_FALL,
    BSP_ICAP_STEP_DONE
} bspIcapStep_e;

/* ISR과 공유하는 변수 */
static volatile bspIcapStep_e bspIcapStepState[BSP_ICAP_CH_COUNT];
static volatile uint32_t    bspIcapRiseCount[BSP_ICAP_CH_COUNT];
static volatile uint32_t    bspIcapWidthUs[BSP_ICAP_CH_COUNT];

void Bsp_Icap_Init(void)
{
    TIM_TypeDef *tim = BOARD_US_ECHO_TIM;

    bspIcapStepState[BSP_ICAP_CH_US_ECHO] = BSP_ICAP_STEP_IDLE;
    bspIcapRiseCount[BSP_ICAP_CH_US_ECHO] = 0U;
    bspIcapWidthUs[BSP_ICAP_CH_US_ECHO]   = 0U;

    BOARD_US_ECHO_TIM_CLK_EN();

    tim->CR1   = 0U;
    tim->PSC   = BSP_ICAP_PSC;
    tim->ARR   = BOARD_US_ECHO_TIM_MAX;
    tim->CCER  = 0U;                                       /* 설정 전 캡처 비활성 */
    tim->CCMR1 = (tim->CCMR1 & ~(TIM_CCMR1_CC1S | TIM_CCMR1_IC1PSC | TIM_CCMR1_IC1F))
               | TIM_CCMR1_CC1S_0;                         /* CC1S = 01 : IC1 <- TI1 */
    tim->CCER  = TIM_CCER_CC1P | TIM_CCER_CC1NP | TIM_CCER_CC1E;
    tim->EGR   = TIM_EGR_UG;                               /* PSC 즉시 반영 */
    tim->SR    = 0U;
    tim->DIER  = TIM_DIER_CC1IE;

    NVIC_ClearPendingIRQ(BOARD_US_ECHO_IRQN);
    NVIC_EnableIRQ(BOARD_US_ECHO_IRQN);

    tim->CR1 = TIM_CR1_CEN;
}

void Bsp_Icap_Set_Arm(bspIcapCh_e id)
{
    if (id < BSP_ICAP_CH_COUNT)
    {
        bspIcapStepState[id] = BSP_ICAP_STEP_WAIT_RISE;
    }
}

void Bsp_Icap_Set_Disarm(bspIcapCh_e id)
{
    if (id < BSP_ICAP_CH_COUNT)
    {
        bspIcapStepState[id] = BSP_ICAP_STEP_IDLE;
    }
}

/* ISR이 폭을 먼저 쓰고 DONE을 표시하므로, DONE 확인 후 폭을 읽으면 일관된 값이다 */
bool Bsp_Icap_Read_Pulse(bspIcapCh_e id, uint32_t *pWidthUs)
{
    bool done = false;

    if ((id < BSP_ICAP_CH_COUNT) && (pWidthUs != NULL))
    {
        if (bspIcapStepState[id] == BSP_ICAP_STEP_DONE)
        {
            *pWidthUs            = bspIcapWidthUs[id];
            bspIcapStepState[id] = BSP_ICAP_STEP_IDLE;
            done                 = true;
        }
    }

    return done;
}

/* 벡터 테이블 지정 함수명이라 명명규칙 예외 (board.h에서 실제 이름으로 치환) */
void BOARD_US_ECHO_IRQ_HANDLER(void)
{
    TIM_TypeDef *tim = BOARD_US_ECHO_TIM;
    uint32_t     captureCount;

    if ((tim->SR & TIM_SR_CC1IF) != 0U)
    {
        captureCount = tim->CCR1;                   /* CCR1 읽기 -> CC1IF 자동 클리어 */
        tim->SR      = ~(uint32_t)TIM_SR_CC1OF;     /* 오버캡처 플래그 클리어 */

        if (Bsp_Gpio_Get_Level(BSP_GPIO_PIN_US_ECHO) != 0U)
        {
            /* 상승 엣지 */
            if (bspIcapStepState[BSP_ICAP_CH_US_ECHO] == BSP_ICAP_STEP_WAIT_RISE)
            {
                bspIcapRiseCount[BSP_ICAP_CH_US_ECHO] = captureCount;
                bspIcapStepState[BSP_ICAP_CH_US_ECHO] = BSP_ICAP_STEP_WAIT_FALL;
            }
        }
        else
        {
            /* 하강 엣지 */
            if (bspIcapStepState[BSP_ICAP_CH_US_ECHO] == BSP_ICAP_STEP_WAIT_FALL)
            {
                bspIcapWidthUs[BSP_ICAP_CH_US_ECHO] =
                    (captureCount - bspIcapRiseCount[BSP_ICAP_CH_US_ECHO]) & BOARD_US_ECHO_TIM_MAX;
                bspIcapStepState[BSP_ICAP_CH_US_ECHO] = BSP_ICAP_STEP_DONE;
            }
        }
    }

    NVIC_ClearPendingIRQ(BOARD_US_ECHO_IRQN);
}
