/**
 * @file    bsp_icap.h
 * @brief   [L1 BSP] 입력캡처 펄스 폭 측정
 * @details Arm 이후 첫 상승 엣지 ~ 다음 하강 엣지 사이 시간을 us 단위로 측정한다.
 *          어떤 타이머·채널·IRQ를 쓰는지는 board.h가 정하고,
 *          ISR(TIMx_IRQHandler)은 L1 내부(chip)에 있다. 상위 계층은 결과만 조회한다.
 */
#ifndef BSP_ICAP_H
#define BSP_ICAP_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    BSP_ICAP_CH_US_ECHO = 0,      /* HC-SR04 ECHO */
    BSP_ICAP_CH_COUNT
} bspIcapCh_e;

void Bsp_Icap_Init(void);
void Bsp_Icap_Set_Arm(bspIcapCh_e id);                        /* 측정 대기 시작 (이전 결과 폐기) */
void Bsp_Icap_Set_Disarm(bspIcapCh_e id);                     /* 측정 취소 (늦게 온 엣지 무시) */
bool Bsp_Icap_Read_Pulse(bspIcapCh_e id, uint32_t *pWidthUs);  /* true : 측정 완료, 결과는 1회 읽으면 소멸 */

#endif /* BSP_ICAP_H */
