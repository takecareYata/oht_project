/**
 * @file    system.c
 * @brief   [L3 Service] Fault 관리 및 Watchdog
 * @details - Fault : 최초 원인 1개를 래치(latch)
 *          - Fault 해제 : e84.c FAULT 상태에서 입력 전체 OFF 1초 유지 시 호출 (Jetson RECOVER)
 *          - Watchdog : 실제 IWDG 제어는 L1(bsp_wdg.c), 사용 여부는 board.h의
 *                       BOARD_WDG_TIMEOUT_MS로 결정 (현재 0 = 미사용, 추후 결정)
 */
#include "system.h"
#include "bsp_wdg.h"

static systemErr_e systemFaultCode = SYSTEM_ERR_NONE;

/* 워치독 초기화 (미사용 설정이면 아무 동작 안 함) */
void System_Init_Watchdog(void)
{
    Bsp_Wdg_Init();
}

/* 워치독 갱신 : 메인 루프에서 매 주기 호출 */
void System_Refresh_Watchdog(void)
{
    Bsp_Wdg_Refresh();
}

/* Fault 래치 : 이미 Fault 상태면 최초 원인 유지 */
void System_Set_Fault(systemErr_e errorCode)
{
    if (systemFaultCode == SYSTEM_ERR_NONE)
    {
        systemFaultCode = errorCode;
    }
}

systemErr_e System_Get_Fault(void)
{
    return systemFaultCode;
}

/* Fault 해제 : e84.c 복구 요청 처리에서 호출 (MCU 리셋으로도 해제됨) */
void System_Clear_Fault(void)
{
    systemFaultCode = SYSTEM_ERR_NONE;
}
