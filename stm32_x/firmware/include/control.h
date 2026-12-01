/* ============================================================================
 * control.h — 전체 공통 헤더
 *
 * 모든 모듈의 공개 함수 선언과 상태·고장·명령 코드를 한곳에 모았다.
 * 함수 이름 규칙: 모듈_Get_무엇() = 읽기, 모듈_Set_무엇() = 동작/쓰기, 모듈_Init_무엇() = 초기화.
 *
 * 계층은 "무엇을 알고 무엇을 모르는가"로 정한다. 호출은 위에서 아래로만 한다.
 * 각 파일 머리에 그 계층인 이유를 적는다. 자세한 그림·의존표는 README "계층과 파일".
 *
 *   실행        main.c -> controller.c   (메인 루프: 모든 계층 Init/Update 호출 허용)
 *   ==========================================================================
 *   L4 app      interlock  pick[Z]  axis[X]
 *               안다: remote/relay 비트 의미, 기능 조합, 시퀀스, 명령 접수
 *   --------------------------------------------------------------------------
 *   L3 service  zlift[Z] gripper[Z] xmotion[X]  |  comm  status  position
 *               안다: 자기 보드 안의 기능 하나    모른다: 상대 보드 상태, 시퀀스
 *   --------------------------------------------------------------------------
 *   L2 driver   linact[Z] gripstep[Z] stepper[X]  |  sensor  timer
 *               안다: 부품 하나의 동작            모른다: 어느 축·용도인지
 *   --------------------------------------------------------------------------
 *   L1 bsp      bsp  spislave
 *               안다: 레지스터, 핀, 인터럽트      모른다: 프레임 내용, 모터 동작 규칙
 *   ==========================================================================
 *   콜백(아래 -> 위 알림): bsp TIM1 ISR ..> stepper_Set_Tick()
 *                          comm 새 명령  ..> controller_Get_Receipt()
 * ============================================================================ */
#ifndef CONTROL_H
#define CONTROL_H
#include <stdbool.h>
#include <stdint.h>
#include "config.h"
/* 동작 상태. 값이 그대로 응답 state 바이트가 된다 (괄호 = 프로토콜 이름). */
typedef enum
{
    CONTROL_STATE_STOPPED = 0, /* UNKNOWN : 정지 / ARM 전 */
    CONTROL_STATE_IDLE = 1,    /* IDLE    : ARM 완료, 대기 */
    CONTROL_STATE_BUSY = 2,    /* MOVING  : 동작 중 */
    CONTROL_STATE_DONE = 3,    /* COMPLETE: 완료 (다음 명령까지 유지) */
    CONTROL_STATE_ERROR = 4    /* FAULT   : 고장 */
} controlState_e;
/* state·fault 값은 Jetson과의 규약 값이다 (jetson_STM32_v5_24바이트_제안.md, tools/protocol.py).
 * 값을 바꾸면 빌드가 실패한다. 새 값은 끝에 새 번호로 추가하고 Jetson 쪽도 같이 고친다. */
_Static_assert((CONTROL_STATE_STOPPED == 0) && (CONTROL_STATE_IDLE == 1) && (CONTROL_STATE_BUSY == 2) &&
                   (CONTROL_STATE_DONE == 3) && (CONTROL_STATE_ERROR == 4),
               "controlState_e is a protocol value (response byte 3): do not renumber");
