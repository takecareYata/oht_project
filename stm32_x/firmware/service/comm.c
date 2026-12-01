/* ============================================================================
 * comm.c — SPI 프로토콜 v2 (24바이트) 처리 (L3)
 *
 * L3인 이유: 통신이라는 기능 하나. 프레임 형식·seq·링크는 알지만,
 *   명령을 받아도 되는지(접수 판정)와 remote/relay 비트의 의미는 모른다.
 *   접수 판정은 controller가 등록한 함수로, relay는 인자로 받는다.
 *
 * 요청 검사, seq 중복·역행 처리, 링크(통신) 감시, 응답 프레임 생성.
 * 모든 다중 바이트 값과 CRC는 big endian. 상세 규약: jetson_STM32_v5_24바이트_제안.md
 *
 * 요청: A5 ver axis cmd | seq(2) arg remote | target(4) | 0×10 | CRC(2)
 * 응답: 5A ver axis state | ack_seq(2) receipt fault | sensors relay | op_seq(2) |
 *       position(4) pos_src 0 | heartbeat(2) 0 0 | CRC(2)
 * ============================================================================ */
#include "control.h"
#include <stddef.h>
static uint32_t commLastRx;  /* 마지막 유효 요청 수신 시각 (링크 판정) */
/* link_seen: 유효 요청을 한 번이라도 받음, pending: controller가 가져갈 명령 있음,
 * have_seq: seq 이력 있음, transport_error: SPI 전송 오류 발생 */
static bool commLinkSeen, commPending, commHaveSeq, commTransportError;
static uint16_t commLastSeq, commAckSeq; /* 마지막 처리 seq / 응답에 싣는 ack_seq */
/* 중복 요청 판정용 이력(cmd/arg/target), 최신 remote 비트, 접수 결과(receipt) */
static uint8_t commLastCmd, commLastArg, commRemote, commResult, commLastResult;
static uint32_t commLastTarget;
static controlCommand_s stCommCommand; /* 접수된 명령 (controller로 전달) */
static controlReceiptFn_t commReceipt; /* 접수 판정 함수 (L4가 comm_Init_Link에서 등록) */
/* 진단용 카운터: ST-Link 디버거로 읽는다. 응답 프레임에는 싣지 않는다 (프로토콜 영향 없음).
 * 버린 프레임은 지금처럼 조용히 버리고 이유별로 센다. 검사 순서 = 아래 필드 순서.
 * 정상 수 = rx_count - (crc + header + reserved + poll). 부팅 후 누적 (0xFFFFFFFF 다음 0). */
typedef struct commDiag_s
{
    uint32_t rx_count;       /* spislave에서 받은 프레임 수 (길이·DMA 검사 통과) */
    uint32_t crc_count;      /* CRC 불일치: 배선 노이즈·클록 문제 */
    uint32_t header_count;   /* CRC는 맞는데 A5·버전·axis·remote 예약 비트가 틀림: 다른 축 CS, 버전 불일치 */
    uint32_t reserved_count; /* 12~21 예약 바이트가 0이 아님: Jetson 인코딩 오류 */
    uint32_t poll_count;     /* NOP인데 seq/arg/target이 0이 아님: Jetson 인코딩 오류 */
} commDiag_s;
static volatile commDiag_s stCommDiag;
/* big endian 2바이트 → uint16 */
static uint16_t comm_Get_U16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8U) | p[1]);
}
/* uint16 → big endian 2바이트 */
static void comm_Set_U16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8U);
    p[1] = (uint8_t)value;
}
/* CRC-16/CCITT-FALSE (다항식 0x1021, 초기값 0xFFFF). "123456789" → 0x29B1. */
uint16_t comm_Get_Crc(const uint8_t *data, uint32_t size)
{
    uint16_t crc = 0xFFFFU;
    uint32_t i;
    uint8_t j;
    for (i = 0U; i < size; i++)
    {
        crc ^= (uint16_t)((uint16_t)data[i] << 8U);
        for (j = 0U; j < 8U; j++)
        {
            crc =
                ((crc & 0x8000U) != 0U) ? (uint16_t)((crc << 1U) ^ 0x1021U) : (uint16_t)(crc << 1U);
        }
    }
    return crc;
}
/* 부팅 시: 링크·seq 이력 초기화 (통신 미연결 상태로 시작).
 * receipt = 새 명령의 접수 판정 함수. comm은 판정 기준을 모르고 결과만 기록한다. */
