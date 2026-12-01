/* ============================================================================
 * sensor.c — 센서 입력 디바운스 (L2)
 *
 * L2인 이유: 입력 디바운스와 NO/NC 접점 일관성을 검사한다. 동작 정지는 상위 계층이 판단한다.
 *   보드1: PC0/PC1 = Z 상단/하단, PC2/PC3 = 왼쪽 NO/NC, PC5/PC6 = 오른쪽 NO/NC.
 *          논리 bit2는 양쪽 스위치 모두 눌림. 각 COM은 GND, 모든 입력은 풀업.
 *   보드2: PC0 = A(Home), PC1 = B(Load Port) (포토인터럽터, 가리면 High = 감지), PC2 미사용
 * Z 백도어 빌드에서는 가상 센서와 B1 버튼도 여기서 처리한다.
 * ============================================================================ */
#include "control.h"
static uint8_t sensorCandidate;  /* 최근 원시값 (극성 변환 후, 1 = 감지) */
static uint8_t sensorStable;     /* 디바운스가 끝난 확정값 */
static uint32_t sensorSince[3];  /* 입력별로 값이 마지막으로 바뀐 시각 */
static uint32_t sensorStarted;   /* 초기화 시각 (준비 판정용) */
/* Z 백도어 가상 센서: 시간/버튼으로 "감지"를 대신 켠 비트. 실제 센서와 OR로 합친다. */
static uint8_t sensorVirtual;
#if CONFIG_BOARD_ID == 1
/* Pair encoding (NO bit0, NC bit1): 1 released, 2 pressed, 0/3 invalid.
 * Debounce the complete pair, not the two contacts independently. */
static uint8_t sensorGripCandidate[2], sensorGripStable[2];
static uint32_t sensorGripSince[2], sensorGripInvalidSince[2];
static bool sensorGripInvalid[2], sensorGripFault[2];
static void sensor_Set_Grip(uint8_t pins, uint32_t now)
{
    uint8_t i;
    for (i = 0U; i < 2U; i++)
    {
        uint8_t pair = (uint8_t)((pins >> ((i == 0U) ? 2U : 5U)) & 3U);
        bool valid = (pair == 1U) || (pair == 2U);
        if (pair != sensorGripCandidate[i])
        {
            sensorGripCandidate[i] = pair;
            sensorGripSince[i] = now;
        }
        if (!valid)
        {
            if (!sensorGripInvalid[i]) { sensorGripInvalidSince[i] = now; }
            sensorGripInvalid[i] = true;
            if ((uint32_t)(now - sensorGripInvalidSince[i]) >= CONFIG_GRIP_CONTACT_FAULT_MS)
            {
                sensorGripFault[i] = true;
                sensorGripStable[i] = 0U;
            }
        }
        else
        {
            sensorGripInvalid[i] = false;
            if ((uint32_t)(now - sensorGripSince[i]) >= CONFIG_SENSOR_DEBOUNCE_MS)
            {
                sensorGripStable[i] = pair;
                sensorGripFault[i] = false;
            }
        }
    }
}
#endif
#if CONFIG_Z_TIMED != 0U
/* B1 버튼: 디바운스된 상태 + "눌림 이벤트". 이벤트는 루프 한 바퀴 동안만 유효해서
 * 아무것도 움직이지 않을 때 누른 것은 저장되지 않고 버려진다. */
