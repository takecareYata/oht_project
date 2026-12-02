/* ============================================================================
 * gripper.c — [보드1] 집게 동작 (L3)
 *
 * L3인 이유: 자기 보드의 집게 기능 하나. 상대 보드 상태(remote)와 PICK 순서는 모른다.
 * 28BYJ-48 스텝모터로 열고 닫는다. 양쪽 KW-10R의 NO/NC 조합으로 접촉을 확인한다.
 *   닫기: 두 스위치가 모두 눌릴 때까지 스텝 → 파지 완료
 *   열기: 스텝 0(전원 인가 시 열림 위치)까지 복귀 → 두 스위치 모두 해제 확인
 * 파지가 확인되면 코일 전류를 유지해, 이송 중에도 닫힘 토크를 유지한다.
 * 열림 완료·정지·오류에서는 코일 전류를 끈다.
 * ============================================================================ */
#include "control.h"
/* 상태 변수 */
static controlState_e gripperState;
static controlError_e gripperError;
static bool gripperClose;      /* 진행 중 방향: true = 닫기 */
static bool gripperHolding;    /* 접촉 확인된 파지 상태 */
static bool gripperOpened;     /* 열기 완료 확인됨 (닫기 전 필수 조건) */
static bool gripperContacted;  /* 닫기 중 양쪽 접촉을 처음 확인함 */
static uint32_t gripperPostContactSteps; /* 접촉 뒤 추가 닫기 완료 스텝 수 */
static uint32_t gripperStarted; /* 동작 시작 시각 (시간 초과 판정) */
static uint32_t gripperLast;    /* 마지막 스텝 시각 */
/* 동작 종료 공통: 파지 완료만 코일을 유지하고, 나머지는 코일을 끈 뒤 결과 상태를 기록한다. */
static void gripper_Set_Result(controlState_e state, controlError_e error)
{
    if (!((state == CONTROL_STATE_DONE) && gripperHolding))
    {
        gripstep_Set_Release();
    }
    gripperState = state;
    if (error != CONTROL_ERROR_OK) { gripperError = error; }
}
/* 동작 시작. close = true면 닫기, false면 열기.
 * 닫기는 "열기 완료 확인" + "스위치 해제" 상태에서만 시작한다. 아니면 GRIP 고장. */
void gripper_Set_Target(bool close)
{
    gripperError = CONTROL_ERROR_OK;
    if (close && (!gripperOpened || !sensor_Get_Grip_Released()))
    {
        gripper_Set_Result(CONTROL_STATE_ERROR, CONTROL_ERROR_GRIP);
    }
    else
    {
        gripperClose = close;
        gripperStarted = timer_Get_Tick_Ms();
        gripperLast = gripperStarted;
        gripperState = CONTROL_STATE_BUSY;
        gripperHolding = false;
        gripperOpened = false;
        gripperContacted = false;
        gripperPostContactSteps = 0U;
#if CONFIG_Z_TIMED != 0U
        if (!close) { sensor_Set_Virtual(2U, false); } /* 백도어: 가상 접촉 해제 */
#endif
    }
}
/* 매 루프: CONFIG_GRIP_STEP_MS마다 최대 1스텝 (밀린 스텝을 몰아서 밟지 않음).
 * 닫기: 접촉 스위치 감지 → 추가 20스텝 → 파지 완료 / 최대 스텝 또는 시간 초과 → GRIP 고장
 * 열기: 스텝 0 도달 → 스위치가 풀려 있으면 완료, 눌려 있으면 GRIP 고장 */
