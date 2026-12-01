/* ============================================================================
 * zlift.c — [보드1] Z축 상승/하강 (L3)
 *
 * L3인 이유: 자기 보드의 Z축 기능 하나. X 보드 상태(remote)와 PICK 순서는 모른다.
 * 리니어 액추에이터를 상단(PC0)/하단(PC1) 센서까지 움직인다.
 * 위치 제어는 없고 두 끝 위치만 다룬다. 완료는 센서 감지로만 판정한다.
 * (Z 백도어 빌드에서는 시간 또는 B1 버튼이 센서를 대신한다)
 * ============================================================================ */
#include "control.h"
static controlState_e zliftState;
static controlError_e zliftError;
static uint8_t zliftTarget;   /* 0 = 상단(상승), 1 = 하단(하강) */
static uint32_t zliftStarted; /* 이동 시작 시각 */
/* 고장: 모터 정지 후 고장 코드 기록. */
static void zlift_Set_Fault(controlError_e error)
{
    position_Set_Stop();
    linact_Set_Stop();
    zliftState = CONTROL_STATE_ERROR;
    zliftError = error;
}
/* 이동 시작. target 0 = 상승, 1 = 하강. 이미 목표 센서가 감지되면 즉시 완료. */
void zlift_Set_Target(uint8_t target)
{
    if (target > 1U)
    {
        zlift_Set_Fault(CONTROL_ERROR_COMMAND);
    }
    else if (sensor_Get_State(0U) && sensor_Get_State(1U))
    {
        zlift_Set_Fault(CONTROL_ERROR_SENSOR);
    }
    else
    {
        zliftTarget = target;
        zliftError = CONTROL_ERROR_OK;
        if (sensor_Get_State(target))
        {
            position_Set_Stop();
            linact_Set_Stop();
            zliftState = CONTROL_STATE_DONE;
        }
        else
        {
#if CONFIG_Z_TIMED != 0U
            /* Z 백도어: 끝에서 떠나므로 이전 가상 상단/하단 센서를 지운다 */
            sensor_Set_Virtual(0U, false);
            sensor_Set_Virtual(1U, false);
#endif
            zliftStarted = timer_Get_Tick_Ms();
            position_Set_Motion(target);
            linact_Set_Run(target != 0U);
            zliftState = CONTROL_STATE_BUSY;
        }
    }
}
/* 매 루프 판정 (위에서부터 우선):
 *   양 끝 센서 동시 → SENSOR / 목표 센서 감지 → 완료 / 15초 초과 → TIMEOUT
 *   1.5초 지나도 출발 센서가 계속 감지 → SENSOR (실제로 안 움직임) */
void zlift_Set_Update(void)
{
    uint32_t elapsed = (uint32_t)(timer_Get_Tick_Ms() - zliftStarted);
    if (zliftState == CONTROL_STATE_BUSY)
    {
#if CONFIG_Z_TIMED == 1U
        /* Z 백도어(시간 모드): 구동 시간이 다 되면 끝 센서가 감지된 것으로 간주 */
        if (elapsed >= ((zliftTarget == 0U) ? CONFIG_Z_UP_MS : CONFIG_Z_DOWN_MS))
        {
            sensor_Set_Virtual(zliftTarget, true);
        }
#endif
        if (sensor_Get_State(0U) && sensor_Get_State(1U))
        {
            zlift_Set_Fault(CONTROL_ERROR_SENSOR);
        }
        else if (sensor_Get_State(zliftTarget))
        {
            position_Set_Stop();
            linact_Set_Stop();
            zliftState = CONTROL_STATE_DONE;
        }
        else if (elapsed >= CONFIG_MOVE_TIMEOUT_MS)
        {
            zlift_Set_Fault(CONTROL_ERROR_TIMEOUT);
        }
        else if ((elapsed >= CONFIG_RELEASE_TIMEOUT_MS) &&
                 sensor_Get_State((uint8_t)(1U - zliftTarget)))
        {
            zlift_Set_Fault(CONTROL_ERROR_SENSOR);
        }
        else
        {
        }
    }
}
/* 정지 (모터 출력 off). */
void zlift_Set_Stop(void)
{
    position_Set_Stop();
    linact_Set_Stop();
    zliftState = CONTROL_STATE_STOPPED;
}
/* Z 이동 상태. */
controlState_e zlift_Get_State(void)
{
    return zliftState;
}
/* 마지막 고장 코드. */
controlError_e zlift_Get_Error(void)
{
    return zliftError;
}
/* Z 백도어 버튼: 이동 중이면 도착한 것으로 처리 (바로 다음 zlift_Set_Update에서 완료). */
void zlift_Set_Confirm(void)
{
    if (zliftState == CONTROL_STATE_BUSY) { sensor_Set_Virtual(zliftTarget, true); }
}
