/**
 * @file    bsp_tick.h
 * @brief   [L1 BSP] 시간 기준
 * @details Bsp_Tick_Get_Ms()  : 모든 타임아웃·주기 판단의 기준 (1ms, 약 49.7일 주기로 0 복귀)
 *          Bsp_Tick_Delay_Us() : 수 us 단위 짧은 펄스 전용 블로킹 대기 (HC-SR04 TRIG 10us)
 *          ms 단위 블로킹 대기는 제공하지 않는다. (슈퍼루프가 막히면 E84 타임아웃 판정이 밀림)
 */
#ifndef BSP_TICK_H
#define BSP_TICK_H

#include <stdint.h>

void     Bsp_Tick_Init(void);
uint32_t Bsp_Tick_Get_Ms(void);
void     Bsp_Tick_Delay_Us(uint32_t delayUs);

#endif /* BSP_TICK_H */
