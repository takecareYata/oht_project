/* ============================================================================
 * bsp.c — 보드 지원 계층 (L1)
 *
 * L1인 이유: 레지스터와 핀만 안다. 거기에 무엇이 연결됐는지는 모른다.
 *   그래서 TIM1 인터럽트도 상위 함수를 직접 부르지 않고 등록된 콜백을 부른다.
 * 핀맵, GPIO 모드, 타이머(TIM1), SysTick, 워치독, LED를 담당한다.
 * 레지스터를 직접 다루는 코드는 이 폴더(bsp.c, spislave.c)에만 있다.
 * 핀 배치를 바꿀 때는 이 파일과 README 핀맵 표를 함께 고친다.
 * ============================================================================ */
#include "stm32f411xe.h"
#include "control.h"
#include "macro.h"
/* GPIO 핀 하나의 모드(입력/출력/AF/아날로그)와 AF 번호 설정. */
static void bsp_Set_Mode(GPIO_TypeDef *port, uint32_t pin, uint32_t mode, uint32_t af)
{
    MACRO_WRITE_BLOCK(port->MODER, 3UL, mode, pin * 2U);
    MACRO_WRITE_BLOCK(port->AFR[pin / 8U], 15UL, af, (pin % 8U) * 4U);
}
/* 직전 리셋 원인 (부팅 시 RCC->CSR 플래그로 판정). */
typedef enum
{
    BSP_RESET_CAUSE_UNKNOWN = 0, /* 0 플래그 없음 */
    BSP_RESET_CAUSE_POWER,       /* 1 전원 투입 (POR) */
    BSP_RESET_CAUSE_BROWNOUT,    /* 2 전압 저하 (BOR) */
    BSP_RESET_CAUSE_PIN,         /* 3 NRST 핀: Nucleo 리셋 버튼, ST-Link 다운로드·리셋 */
    BSP_RESET_CAUSE_IWDG,        /* 4 워치독: 메인 루프가 1초 넘게 멈춤 */
    BSP_RESET_CAUSE_SOFTWARE,    /* 5 NVIC_SystemReset: CPU 예외(HardFault 등) 처리 후 리셋 (system.c) */
    BSP_RESET_CAUSE_WWDG,        /* 6 윈도 워치독 (사용 안 함) */
    BSP_RESET_CAUSE_LOW_POWER    /* 7 저전력 모드 리셋 (사용 안 함) */
} bspResetCause_e;
/* 진단용: ST-Link 디버거로 읽는다. 응답 프레임에는 싣지 않는다 (프로토콜 영향 없음). */
typedef struct bspDiag_s
{
    uint32_t reset_csr;          /* 부팅 시 RCC->CSR 원본 (bit24~31 = 리셋 플래그) */
    bspResetCause_e reset_cause; /* reset_csr를 해석한 원인 */
} bspDiag_s;
static volatile bspDiag_s stBspDiag;
/* 리셋 플래그 해석. 내부 리셋도 NRST 핀을 당기므로 PINRSTF는 거의 항상 같이 켜진다.
 * 그래서 구체적인 원인부터 보고, 다른 플래그가 없을 때만 PIN으로 판정한다.
 * POR은 BORRSTF도 같이 켜므로 POR을 BOR보다 먼저 본다. */
static bspResetCause_e bsp_Get_Reset_Cause(uint32_t csr)
{
    bspResetCause_e cause = BSP_RESET_CAUSE_UNKNOWN;
    if ((csr & RCC_CSR_IWDGRSTF) != 0U) { cause = BSP_RESET_CAUSE_IWDG; }
    else if ((csr & RCC_CSR_WWDGRSTF) != 0U) { cause = BSP_RESET_CAUSE_WWDG; }
    else if ((csr & RCC_CSR_SFTRSTF) != 0U) { cause = BSP_RESET_CAUSE_SOFTWARE; }
    else if ((csr & RCC_CSR_LPWRRSTF) != 0U) { cause = BSP_RESET_CAUSE_LOW_POWER; }
    else if ((csr & RCC_CSR_PORRSTF) != 0U) { cause = BSP_RESET_CAUSE_POWER; }
    else if ((csr & RCC_CSR_BORRSTF) != 0U) { cause = BSP_RESET_CAUSE_BROWNOUT; }
    else if ((csr & RCC_CSR_PINRSTF) != 0U) { cause = BSP_RESET_CAUSE_PIN; }
    else { }
    return cause;
}
/* 부팅 시 1회: 리셋 원인 기록, 클록 enable, 핀맵 설정(출력은 모두 Low = 모터 off로 시작),
 * 보드별 드라이버 핀, SysTick 1 ms, 워치독(IWDG) 시작. */
