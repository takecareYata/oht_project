/**
 * @file    main.c
 * @brief   [L4 Application] Load Port(STM32③) 초기화 순서 및 메인 루프
 * @details CSCI : OHT-Load Port 웨이퍼 이송 시스템
 *          CSC  : Load Port
 *          보드 : NUCLEO-F411RE, 레지스터 직접 제어 (ST HAL 미사용, CMSIS 헤더만 사용)
 *          RTOS 미사용, Heartbeat 제외, UART 미사용
 *
 *          계층 구조 (위 -> 아래 방향으로만 호출, 레지스터 접근은 l1_bsp/chip 안에서만)
 *            L4 Application : l4_app/     main.c, lp_app.c
 *            L3 Service     : l3_service/ e84.c, loadport.c, system.c
 *            L2 Driver      : l2_driver/  pio.c, hcsr04.c
 *            L1 BSP         : l1_bsp/     인터페이스 헤더(bsp*.h)
 *                             l1_bsp/chip/stm32f411/   MCU 구현, 시작 코드, CMSIS
 *                             l1_bsp/board/nucleo_f411re/ 핀 배치, 클럭·타이머 설정
 *            Common         : common/     모든 계층에서 사용 (하드웨어 독립, 무상태)
 *
 *          main.c는 각 계층 초기화 순서를 정하는 유일한 곳이다.
 */
#include "bsp.h"
#include "pio.h"
#include "hcsr04.h"
#include "lp_app.h"

/* crt0.s에서 호출하는 진입 함수 (프레임워크 지정 이름이라 명명규칙 예외) */
void Main(void)
{
    Bsp_Init();              /* L1 : FPU, 96MHz 클럭, 1ms tick, 핀, 입력캡처 */

    Pio_Init_Output();       /* L2 : E84 출력 전체 OFF */
    Hcsr04_Init_Sensor();    /* L2 : 초음파 드라이버 상태 초기화 */

    Lp_App_Init();           /* L3 서비스 초기화 + 연결 */

    for (;;)
    {
        Lp_App_Run();
    }
}
