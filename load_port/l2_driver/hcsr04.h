/**
 * @file    hcsr04.h
 * @brief   [L2 Driver] HC-SR04 초음파 센서 드라이버
 * @details CSC : Load Port / CSU : 센서·인터락 제어
 *          TRIG : 논리 핀 BSP_GPIO_PIN_US_TRIG
 *          ECHO : 입력캡처 BSP_ICAP_CH_US_ECHO (실제 핀·타이머는 l1_bsp/board/<보드>/ 참고)
 */
#ifndef HCSR04_H
#define HCSR04_H

#include <stdint.h>

typedef enum
{
    HCSR04_RESULT_NONE = 0,   /* 새 측정값 없음 (측정 안 함 / 측정 중) */
    HCSR04_RESULT_OK,         /* 거리 측정 완료 */
    HCSR04_RESULT_NO_ECHO     /* 에코 없음 또는 측정 범위 초과 */
} hcsr04Result_e;

void         Hcsr04_Init_Sensor(void);
void         Hcsr04_Start_Measure(void);
hcsr04Result_e Hcsr04_Read_Distance(uint16_t *pDistanceMm);

#endif /* HCSR04_H */
