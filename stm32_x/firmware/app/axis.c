/* ============================================================================
 * axis.c — [X 보드] X축 명령 계층 (L4)
 *
 * L4인 이유: xmotion(L3) 위에 "Z가 위에 있을 때만 X가 움직인다" 인터록을 얹는다.
 * 허용 여부는 interlock_Get_Permit()이 remote 비트로 판정한다.
 * ============================================================================ */
#include "control.h"
static controlError_e axisError; /* 이 계층에서 낸 고장(INTERLOCK), 없으면 OK */
/* X 이동 시작. target 0 = A, 1 = B. 인터록이 허용하지 않으면 INTERLOCK. */
void axis_Set_Command(uint8_t target, uint8_t remote)
{
    axisError = CONTROL_ERROR_OK;
    if (!interlock_Get_Permit(CONTROL_CMD_X_MOVE, remote))
    {
        xmotion_Set_Stop();
        axisError = CONTROL_ERROR_INTERLOCK;
    }
    else
    {
        xmotion_Set_Target(target);
    }
}
/* 매 루프: 이동 중 인터록 허용이 사라지면 즉시 정지(INTERLOCK), 아니면 xmotion 진행. */
void axis_Set_Update(uint8_t remote)
{
    if ((xmotion_Get_State() == CONTROL_STATE_BUSY) && !interlock_Get_Permit(CONTROL_CMD_X_MOVE, remote))
    {
        xmotion_Set_Stop();
        axisError = CONTROL_ERROR_INTERLOCK;
    }
    else
    {
        xmotion_Set_Update();
    }
}
/* 정지하고 이 계층의 고장 기록을 지운다. */
void axis_Set_Stop(void)
{
    xmotion_Set_Stop();
    axisError = CONTROL_ERROR_OK;
}
/* 상태: 인터록 고장이 있으면 ERROR, 아니면 xmotion 상태. */
controlState_e axis_Get_State(void)
{
    return (axisError != CONTROL_ERROR_OK) ? CONTROL_STATE_ERROR : xmotion_Get_State();
}
/* 고장 코드: 인터록 고장 우선, 없으면 xmotion 고장. */
controlError_e axis_Get_Error(void)
{
    return (axisError != CONTROL_ERROR_OK) ? axisError : xmotion_Get_Error();
}