void gripper_Set_Update(void)
{
    uint32_t now = timer_Get_Tick_Ms();
    uint32_t elapsed = (uint32_t)(now - gripperStarted);
    bool step_due = (uint32_t)(now - gripperLast) >= CONFIG_GRIP_STEP_MS;
    /* 파지 중 스위치가 풀림 = 물건을 놓침 → GRIP 고장 */
    if (gripperHolding && !sensor_Get_State(2U))
    {
        gripperHolding = false;
        gripper_Set_Result(CONTROL_STATE_ERROR, CONTROL_ERROR_GRIP);
    }
    if (gripperState == CONTROL_STATE_BUSY)
    {
        if (gripperClose)
        {
#if CONFIG_Z_TIMED == 1U
            /* Z 백도어(시간 모드): 정해진 스텝 수에 도달하면 접촉한 것으로 간주 */
            if (gripstep_Get_Position() >= (int32_t)CONFIG_GRIP_CLOSE_STEPS)
            {
                sensor_Set_Virtual(2U, true);
            }
#endif
            if (!gripperContacted && sensor_Get_State(2U))
            {
                gripperContacted = true;
            }
            if (gripperContacted)
            {
                if (!sensor_Get_State(2U) ||
                    (gripstep_Get_Position() >= (int32_t)CONFIG_GRIP_CLOSE_MAX_STEPS))
                {
                    gripper_Set_Result(CONTROL_STATE_ERROR, CONTROL_ERROR_GRIP);
                }
                else if (gripperPostContactSteps >= CONFIG_GRIP_CONTACT_EXTRA_STEPS)
                {
                    gripperHolding = true;
                    gripper_Set_Result(CONTROL_STATE_DONE, CONTROL_ERROR_OK);
                }
                else if (step_due)
                {
                    gripperLast = now;
                    gripstep_Set_Step(true);
                    gripperPostContactSteps++;
                }
                else
                {
                }
            }
#if CONFIG_Z_TIMED == 2U
            /* Z 백도어(버튼 모드): CLOSE_STEPS까지만 닫고 그 자리에서 B1을 기다린다.
             * 대기 제한은 CONFIG_MOVE_TIMEOUT_MS (넘으면 GRIP 고장). */
            else if (!gripperContacted && (elapsed >= CONFIG_MOVE_TIMEOUT_MS))
            {
                gripper_Set_Result(CONTROL_STATE_ERROR, CONTROL_ERROR_GRIP);
            }
            else if (!gripperContacted &&
                     (gripstep_Get_Position() >= (int32_t)CONFIG_GRIP_CLOSE_STEPS))
            {
            }
#else
            else if (!gripperContacted && ((elapsed >= CONFIG_GRIP_TIMEOUT_MS) ||
                     (gripstep_Get_Position() >= (int32_t)CONFIG_GRIP_CLOSE_MAX_STEPS))
                    )
            {
                gripper_Set_Result(CONTROL_STATE_ERROR, CONTROL_ERROR_GRIP);
            }
#endif
            else if (!gripperContacted && step_due)
            {
                gripperLast = now;
                gripstep_Set_Step(true);
            }
            else
            {
            }
        }
        else if (gripstep_Get_Position() <= 0)
        {
            if (!sensor_Get_Grip_Released())
            {
                gripper_Set_Result(CONTROL_STATE_ERROR, CONTROL_ERROR_GRIP);
            }
            else
            {
                gripperOpened = true;
                gripper_Set_Result(CONTROL_STATE_DONE, CONTROL_ERROR_OK);
            }
        }
        else if (elapsed >= CONFIG_GRIP_TIMEOUT_MS)
        {
            gripper_Set_Result(CONTROL_STATE_ERROR, CONTROL_ERROR_GRIP);
        }
        else if (step_due)
        {
            gripperLast = now;
            gripstep_Set_Step(false);
        }
        else
        {
        }
    }
}
/* 정지: 코일 off. 스텝 위치와 파지 여부는 유지한다. */
void gripper_Set_Stop(void)
{
    gripstep_Set_Release();
    gripperState = CONTROL_STATE_STOPPED;
    gripperOpened = false; /* 다음 닫기 전에 다시 열어야 함 */
}
/* 집게 동작 상태. */
controlState_e gripper_Get_State(void)
{
    return gripperState;
}
/* 마지막 고장 코드. */
controlError_e gripper_Get_Error(void)
{
    return gripperError;
}
/* 파지 중인가 (PLACE 시작 조건). */
bool gripper_Get_Holding(void)
{
    return gripperHolding;
}
/* Z 백도어 버튼: 닫는 중이면 접촉한 것으로 처리. 열기는 스스로 끝나므로 무시. */
void gripper_Set_Confirm(void)
{
    if ((gripperState == CONTROL_STATE_BUSY) && gripperClose) { sensor_Set_Virtual(2U, true); }
}