/* 고장·접수 결과 코드. 응답 fault / receipt 바이트 값. 7~9는 receipt에만 나온다.
 *
 * ── 에러 처리 지도 (코드는 각 모듈에 있고, 여기는 찾아가는 안내) ──────────────
 * 처리 원칙
 *   - 고장을 낸 모듈이 "자기 출력"을 먼저 끈다 (계층 규칙상 남의 모터는 못 끈다).
 *   - 위 계층은 *_Get_State() == ERROR를 보고 *_Get_Error()로 코드를 읽어 올린다.
 *   - controller_Set_Stop()이 전체 정지 + ARM 해제. 이미 FAULT면 최초 코드를 유지한다.
 *   - 고장 해제는 ARM 성공뿐. 정지 후 이전 명령을 자동 재개하지 않는다.
 *
 * 흐름 (아래 → 위)
 *   L3 xmotion_Set_Fault()    stepper 정지      SENSOR TIMEOUT COMMAND
 *      zlift_Set_Fault()      linact 정지       SENSOR TIMEOUT COMMAND
 *      gripper_Set_Result()   코일 off          GRIP
 *      comm_Set_Update()      (접수 거부만)     COMMAND SEQUENCE  → receipt
 *          │ *_Get_Error()
 *   L4 axis_Set_Command/Update()  xmotion 정지  INTERLOCK, xmotion 고장 전달
 *      pick_Set_Fault()       zlift+집게 정지   INTERLOCK GRIP COMMAND, zlift/gripper 고장 전달
 *      controller_Get_Receipt()  (접수 판정)    BUSY COMMAND SENSOR LINK STOP INTERLOCK GRIP → receipt
 *          │ pick/axis_Get_Error()
 *   L4 controller_Set_Update() ② 안전 검사      TRANSPORT LINK SENSOR STOP (우선순위 순)
 *      controller_Set_Update() ④ 하위 고장      → controller_Set_Stop(error)
 *          │
 *   L3 status_Set_State()     응답 fault 바이트 → Jetson
 *
 * 코드별 발생 위치
 *   STOP       controller (STOP 명령, ARM 전 명령 receipt)
 *   LINK       controller (ARM 중 500 ms 무통신, ARM receipt)
 *   SENSOR     xmotion·zlift (양 끝 동시 / 출발 센서 1.5 s 안 풀림 / 탐색 거리 초과[X])
 *              controller (양 끝 동시 감지, 센서 준비 전 ARM)
 *   TIMEOUT    xmotion (30 s), zlift (15 s)
 *   INTERLOCK  axis·pick (시작·진행 중 remote 조건 상실), controller receipt
 *   GRIP       gripper (닫기 전 미열림 / 접촉 없음 / 열기 후 스위치 눌림 / 파지 상실 / 시간 초과)
 *              pick·controller (PLACE인데 파지 없음)
 *   BUSY, COMMAND, SEQUENCE   comm·controller receipt (실행 안 함, 상태 변화 없음)
 *   TRANSPORT  spislave (길이·오버런·DMA 오류, 이전 프레임 미수거) → comm → controller
 * 범위 밖: HardFault 등 CPU 예외는 startup/system.c(출력 차단 후 리셋),
 *          메인 루프 정지는 IWDG 워치독 리셋(1 s). 둘 다 fault 코드 없이 재부팅(stage 15).
 *          직전 리셋 원인은 bsp.c stBspDiag.reset_cause에 남는다 (ST-Link로 읽음, 응답에는 없음).
 * 응답 없이 버려지는 요청 프레임(CRC·헤더·예약 바이트 오류)은 comm.c stCommDiag에 집계된다.
 * ─────────────────────────────────────────────────────────────────────────── */
typedef enum
{
    CONTROL_ERROR_OK = 0,         /* 정상 */
    CONTROL_ERROR_STOP = 1,       /* STOP 명령으로 정지 / ARM 안 됨 */
    CONTROL_ERROR_LINK = 2,       /* 통신 끊김 (500 ms) */
    CONTROL_ERROR_SENSOR = 3,     /* 센서 모순·출발 센서 안 풀림·센서 준비 안 됨 */
    CONTROL_ERROR_TIMEOUT = 4,    /* 이동 시간 초과 */
    CONTROL_ERROR_INTERLOCK = 5,  /* 상대 축 조건 불만족 */
    CONTROL_ERROR_GRIP = 6,       /* 집게: 접촉 없음·파지 상실·열림 확인 실패 */
    CONTROL_ERROR_BUSY = 7,       /* [접수 거부] 동작 중 */
    CONTROL_ERROR_COMMAND = 8,    /* [접수 거부] 잘못된 cmd/arg/target */
    CONTROL_ERROR_SEQUENCE = 9,   /* [접수 거부] seq 오류 */
    CONTROL_ERROR_TRANSPORT = 10  /* SPI 전송 오류 */
} controlError_e;
_Static_assert((CONTROL_ERROR_OK == 0) && (CONTROL_ERROR_STOP == 1) && (CONTROL_ERROR_LINK == 2) &&
                   (CONTROL_ERROR_SENSOR == 3) && (CONTROL_ERROR_TIMEOUT == 4) &&
                   (CONTROL_ERROR_INTERLOCK == 5) && (CONTROL_ERROR_GRIP == 6) &&
                   (CONTROL_ERROR_BUSY == 7) && (CONTROL_ERROR_COMMAND == 8) &&
                   (CONTROL_ERROR_SEQUENCE == 9) && (CONTROL_ERROR_TRANSPORT == 10),
               "controlError_e is a protocol value (response bytes 6, 7): do not renumber");
