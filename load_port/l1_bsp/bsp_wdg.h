/**
 * @file    bsp_wdg.h
 * @brief   [L1 BSP] 워치독
 * @details 사용 여부·타임아웃은 board.h의 BOARD_WDG_TIMEOUT_MS로 정한다.
 *          0이면 미사용(두 함수 모두 아무 동작 안 함). 현재 0 (IWDG 사용 여부 추후 결정).
 */
#ifndef BSP_WDG_H
#define BSP_WDG_H

void Bsp_Wdg_Init(void);
void Bsp_Wdg_Refresh(void);

#endif /* BSP_WDG_H */
