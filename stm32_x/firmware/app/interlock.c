/* ============================================================================
 * interlock.c — 보드 간 인터록: remote 해석 + relay 생성 (L4)
 *
 * L4인 이유: 상대 보드 상태 비트(remote / relay)의 의미를 아는 유일한 곳.
 *   - remote 해석: [보드1] X가 움직이는 중이거나 정거장에 없으면 Z를 내리지 않는다.
 *     동작 중에도 pick.c가 매 루프 다시 확인한다.
 *   - relay 생성: 내 보드 상태를 상대 보드가 쓸 비트로 만든다 (comm.c는 싣기만 함).
 * ============================================================================ */
#include "control.h"
/* 응답 relay 비트 (응답 byte9 bit0~2). Jetson이 이 값을 상대 보드 요청의 remote로 넘긴다.
 *   Z 보드: bit0 = Z 상단 & 정지
 *   X 보드: bit1 = 정지, bit2 = 끝 센서(정거장) 위 */
uint8_t interlock_Get_Relay(void)
{
    uint8_t relay = 0U;
    bool valid = sensor_Get_Ready() && !(sensor_Get_State(0U) && sensor_Get_State(1U));
#if CONFIG_BOARD_ID == 1
    if (valid && sensor_Get_State(0U) && (status_Get_State() != CONTROL_STATE_BUSY))
    { relay = CONTROL_REMOTE_Z_UP; }
#else
    if (status_Get_State() != CONTROL_STATE_BUSY) { relay = CONTROL_REMOTE_X_STOPPED; }
    if (valid && (sensor_Get_State(0U) || sensor_Get_State(1U)))
    { relay |= CONTROL_REMOTE_X_STATION; }
#if CONFIG_X_STATION_STEPS != 0U
    /* X 정거장 백도어: 센서 없이 스텝 위치(A/B 정확히 도착)로 정거장 비트를 켠다 */
    if ((status_Get_State() != CONTROL_STATE_BUSY) && xmotion_Get_Station())
    { relay |= CONTROL_REMOTE_X_STATION; }
#endif
#endif
    return relay;
}
#if CONFIG_BOARD_ID == 1
/* [보드1] command를 지금 실행해도 되는가. remote = Jetson이 전달한 X 보드 상태 비트.
 *   Z_UP          : X 정지(bit1)
 *   Z_DOWN / PICK / PLACE : X 정지(bit1) + 정거장 도착(bit2)
 *   OPEN / CLOSE  : 위 조건 + Z 하단 센서 감지 */
bool interlock_Get_Permit(uint8_t command, uint8_t remote)
{
    bool stationary = (remote & (CONTROL_REMOTE_X_STOPPED | CONTROL_REMOTE_X_STATION)) ==
                      (CONTROL_REMOTE_X_STOPPED | CONTROL_REMOTE_X_STATION);
    bool permit = false;
    if (command == CONTROL_CMD_Z_UP)
    {
        permit = (remote & CONTROL_REMOTE_X_STOPPED) != 0U;
    }
    else if ((command == CONTROL_CMD_Z_DOWN) || (command == CONTROL_CMD_PICK) ||
             (command == CONTROL_CMD_PLACE))
    {
        permit = stationary;
    }
    else if ((command == CONTROL_CMD_OPEN) || (command == CONTROL_CMD_CLOSE))
    {
        permit = stationary && sensor_Get_State(1U);
    }
    else
    {
    }
    return permit;
}
#else
/* [보드2] X 이동(X_MOVE / RECOVER)은 Z가 상단에 있을 때(remote bit0)만 허용. */
bool interlock_Get_Permit(uint8_t command, uint8_t remote)
{
    return ((command == CONTROL_CMD_X_MOVE) || (command == CONTROL_CMD_RECOVER)) &&
           ((remote & CONTROL_REMOTE_Z_UP) != 0U);
}
#endif
