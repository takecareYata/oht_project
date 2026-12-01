/* ============================================================================
 * macro.h — 레지스터 비트 조작 매크로
 *
 * 2.ARM_Lab의 macro.h(Macro_Set_Bit 등)를 명명 규칙 3(파일이름 + 대문자)과
 * MISRA C:2012에 맞게 고쳐 옮겼다.
 *   - 모든 인자를 괄호로 감쌈 (Rule 20.7)
 *   - 크기가 정해진 uint32_t / 1UL 사용 (Dir 4.6)
 *   - 값을 바꾸는 매크로는 do { } while (0) 문장 형태 (Rule 13.4: 대입 결과를 식으로 쓰지 않음)
 *
 * 주의
 *   - dest는 부수효과 없는 lvalue만 넣는다 (dest를 읽고 다시 쓴다: read-modify-write).
 *   - pos는 0~31, bits는 pos만큼 밀어도 32비트를 넘지 않아야 한다 (Rule 12.2).
 *   - BSRR(쓰기 전용), EXTI->PR·SR의 rc_w1 비트(1을 쓰면 지워짐)에는 쓰지 않는다.
 *     읽고-바꿔-쓰기가 다른 비트까지 건드린다. 이런 레지스터는 직접 대입한다.
 * ============================================================================ */
#ifndef MACRO_H
#define MACRO_H
#include <stdint.h>

/* 한 비트 */
#define MACRO_SET_BIT(dest, pos)    do { (dest) |= (1UL << (pos)); } while (0)
#define MACRO_CLEAR_BIT(dest, pos)  do { (dest) &= ~(1UL << (pos)); } while (0)
#define MACRO_INVERT_BIT(dest, pos) do { (dest) ^= (1UL << (pos)); } while (0)

/* 여러 비트 (bits = 폭 마스크, 예: 2비트 필드면 3UL) */
#define MACRO_SET_AREA(dest, bits, pos)    do { (dest) |= ((uint32_t)(bits) << (pos)); } while (0)
#define MACRO_CLEAR_AREA(dest, bits, pos)  do { (dest) &= ~((uint32_t)(bits) << (pos)); } while (0)
#define MACRO_INVERT_AREA(dest, bits, pos) do { (dest) ^= ((uint32_t)(bits) << (pos)); } while (0)

/* 필드에 값 쓰기: bits 폭의 필드를 지우고 data를 넣는다 (읽기 1회, 쓰기 1회) */
#define MACRO_WRITE_BLOCK(dest, bits, data, pos)                                                   \
    do                                                                                             \
    {                                                                                              \
        (dest) = ((dest) & ~((uint32_t)(bits) << (pos))) | ((uint32_t)(data) << (pos));           \
    } while (0)

/* 읽기 (식 매크로: 값을 돌려준다) */
#define MACRO_EXTRACT_AREA(dest, bits, pos) ((((uint32_t)(dest)) >> (pos)) & (uint32_t)(bits))
#define MACRO_CHECK_BIT_SET(dest, pos)      (((((uint32_t)(dest)) >> (pos)) & 1UL) != 0UL)
#define MACRO_CHECK_BIT_CLEAR(dest, pos)    (((((uint32_t)(dest)) >> (pos)) & 1UL) == 0UL)

#endif
