/* ============================================================================
 * status.c — 상태 보고 값 (L3)
 *
 * L3인 이유: 상태 보고라는 기능 하나. 값을 보관만 하고 무엇을 언제 바꿀지는 controller가 정한다.
 * state, fault, stage, op_seq, heartbeat와 상태 LED를 관리한다.
 * heartbeat는 메인 루프가 돌고 있다는 증거 (NOP 횟수와 무관하게 100 ms마다 +1).
 * ============================================================================ */
#include "control.h"
static controlState_e statusState = CONTROL_STATE_STOPPED; /* 응답 state */
static controlError_e statusError = CONTROL_ERROR_STOP; /* 응답 fault */
static uint16_t statusSeq, statusHeartbeat; /* op_seq(마지막 수락 작업 seq), heartbeat */
static uint32_t statusLastHeartbeat;
static uint8_t statusStage = 15U; /* 응답 stage (15 = BOOT, ARM 전) */
/* 부팅 시: UNKNOWN, fault 0, stage 15(BOOT). */
void status_Init_State(void)
{
    statusState = CONTROL_STATE_STOPPED;
    statusError = CONTROL_ERROR_OK;
    statusSeq = 0U;
    statusStage = 15U;
    statusHeartbeat = 0U;
    statusLastHeartbeat = timer_Get_Tick_Ms();
}
/* stage: 0 NONE, 1 X→A, 2 X→B, 3 Z→상단, 4~7 PICK, 8~10 PLACE, 15 BOOT */
void status_Set_Stage(uint8_t stage) { statusStage = stage; }
uint8_t status_Get_Stage(void) { return statusStage; }
uint16_t status_Get_Heartbeat(void) { return statusHeartbeat; }
/* op_seq: 수락한 동작 명령의 seq (ARM/STOP/NOP에는 유지). */
void status_Set_Sequence(uint16_t seq)
{
    statusSeq = seq;
}
uint16_t status_Get_Sequence(void)
{
    return statusSeq;
}
/* 전체 상태와 고장 코드 설정. */
void status_Set_State(controlState_e state, controlError_e error)
{
    statusState = state;
    statusError = error;
}
controlState_e status_Get_State(void)
{
    return statusState;
}
controlError_e status_Get_Error(void)
{
    return statusError;
}
/* 매 루프: 100 ms마다 heartbeat 증가, LED 깜빡임. */
void status_Set_Update(void)
{
    uint32_t now = timer_Get_Tick_Ms();
    if ((uint32_t)(now - statusLastHeartbeat) >= 100U)
    {
        statusHeartbeat++;
        statusLastHeartbeat = now;
    }
#if ((CONFIG_BOARD_ID == 1) && (CONFIG_Z_TIMED != 0U)) || \
    ((CONFIG_BOARD_ID == 2) && (CONFIG_X_STATION_STEPS != 0U))
    bsp_Set_Led(((now / 100U) & 1U) != 0U); /* 빠른 깜빡임(100 ms) = 백도어 빌드 */
#else
    bsp_Set_Led(((now / 250U) & 1U) != 0U);
#endif
}