void comm_Init_Link(controlReceiptFn_t receipt)
{
    commReceipt = receipt;
    commLinkSeen = false;
    commPending = false;
    commHaveSeq = false;
    commTransportError = false;
    commRemote = 0U;
    commResult = 0U;
    commAckSeq = 0U;
    commLastSeq = 0U;
    commLastRx = 0U;
}
/* 접수 결과(receipt) 기록. 응답 byte6에 실린다. */
void comm_Set_Receipt(controlError_e error)
{
    commResult = (uint8_t)error;
    commLastResult = commResult;
}
/* 매 루프: 새 요청 프레임 처리.
 * 1) CRC·헤더(A5 02 axis)·remote 예약 비트·reserved(12~21)가 틀리면 조용히 버림 (stCommDiag에 집계)
 * 2) NOP: 링크·remote만 갱신 (seq/arg/target은 0이어야 함)
 * 3) seq 검사: 0 / 같은 번호(동일 내용이면 이전 결과 반환) / 역행이면 SEQUENCE
 * 4) 접수 판정(등록된 receipt 함수) 후 OK 또는 STOP이면 실행 대기열에 넣음 */
void comm_Set_Update(void)
{
    uint8_t frame[CONTROL_FRAME_SIZE];
    uint16_t seq, delta;
    uint32_t target;
    uint8_t i;
    if (spislave_Get_Error())
    {
        commTransportError = true;
    }
    if (!spislave_Get_Frame(frame)) { return; } /* 새 프레임 없음 */
    stCommDiag.rx_count++;
    /* CRC를 먼저 본다: CRC가 틀리면 헤더가 틀린 것도 노이즈 탓이므로 원인을 섞지 않는다. */
    if (comm_Get_Crc(frame, 22U) != comm_Get_U16(&frame[22]))
    {
        stCommDiag.crc_count++;
        return;
    }
    if ((frame[0] != 0xA5U) || (frame[1] != CONTROL_PROTOCOL_VERSION) ||
        (frame[2] != CONFIG_AXIS_ID) || ((frame[7] & 0xF8U) != 0U))
    {
        stCommDiag.header_count++;
        return;
    }
    for (i = 12U; i < 22U; i++)
    {
        if (frame[i] != 0U)
        {
            stCommDiag.reserved_count++;
            return;
        }
    }
    seq = comm_Get_U16(&frame[4]);
    target = ((uint32_t)frame[8] << 24U) | ((uint32_t)frame[9] << 16U) |
             ((uint32_t)frame[10] << 8U) | frame[11];
    if (frame[3] == CONTROL_CMD_POLL)
    {
        if ((seq != 0U) || (frame[6] != 0U) || (target != 0U))
        {
            stCommDiag.poll_count++;
            return;
        }
        commLastRx = timer_Get_Tick_Ms();
        commLinkSeen = true;
        commRemote = frame[7];
        return;
    }
    commLastRx = timer_Get_Tick_Ms();
    commLinkSeen = true;
    commRemote = frame[7];
    commAckSeq = seq;
    delta = (uint16_t)(seq - commLastSeq);
    /* 형식이 맞는 STOP은 seq가 오래됐거나 0이어도 항상 정지시킨다. */
    if (frame[3] != CONTROL_CMD_STOP)
    {
        if (seq == 0U) { commResult = CONTROL_ERROR_SEQUENCE; return; }
        if (commHaveSeq && (delta == 0U))
        {
            commResult = ((frame[3] == commLastCmd) && (frame[6] == commLastArg) &&
                           (target == commLastTarget)) ? commLastResult : CONTROL_ERROR_SEQUENCE;
            return;
        }
        /* 16비트 차이 1~32767 = 새 요청, 그 이상 = 과거 요청 */
        if (commHaveSeq && (delta >= 0x8000U))
        {
            commResult = CONTROL_ERROR_SEQUENCE;
            return;
        }
    }
    commHaveSeq = true;
    commLastSeq = seq;
    commLastCmd = frame[3];
    commLastArg = frame[6];
    commLastTarget = target;
    if (frame[3] == CONTROL_CMD_STOP)
    {
        comm_Set_Receipt(((target == 0U) && (frame[6] == 0U)) ? CONTROL_ERROR_OK : CONTROL_ERROR_COMMAND);
    }
    else if (target != 0U)
    {
        comm_Set_Receipt(CONTROL_ERROR_COMMAND);
    }
    else
    {
        comm_Set_Receipt((commReceipt != NULL) ? commReceipt(frame[3], frame[6])
                                                : CONTROL_ERROR_COMMAND);
    }
    if ((commResult == CONTROL_ERROR_OK) || (frame[3] == CONTROL_CMD_STOP))
    {
        stCommCommand = (controlCommand_s){seq, frame[3], frame[6], frame[7]};
        commPending = true;
    }
}
/* controller: 접수된 명령이 있으면 꺼내 간다. */
bool comm_Get_Command(controlCommand_s *p_stCommand)
{
    bool ready = commPending && (p_stCommand != NULL);
    if (ready) { *p_stCommand = stCommCommand; commPending = false; }
    return ready;
}
/* 통신 정상: 최근 CONFIG_COMM_TIMEOUT_MS(500 ms) 안에 유효 요청을 받음. */
bool comm_Get_Link(void)
{
    return commLinkSeen && ((uint32_t)(timer_Get_Tick_Ms() - commLastRx) < CONFIG_COMM_TIMEOUT_MS);
}
/* 최신 remote 비트. 통신이 끊기면 0(아무것도 허용 안 함). */
uint8_t comm_Get_Remote(void) { return comm_Get_Link() ? commRemote : 0U; }
/* SPI 전송 오류가 있었는지 읽고 지운다. */
bool comm_Get_Transport_Error(void)
{
    bool error = commTransportError;
    commTransportError = false;
    return error;
}
/* 매 루프: 다음 응답 프레임(24바이트) 생성 후 spislave에 게시.
 * relay(bit0~2)는 L4 interlock_Get_Relay()가 만든 값을 받아 그대로 싣는다. */