static bool sensorButtonCandidate, sensorButtonStable, sensorButtonEvent;
static uint32_t sensorButtonSince;
#endif
/* 부팅 시: 모든 입력 "미감지"로 시작. */
void sensor_Init_State(void)
{
    uint8_t i;
    sensorCandidate = 0U;
    sensorStable = 0U;
    sensorVirtual = 0U;
    sensorStarted = timer_Get_Tick_Ms();
#if CONFIG_BOARD_ID == 1
    for (i = 0U; i < 2U; i++)
    {
        sensorGripCandidate[i] = sensorGripStable[i] = 0U;
        sensorGripSince[i] = sensorGripInvalidSince[i] = sensorStarted;
        sensorGripInvalid[i] = sensorGripFault[i] = false;
    }
#endif
#if CONFIG_Z_TIMED != 0U
    sensorButtonCandidate = false;
    sensorButtonStable = false;
    sensorButtonEvent = false;
    sensorButtonSince = sensorStarted;
#endif
    for (i = 0U; i < 3U; i++)
    {
        sensorSince[i] = sensorStarted;
    }
}
/* 매 루프: 입력별 디바운스. 같은 값이 CONFIG_SENSOR_DEBOUNCE_MS(10 ms) 유지되면 확정. */
void sensor_Set_Update(void)
{
    uint8_t raw = bsp_Get_Sensors();
    uint8_t i;
    uint32_t now = timer_Get_Tick_Ms();
#if CONFIG_BOARD_ID == 1
    sensor_Set_Grip(raw, now);
#endif
    /* 입력별 극성을 맞춰 1 = 감지로 바꾸고, 달지 않은 입력은 0(미감지)으로 지운다 */
    raw = (uint8_t)((raw ^ CONFIG_SENSOR_ACTIVE_LOW_MASK) & CONFIG_SENSOR_USED_MASK);
    for (i = 0U; i < 3U; i++)
    {
#if CONFIG_BOARD_ID == 1
        if (i == 2U) { continue; } /* logical grip bit is composed below */
#endif
        uint8_t mask = (uint8_t)(1U << i);
        if ((raw & mask) != (sensorCandidate & mask))
        {
            sensorCandidate = (uint8_t)((sensorCandidate & ~mask) | (raw & mask));
            sensorSince[i] = now;
        }
        else if ((uint32_t)(now - sensorSince[i]) >= CONFIG_SENSOR_DEBOUNCE_MS)
        {
            sensorStable = (uint8_t)((sensorStable & ~mask) | (raw & mask));
        }
        else
        { /* 아직 흔들리는 중: 대기 */
        }
    }
#if CONFIG_BOARD_ID == 1
    sensorStable = (uint8_t)((sensorStable & 3U) |
        (((sensorGripStable[0] == 2U) && (sensorGripStable[1] == 2U)) ? 4U : 0U));
#endif
#if CONFIG_Z_TIMED != 0U
    /* B1 버튼 디바운스 (CONFIG_BUTTON_DEBOUNCE_MS), 눌리는 순간에만 이벤트 1회 */
    {
        bool pressed = bsp_Get_Button();
        sensorButtonEvent = false;
        if (pressed != sensorButtonCandidate)
        {
            sensorButtonCandidate = pressed;
            sensorButtonSince = now;
        }
        else if ((pressed != sensorButtonStable) &&
                 ((uint32_t)(now - sensorButtonSince) >= CONFIG_BUTTON_DEBOUNCE_MS))
        {
            sensorButtonStable = pressed;
            sensorButtonEvent = pressed;
        }
        else
        {
        }
    }
#endif
}
/* 논리 입력(0 = PC0, 1 = PC1, 2 = 양쪽 집게 접촉)이 감지 상태인가. */
bool sensor_Get_State(uint8_t index)
{
    return (index < 3U) && (((sensorStable | sensorVirtual) & (1U << index)) != 0U);
}
/* Z 백도어: 가상 센서 비트 켜기/끄기. */
void sensor_Set_Virtual(uint8_t index, bool active)
{
    if (index < 3U)
    {
        uint8_t mask = (uint8_t)(1U << index);
        sensorVirtual = active ? (uint8_t)(sensorVirtual | mask) : (uint8_t)(sensorVirtual & ~mask);
    }
}
/* 부팅 후 디바운스 2회분(20 ms)이 지나 센서 값을 믿을 수 있는가. */
bool sensor_Get_Ready(void)
{
    return (uint32_t)(timer_Get_Tick_Ms() - sensorStarted) >= (2U * CONFIG_SENSOR_DEBOUNCE_MS);
}
/* 이번 루프에 B1이 새로 눌렸는가. 백도어 빌드가 아니면 항상 false. */
bool sensor_Get_Button_Event(void)
{
#if CONFIG_Z_TIMED != 0U
    return sensorButtonEvent;
#else
    return false;
#endif
}
/* 응답 프레임 sensors 바이트용 (bit0~2, 가상 센서 포함). */
uint8_t sensor_Get_Bits(void)
{
    return (uint8_t)(sensorStable | sensorVirtual);
}

bool sensor_Get_Grip_Fault(void)
{
#if (CONFIG_BOARD_ID == 1) && (CONFIG_Z_TIMED == 0U)
    return sensorGripFault[0] || sensorGripFault[1];
#else
    return false; /* sensorless bench builds intentionally bypass contact diagnostics */
#endif
}

bool sensor_Get_Grip_Released(void)
{
#if (CONFIG_BOARD_ID == 1) && (CONFIG_Z_TIMED == 0U)
    return !sensor_Get_Grip_Fault() && !sensorGripInvalid[0] && !sensorGripInvalid[1] &&
           (sensorGripStable[0] == 1U) && (sensorGripStable[1] == 1U);
#else
    return !sensor_Get_State(2U);
#endif
}