/* remote / relay 비트: 상대 보드 상태. Jetson이 한 보드의 relay를 다른 보드의 remote로 넘긴다. */
enum
{
    CONTROL_REMOTE_Z_UP = 1,      /* bit0: Z가 상단에 있고 정지 (X 이동 조건) */
    CONTROL_REMOTE_X_STOPPED = 2, /* bit1: X 정지 (Z 상승 조건) */
    CONTROL_REMOTE_X_STATION = 4  /* bit2: X가 끝 센서(정거장) 위 (Z 하강 조건) */
};
/* 명령 코드 (요청 cmd 바이트) */
enum
{
    CONTROL_CMD_POLL = 0,     /* NOP: 상태 조회만 */
    CONTROL_CMD_ARM = 1,      /* 동작 허용, 고장 해제 */
    CONTROL_CMD_STOP = 2,     /* 즉시 정지, ARM 해제 */
    CONTROL_CMD_RECOVER = 3,  /* Z: 상단으로 / X: A로 */
    CONTROL_CMD_X_MOVE = 16,  /* X: arg 0 = A, 1 = B */
    CONTROL_CMD_Z_UP = 32,    /* 이하 32~35는 내부 전용 (SPI로는 거부) */
    CONTROL_CMD_Z_DOWN = 33,
    CONTROL_CMD_OPEN = 34,
    CONTROL_CMD_CLOSE = 35,
    CONTROL_CMD_PICK = 36,    /* Z: 하강 → 열기 → 닫기 → 상승 */
    CONTROL_CMD_PLACE = 37    /* Z: 하강 → 열기 → 상승 */
};
/* 접수된 명령 (comm.c → controller.c) */
typedef struct controlCommand_s
{
    uint16_t seq;
    uint8_t cmd;
    uint8_t arg;
    uint8_t remote;
} controlCommand_s;
/* 새 명령의 접수 판정 함수 (L4 controller가 comm_Init_Link로 등록, comm이 호출) */
typedef controlError_e (*controlReceiptFn_t)(uint8_t cmd, uint8_t arg);

/* ==========================================================================
 * L1 bsp — 레지스터·핀·인터럽트. 위 계층을 부르지 않는다 (알림은 콜백).
 * ========================================================================== */
/* ---- L1 bsp.c — 하드웨어 직접 제어 ---- */
void bsp_Init_Board(void);
uint8_t bsp_Get_Sensors(void);
bool bsp_Get_Button(void);
void bsp_Set_X_Direction(bool forward);
void bsp_Set_X_Enable(bool enabled);
void bsp_Set_Z_Output(bool down, bool run);
void bsp_Set_Grip_Phase(uint8_t coils);
void bsp_Set_Step_Timer(uint16_t hz);
void bsp_Set_Step_Timer_Stop(void);
void bsp_Set_Led(bool on);
void bsp_Set_Watchdog(void);
void bsp_Set_Step_Callback(void (*callback)(void)); /* TIM1 펄스 완료 시 부를 함수 등록 */

/* ---- L1 spislave.c — SPI2 슬레이브 + DMA (프레임 내용은 모름) ---- */
#define CONTROL_FRAME_SIZE 24U
void spislave_Init_Driver(void);
bool spislave_Get_Frame(uint8_t *frame);
void spislave_Set_Response(const uint8_t *frame);
bool spislave_Get_Error(void);

/* ==========================================================================
 * L2 driver — 부품 하나. L1만 부른다.
 * ========================================================================== */
/* ---- L2 timer.c — ms 시간 기준 ---- */
uint32_t timer_Get_Tick_Ms(void);

/* ---- L2 sensor.c — 센서 디바운스, 가상 센서, B1 버튼 ---- */
void sensor_Init_State(void);
void sensor_Set_Update(void);
bool sensor_Get_State(uint8_t index);
bool sensor_Get_Ready(void);
uint8_t sensor_Get_Bits(void);
void sensor_Set_Virtual(uint8_t index, bool active);
bool sensor_Get_Button_Event(void);
bool sensor_Get_Grip_Fault(void);
bool sensor_Get_Grip_Released(void);

/* ---- L2 stepper.c — [보드2] X TB6600 STEP/DIR ---- */
void stepper_Init_Driver(void);
void stepper_Set_Run(bool forward);
void stepper_Set_Goal(int32_t goal);
bool stepper_Get_Running(void);
int32_t stepper_Get_Position(void);
void stepper_Set_Position(int32_t position);
uint32_t stepper_Get_Remaining(void);
void stepper_Set_Stop(void);
void stepper_Set_Disable(void);
void stepper_Set_Rate(uint16_t hz);
void stepper_Set_Tick(void);