void comm_Set_Response(uint8_t relay)
{
    uint8_t frame[CONTROL_FRAME_SIZE] = {0U};
    uint32_t position = (uint32_t)position_Get_Value();
    relay &= 0x07U;
    /* 0~3 헤더·state, 4~7 ack_seq·receipt·fault, 8~9 sensors·relay/stage/link,
     * 10~11 op_seq, 12~16 position·pos_src, 18~19 heartbeat, 22~23 CRC */
    frame[0] = 0x5AU;
    frame[1] = CONTROL_PROTOCOL_VERSION;
    frame[2] = CONFIG_AXIS_ID;
    frame[3] = (uint8_t)status_Get_State();
    comm_Set_U16(&frame[4], commAckSeq);
    frame[6] = commResult;
    frame[7] = (uint8_t)status_Get_Error();
    frame[8] = sensor_Get_Bits();
    frame[9] = (uint8_t)(relay | (uint8_t)(status_Get_Stage() << 3U) |
                         (comm_Get_Link() ? 0x80U : 0U));
    comm_Set_U16(&frame[10], status_Get_Sequence());
    frame[12] = (uint8_t)(position >> 24U);
    frame[13] = (uint8_t)(position >> 16U);
    frame[14] = (uint8_t)(position >> 8U);
    frame[15] = (uint8_t)position;
    frame[16] = position_Get_Source();
    comm_Set_U16(&frame[18], status_Get_Heartbeat());
    comm_Set_U16(&frame[22], comm_Get_Crc(frame, 22U));
    spislave_Set_Response(frame);
}