void bsp_Init_Board(void)
{
    uint32_t pin;
    /* 리셋 플래그는 지울 때까지 누적되므로 읽은 뒤 바로 지운다 (다음 리셋을 구분하기 위해). */
    stBspDiag.reset_csr = RCC->CSR;
    stBspDiag.reset_cause = bsp_Get_Reset_Cause(stBspDiag.reset_csr);
    RCC->CSR |= RCC_CSR_RMVF;
    RCC->AHB1ENR |=
        RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN | RCC_AHB1ENR_DMA1EN;
    RCC->APB1ENR |=
        RCC_APB1ENR_SPI2EN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    __DSB();
    /* 공통: PA0/1/4/6, PB0/1을 출력 Low로 고정
     * (보드1은 L298N: PA0/1 = IN1/IN2, PB0 = ENA, PA4/6 = IN3/IN4, PB1 = ENB).
     * PA2/3은 Nucleo ST-Link 가상 COM 포트라 사용하지 않는다. */
    GPIOA->BSRR = 0x0053UL << 16U;
    GPIOB->BSRR = 3UL << 16U;
    bsp_Set_Mode(GPIOA, 0U, 1U, 0U);
    bsp_Set_Mode(GPIOA, 1U, 1U, 0U);
    bsp_Set_Mode(GPIOA, 4U, 1U, 0U);
    bsp_Set_Mode(GPIOA, 6U, 1U, 0U);
    bsp_Set_Mode(GPIOA, 5U, 1U, 0U);
    for (pin = 0U; pin < 2U; pin++)
    {
        bsp_Set_Mode(GPIOB, pin, 1U, 0U);
    }
    for (pin = 0U; pin < 3U; pin++)
    {
        bsp_Set_Mode(GPIOC, pin, 0U, 0U);
        MACRO_WRITE_BLOCK(GPIOC->PUPDR, 3UL, 1UL, pin * 2U); /* 풀업 */
    }
#if CONFIG_BOARD_ID == 1
    /* KW-10R: left NO/NC = PC2/PC3, right NO/NC = PC5/PC6; COM = GND. */
    for (pin = 3U; pin <= 6U; pin++)
    {
        if (pin == 4U) { continue; }
        bsp_Set_Mode(GPIOC, pin, 0U, 0U);
        MACRO_WRITE_BLOCK(GPIOC->PUPDR, 3UL, 1UL, pin * 2U);
    }
    /* [보드1] Z L298N 두 채널 (액추에이터 2개를 같이 구동). 위에서 이미 출력 Low로 설정됨.
     *   채널 A (OUT1/OUT2): PA0 IN1, PA1 IN2, PB0 ENA
     *   채널 B (OUT3/OUT4): PA4 IN3, PA6 IN4, PB1 ENB
     * 온/오프 제어만 하고 PWM은 쓰지 않는다. */
    /* [보드1] 집게 ULN2003 IN1~IN4 = PA8(D7), PA9(D8), PA10(D2), PB4(D5).
     * 푸시풀 출력, 부팅 시 모두 Low(코일 off). PB4는 리셋 기본값인 JTAG 기능에서 빠지지만
     * SWD(PA13/PA14)에는 영향 없음. */
    GPIOA->BSRR = 7UL << (8U + 16U);
    GPIOB->BSRR = 1UL << (4U + 16U);
    bsp_Set_Mode(GPIOA, 8U, 1U, 0U);
    bsp_Set_Mode(GPIOA, 9U, 1U, 0U);
    bsp_Set_Mode(GPIOA, 10U, 1U, 0U);
    bsp_Set_Mode(GPIOB, 4U, 1U, 0U);
    /* [보드1] Nucleo 파란 버튼 B1 = PC13 (누르면 Low). Z 백도어 "단계 완료" 버튼. */
    bsp_Set_Mode(GPIOC, 13U, 0U, 0U);
    MACRO_WRITE_BLOCK(GPIOC->PUPDR, 3UL, 1UL, 13U * 2U); /* PC13 풀업 */
#else
    /* [보드2] TB6600: PA8 = TIM1_CH1(AF1) → PUL, PA9 → DIR, PC7 → ENA.
     * TIM1(APB2 16 MHz)을 1 MHz로 분주. 이동 전에는 CH1을 강제 Low로 두어
     * PUL이 떠 있지 않게 한다. ENA는 High(드라이버 off)로 시작. */
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    __DSB();
    GPIOA->BSRR = 1UL << (9U + 16U);
    bsp_Set_Mode(GPIOA, 9U, 1U, 0U);
    GPIOC->BSRR = 1UL << 7U;
    bsp_Set_Mode(GPIOC, 7U, 1U, 0U);
    bsp_Set_Mode(GPIOA, 8U, 2U, 1U);
    TIM1->PSC = 15U;
    TIM1->ARR = 19999U;
    TIM1->CCMR1 = 4UL << 4U;
    TIM1->CCER = TIM_CCER_CC1E;
    TIM1->BDTR = TIM_BDTR_MOE; /* 고급 타이머라 MOE가 없으면 출력이 나가지 않음 */
    TIM1->EGR = TIM_EGR_UG;
    TIM1->SR = 0U;
    NVIC_SetPriority(TIM1_UP_TIM10_IRQn, 2U);
    NVIC_EnableIRQ(TIM1_UP_TIM10_IRQn);
#endif
    (void)SysTick_Config(CONFIG_CLOCK_HZ / 1000U);
    NVIC_SetPriority(SysTick_IRQn, 3U);
    /* 워치독(IWDG) 약 1초 (LSI 편차 있음). 메인 루프 한 바퀴가 끝날 때만 갱신한다. */
    IWDG->KR = 0xCCCCU;
    IWDG->KR = 0x5555U;
    IWDG->PR = 4U;
    IWDG->RLR = 499U;
    while (IWDG->SR != 0U)
    {
    }
    IWDG->KR = 0xAAAAU;
}
/* GPIOC 원시 입력. Z는 PC0/1 및 PC2/3/5/6, X는 PC0~2. 해석은 sensor.c에서. */
uint8_t bsp_Get_Sensors(void)
{
#if CONFIG_BOARD_ID == 1
    return (uint8_t)(GPIOC->IDR & 0x6FU);
#else
    return (uint8_t)(GPIOC->IDR & 7U);
#endif
}
/* B1 버튼(PC13)이 눌렸으면 true. */
bool bsp_Get_Button(void)
{
    return MACRO_CHECK_BIT_CLEAR(GPIOC->IDR, 13U);
}
/* [보드2] TB6600 DIR(PA9) 출력. */
void bsp_Set_X_Direction(bool forward)
{
    GPIOA->BSRR = forward ? (1UL << 9U) : (1UL << (9U + 16U));
}
/* [보드2] TB6600 ENA(PC7) 출력. */
void bsp_Set_X_Enable(bool enabled)
{
    /* TB6600 ENA는 High = 해제(모터 풀림), Low = 구동. 미연결이면 항상 구동 상태. */
    GPIOC->BSRR = enabled ? (1UL << (7U + 16U)) : (1UL << 7U);
}
/* [보드1] Z L298N 두 채널 온/오프. 두 액추에이터가 항상 같이 움직인다.
 * ENA·ENB(PB0·PB1)를 먼저 끄고 → 두 채널 방향 설정 → ENA·ENB 켬.
 * 정지 = ENA·ENB Low + IN1~IN4 Low (모터 자유 회전, 기계적 제동 없음).
 * 채널 B만 반대로 움직이면 CONFIG_Z2_REVERSE = 1 (배선 OUT3/OUT4 교체와 같은 효과). */
