/**
 * @file    lp_app.c
 * @brief   [L4 Application] Load Port 동작 시나리오
 * @details 주기 순서 (메인 루프에서 매번)
 *            1) Loadport_Run_Sensor     : 60ms 주기 초음파 측정·판정
 *            2) E84_Update_Input        : 1ms 주기 입력 샘플 + 디바운스
 *            3) 센서 판정 -> E84 포트 상태 전달 (E84_Set_Port)
 *            4) E84_Run_Fsm             : E84 Passive FSM
 *            5) E84 클램프 요청 -> 로드포트 클램프 반영 (E84_Take_Clamp_Request)
 *            6) System_Refresh_Watchdog : 워치독 갱신 (현재 미사용 설정)
 *          E84 서비스와 FOUP 감지 서비스는 서로를 모르고, 이 파일에서만 연결한다.
 */
#include "lp_app.h"
#include "e84.h"
#include "loadport.h"
#include "system.h"

static e84Port_e Lp_App_Get_Port(loadportStatus_e status);
static void    Lp_App_Set_Clamp(e84Clamp_e request);

/* 서비스 초기화 : E84 출력(HO_AVBL, ES ON) -> 센서 첫 측정 -> 워치독 */
void Lp_App_Init(void)
{
    E84_Init_Fsm();
    Loadport_Init_Sensor();
    System_Init_Watchdog();
}

void Lp_App_Run(void)
{
    Loadport_Run_Sensor();
    E84_Update_Input();

    E84_Set_Port(Lp_App_Get_Port(Loadport_Get_Status()), Loadport_Get_Seat(), Loadport_Get_Stable());
    E84_Run_Fsm();
    Lp_App_Set_Clamp(E84_Take_Clamp_Request());

    System_Refresh_Watchdog();
}

/* 센서 확정 상태 -> E84 포트 상태 */
static e84Port_e Lp_App_Get_Port(loadportStatus_e status)
{
    e84Port_e port;

    switch (status)
    {
        case LOADPORT_STATUS_EMPTY:   port = E84_PORT_EMPTY;    break;
        case LOADPORT_STATUS_PRESENT: port = E84_PORT_OCCUPIED; break;
        default:                      port = E84_PORT_UNKNOWN;  break;
    }

    return port;
}

/* E84 클램프 요청 -> 로드포트 클램프 (구동부 없음, 상태 플래그) */
static void Lp_App_Set_Clamp(e84Clamp_e request)
{
    if (request == E84_CLAMP_ON)
    {
        Loadport_Set_Clamp(true);
    }
    else if (request == E84_CLAMP_OFF)
    {
        Loadport_Set_Clamp(false);
    }
    else
    {
        /* 요청 없음 */
    }
}