/* ---- L2 linact.c — [보드1] Z L298N 온/오프 ---- */
void linact_Set_Run(bool down);
void linact_Set_Stop(void);

/* ---- L2 gripstep.c — [보드1] 집게 하프스텝 ---- */
void gripstep_Init_Driver(void);
void gripstep_Set_Step(bool close);
void gripstep_Set_Release(void);
int32_t gripstep_Get_Position(void);

/* ==========================================================================
 * L3 service — 자기 보드 안의 기능 하나. L2·L1과 같은 계층의 값 읽기만.
 * ========================================================================== */
/* ---- L3 xmotion.c — [보드2] X 이동·가감속·원점 ---- */
void xmotion_Init_State(void);
bool xmotion_Get_Referenced(void);
bool xmotion_Get_Station(void);
void xmotion_Set_Target(uint8_t target);
void xmotion_Set_Update(void);
void xmotion_Set_Stop(void);
controlState_e xmotion_Get_State(void);
controlError_e xmotion_Get_Error(void);

/* ---- L3 zlift.c — [보드1] Z 상승/하강 ---- */
void zlift_Set_Target(uint8_t target);
void zlift_Set_Update(void);
void zlift_Set_Stop(void);
controlState_e zlift_Get_State(void);
controlError_e zlift_Get_Error(void);
void zlift_Set_Confirm(void);

/* ---- L3 gripper.c — [보드1] 집게 열기/닫기 ---- */
void gripper_Set_Target(bool close);
void gripper_Set_Update(void);
void gripper_Set_Stop(void);
controlState_e gripper_Get_State(void);
controlError_e gripper_Get_Error(void);
bool gripper_Get_Holding(void);
void gripper_Set_Confirm(void);

/* ---- L3 status.c — state/fault/stage/op_seq/heartbeat ---- */
void status_Set_State(controlState_e state, controlError_e error);
controlState_e status_Get_State(void);
controlError_e status_Get_Error(void);
void status_Set_Update(void);
void status_Set_Sequence(uint16_t seq);
uint16_t status_Get_Sequence(void);
void status_Init_State(void);
void status_Set_Stage(uint8_t stage);
uint8_t status_Get_Stage(void);
uint16_t status_Get_Heartbeat(void);

/* ---- L3 comm.c — SPI 프로토콜 v2 (24바이트 프레임) ---- */
#define CONTROL_PROTOCOL_VERSION 2U
uint16_t comm_Get_Crc(const uint8_t *data, uint32_t size);
void comm_Init_Link(controlReceiptFn_t receipt);
void comm_Set_Update(void);
bool comm_Get_Command(controlCommand_s *p_stCommand);
bool comm_Get_Link(void);
uint8_t comm_Get_Remote(void);
bool comm_Get_Transport_Error(void);
void comm_Set_Response(uint8_t relay);
void comm_Set_Receipt(controlError_e error);

/* ---- L3 position.c — 진단용 위치 표시 ---- */
void position_Init_State(void);
void position_Set_Motion(uint8_t target);
void position_Set_Stop(void);
void position_Set_Update(void);
int32_t position_Get_Value(void);
uint8_t position_Get_Source(void);

/* ==========================================================================
 * L4 app — remote/relay 의미, 기능 조합, 시퀀스. 그리고 메인 루프(controller).
 * ========================================================================== */
/* ---- L4 interlock.c — remote 해석(동작 허용) + relay 생성. remote/relay 의미는 여기만 안다 ---- */
bool interlock_Get_Permit(uint8_t command, uint8_t remote);
uint8_t interlock_Get_Relay(void);

/* ---- L4 pick.c — [보드1] PICK/PLACE 시퀀스 ---- */
void pick_Set_Command(uint8_t command, uint8_t remote);
void pick_Set_Update(uint8_t remote);
void pick_Set_Stop(void);
controlState_e pick_Get_State(void);
controlError_e pick_Get_Error(void);

/* ---- L4 axis.c — [보드2] X 명령 + Z 상단 인터록 ---- */
void axis_Set_Command(uint8_t target, uint8_t remote);
void axis_Set_Update(uint8_t remote);
void axis_Set_Stop(void);
controlState_e axis_Get_State(void);
controlError_e axis_Get_Error(void);

/* ---- L4 controller.c — 메인 루프 ---- */
void controller_Init_State(void);
void controller_Set_Update(void);
#endif