void bsp_Set_Z_Output(bool down, bool run)
{
#if CONFIG_BOARD_ID == 1
    const uint32_t in_pins = (1UL << 0U) | (1UL << 1U) | (1UL << 4U) | (1UL << 6U); /* IN1~IN4 */
    const uint32_t en_pins = (1UL << 0U) | (1UL << 1U);                             /* ENA, ENB */
    GPIOB->BSRR = en_pins << 16U;
    if (!run)
    {
        GPIOA->BSRR = in_pins << 16U;
    }
    else
    {
        bool down_b = (down != (CONFIG_Z2_REVERSE != 0U));
        /* 하강 = IN2(IN4) High, 상승 = IN1(IN3) High */
        uint32_t set = (down ? (1UL << 1U) : (1UL << 0U)) | (down_b ? (1UL << 6U) : (1UL << 4U));
        GPIOA->BSRR = ((in_pins & ~set) << 16U) | set;
        GPIOB->BSRR = en_pins;
    }
#else
    (void)down;
    (void)run;
#endif
}
/* [보드1] 집게 코일 출력. coils bit0~bit3 = ULN2003 IN1~IN4, 1 = 코일 on.
 * 보드2에서는 같은 핀이 X축용이므로 아무것도 하지 않는다. */
void bsp_Set_Grip_Phase(uint8_t coils)
{
#if CONFIG_BOARD_ID == 1
    GPIOA->BSRR = (((coils & 1U) != 0U) ? (1UL << 8U) : (1UL << (8U + 16U))) |
                  (((coils & 2U) != 0U) ? (1UL << 9U) : (1UL << (9U + 16U))) |
                  (((coils & 4U) != 0U) ? (1UL << 10U) : (1UL << (10U + 16U)));
    GPIOB->BSRR = ((coils & 8U) != 0U) ? (1UL << 4U) : (1UL << (4U + 16U));
#else
    (void)coils;
#endif
}
/* [보드2] STEP 펄스 주파수 설정. 정지 상태면 타이머를 시작한다. */
void bsp_Set_Step_Timer(uint16_t hz)
{
    /* TIM1은 16비트, 1 MHz 기준: ARR ≤ 65535 → 최소 16 Hz. */
    if ((hz >= 16U) && (hz <= CONFIG_X_MAX_PULSE_HZ))
    {
        /* PWM 모드 2: 주기 앞 절반 Low, 뒤 절반 High (듀티 50%, 20 kHz에서도 펄스 폭 ≥ 25 µs).
         * 업데이트 이벤트(주기 끝) = 하강 엣지 = 펄스 1개 완료 → 인터럽트에서 카운트.
         * ARR/CCR1은 프리로드되므로 주파수 변경은 주기 경계에서 적용된다. */
        uint32_t arr = (1000000UL / hz) - 1U;
        TIM1->CR1 |= TIM_CR1_ARPE;
        TIM1->ARR = arr;
        TIM1->CCR1 = (arr + 1U) / 2U;
        if ((TIM1->CR1 & TIM_CR1_CEN) == 0U)
        {
            TIM1->CNT = 0U;
            TIM1->CCMR1 = (7UL << 4U) | TIM_CCMR1_OC1PE;
            TIM1->CCER = TIM_CCER_CC1E;
            TIM1->BDTR = TIM_BDTR_MOE;
            TIM1->EGR = TIM_EGR_UG;
            TIM1->SR = 0U;
            TIM1->DIER = TIM_DIER_UIE;
            TIM1->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
        }
    }
}
/* [보드2] STEP 펄스 즉시 정지. */
void bsp_Set_Step_Timer_Stop(void)
{
    TIM1->DIER = 0U;
    TIM1->CR1 = 0U;
    /* PUL을 즉시 Low로 강제 (OC1M = force inactive). */
    TIM1->CCMR1 = 4UL << 4U;
    TIM1->SR = 0U;
    NVIC_ClearPendingIRQ(TIM1_UP_TIM10_IRQn);
}
/* [보드2] STEP 펄스 1개 완료마다 부를 함수 (L2 stepper가 부팅 시 등록). */
static void (*volatile bspStepCallback)(void);
void bsp_Set_Step_Callback(void (*callback)(void))
{
    bspStepCallback = callback;
}
/* [보드2] TIM1 업데이트 인터럽트: STEP 펄스 1개 완료마다 등록된 콜백 호출. */
void TIM1_UP_TIM10_IRQHandler(void)
{
    void (*callback)(void) = bspStepCallback;
    if ((TIM1->SR & TIM_SR_UIF) != 0U)
    {
        TIM1->SR = ~TIM_SR_UIF;
        if (callback != 0) { callback(); }
    }
}
/* 상태 LED(PA5) 출력. */
void bsp_Set_Led(bool on)
{
    GPIOA->BSRR = on ? (1UL << 5U) : (1UL << 21U);
}
/* 워치독 갱신(kick). 1초 안에 다시 부르지 않으면 리셋. */
void bsp_Set_Watchdog(void)
{
    IWDG->KR = 0xAAAAU;
}
