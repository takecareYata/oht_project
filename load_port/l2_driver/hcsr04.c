/**
 * @file    hcsr04.c
 * @brief   [L2 Driver] HC-SR04 초음파 센서 드라이버
 * @details 1) Hcsr04_Start_Measure()  : 입력캡처 대기 시작 + TRIG 10us 펄스 (측정 시작)
 *          2) L1 입력캡처(ISR)      : ECHO 상승~하강 폭(us) 측정
 *          3) Hcsr04_Read_Distance() : 측정 완료 시 거리(mm) 반환, 40ms 안에 에코 없으면 무반사
 *          이 파일은 레지스터·핀 번호·타이머를 모르고, L1 인터페이스만 사용한다.
 */
#include <stddef.h>
#include <stdbool.h>
#include "bsp_tick.h"
#include "bsp_gpio.h"
#include "bsp_icap.h"
#include "com_time.h"
#include "hcsr04.h"

#define HCSR04_TRIG_US          (10U)       /* 트리거 펄스 폭 */
#define HCSR04_ECHO_TIMEOUT_MS  (40U)       /* 무반사 시 ECHO 최대 약 38ms */
#define HCSR04_MAX_ECHO_US      (30000U)    /* 약 5m 초과는 무반사로 취급 */
#define HCSR04_SOUND_NUM        (343U)      /* 거리[mm] = echo[us] * 343 / 2000 */
#define HCSR04_SOUND_DEN        (2000U)

static bool     hcsr04Measuring = false;
static uint32_t hcsr04TrigTick  = 0U;

/* 드라이버 상태 초기화 (TRIG 핀·입력캡처 타이머 설정은 Bsp_Init에서 완료) */
void Hcsr04_Init_Sensor(void)
{
    hcsr04Measuring = false;
    Bsp_Icap_Set_Disarm(BSP_ICAP_CH_US_ECHO);
    Bsp_Gpio_Set_Level(BSP_GPIO_PIN_US_TRIG, 0U);
}

/* 측정 시작 : 캡처 대기 -> TRIG 10us 펄스 */
void Hcsr04_Start_Measure(void)
{
    Bsp_Icap_Set_Arm(BSP_ICAP_CH_US_ECHO);
    hcsr04Measuring = true;
    hcsr04TrigTick  = Bsp_Tick_Get_Ms();

    Bsp_Gpio_Set_Level(BSP_GPIO_PIN_US_TRIG, 1U);
    Bsp_Tick_Delay_Us(HCSR04_TRIG_US);
    Bsp_Gpio_Set_Level(BSP_GPIO_PIN_US_TRIG, 0U);
}

/* 측정 결과 조회 : 결과는 한 번 읽으면 소멸 */
hcsr04Result_e Hcsr04_Read_Distance(uint16_t *pDistanceMm)
{
    hcsr04Result_e result = HCSR04_RESULT_NONE;
    uint32_t     echoUs = 0U;

    if ((pDistanceMm != NULL) && (hcsr04Measuring == true))
    {
        if (Bsp_Icap_Read_Pulse(BSP_ICAP_CH_US_ECHO, &echoUs) == true)
        {
            hcsr04Measuring = false;

            if (echoUs >= HCSR04_MAX_ECHO_US)
            {
                result = HCSR04_RESULT_NO_ECHO;
            }
            else
            {
                *pDistanceMm = (uint16_t)((echoUs * HCSR04_SOUND_NUM) / HCSR04_SOUND_DEN);
                result       = HCSR04_RESULT_OK;
            }
        }
        else if (Com_Time_Get_Expired(Bsp_Tick_Get_Ms(), hcsr04TrigTick, HCSR04_ECHO_TIMEOUT_MS) == true)
        {
            Bsp_Icap_Set_Disarm(BSP_ICAP_CH_US_ECHO);   /* 늦게 온 엣지 무시 */
            hcsr04Measuring = false;
            result          = HCSR04_RESULT_NO_ECHO;
        }
        else
        {
            /* 측정 중 */
        }
    }

    return result;
}
