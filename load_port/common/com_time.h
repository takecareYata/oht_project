/**
 * @file    com_time.h
 * @brief   [Common] 경과 시간 계산 (모든 계층에서 사용 가능)
 * @details common 폴더 규칙
 *            - 하드웨어 독립 : 레지스터, 핀, 클럭 값 없음
 *            - 무의존       : 표준 헤더 외 다른 계층 헤더를 include하지 않음
 *            - 무상태       : 전역 변수, static 상태 없음
 *          시각(now)은 호출하는 쪽에서 Bsp_Tick_Get_Ms() 등으로 얻어 인자로 넘긴다.
 *          32bit 카운터가 0으로 돌아가도 부호 없는 뺄셈이므로 결과가 맞다.
 */
#ifndef COM_TIME_H
#define COM_TIME_H

#include <stdint.h>
#include <stdbool.h>

/* startMs부터 nowMs까지 경과 시간 */
static inline uint32_t Com_Time_Get_Elapsed(uint32_t nowMs, uint32_t startMs)
{
    return (uint32_t)(nowMs - startMs);
}

/* startMs부터 limitMs 이상 경과했는지 */
static inline bool Com_Time_Get_Expired(uint32_t nowMs, uint32_t startMs, uint32_t limitMs)
{
    return (Com_Time_Get_Elapsed(nowMs, startMs) >= limitMs);
}

#endif /* COM_TIME_H */
