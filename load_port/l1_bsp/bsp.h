/**
 * @file    bsp.h
 * @brief   [L1 BSP] 보드 기동 진입점
 * @details L1 인터페이스 헤더(l1_bsp 폴더의 bsp_xxx.h)는 MCU·보드와 무관하다.
 *          레지스터 타입(GPIO_TypeDef 등)이나 핀 번호를 노출하지 않는다.
 *          구현은 l1_bsp/chip/<MCU>/, 보드 배선 정보는 l1_bsp/board/<보드>/에 있다.
 */
#ifndef BSP_H
#define BSP_H

/* FPU 허용 -> 시스템 클럭 -> 1ms tick -> GPIO(보드 핀 테이블) -> 입력캡처
 * (워치독은 System_Init_Watchdog()에서 시작) */
void Bsp_Init(void);

#endif /* BSP_H */
