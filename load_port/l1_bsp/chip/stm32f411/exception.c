/**
 * @file    exception.c
 * @brief   [L1 BSP / Chip] 미사용 예외/인터럽트 기본 처리 (1601.DMA_EX 프레임워크 기반)
 * @details crt0.s의 벡터 테이블에서 구현되지 않은 핸들러는 모두 여기로 온다.
 *          UART를 사용하지 않으므로 printf 출력 없이 정지한다.
 *          디버거로 아래 exceptionActiveVector(= SCB->ICSR 하위 9비트)을 보면 예외 번호 확인 가능
 *          (16 이상이면 외부 인터럽트, IRQ 번호 = 값 - 16)
 *          사용 중인 핸들러 : SysTick_Handler (bsp_tick.c), TIM4_IRQHandler (bsp_icap.c)
 */
#include "chip.h"

#define EXCEPTION_ICSR_VECT_MASK    (0x1FFUL)

volatile uint32_t exceptionActiveVector = 0U;

/* crt0.s에서 지정한 이름이라 명명규칙 예외 */
void _Invalid_ISR(void)
{
    exceptionActiveVector = SCB->ICSR & EXCEPTION_ICSR_VECT_MASK;

    for (;;)
    {
    }
}
