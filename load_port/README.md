# Load Port Firmware (STM32③)

OHT–Load Port E84 Passive 펌웨어. NUCLEO-F411RE, 레지스터 직접 제어(ST HAL 미사용, CMSIS 헤더만 사용), RTOS 미사용.

## 계층 구조

```
load_port/
├── l4_app/                  L4 Application
│   ├── main.c               초기화 순서 + 메인 루프 (초기화 순서를 정하는 유일한 곳)
│   └── lp_app.c/h           동작 시나리오 : E84 서비스 ↔ FOUP 감지 서비스 연결, 주기 순서
├── l3_service/              L3 Service (하드웨어 독립)
│   ├── e84.c/h              E84 Passive FSM, TP1~TP5 타임아웃, Fault 복구
│   ├── loadport.c/h         FOUP 유무·안착 판정, 클램프 플래그
│   └── system.c/h           Fault 래치, 워치독 시작·갱신
├── l2_driver/               L2 Driver (부품 단위, 레지스터·핀 번호 없음)
│   ├── pio.c/h              E84 PIO 입출력, 신호 극성
│   └── hcsr04.c/h           HC-SR04 측정, 거리 계산
├── l1_bsp/                  L1 BSP
│   ├── bsp*.h               인터페이스 (MCU·보드 무관) : bsp, bsp_tick, bsp_gpio, bsp_icap, bsp_wdg
│   ├── chip/stm32f411/      MCU 구현 : 클럭, SysTick, GPIO, 입력캡처+ISR, IWDG, 시작 코드, 링커 스크립트
│   │   └── cmsis/           ST/ARM CMSIS 레지스터 정의
│   └── board/nucleo_f411re/ 보드 설정 : board.h(클럭·타이머·워치독), board_gpio.c(핀 배치표)
└── common/                  모든 계층 공통 (하드웨어 독립·무의존·무상태) : com_time.h
```

## 계층 규칙

1. 호출은 위 → 아래 방향만 (L4 → L3 → L2 → L1). 아래 계층은 위 계층을 모른다.
2. 레지스터 접근(`stm32f4xx.h`)은 `l1_bsp/chip/`, `l1_bsp/board/` 안에서만 한다.
3. ISR(`TIMx_IRQHandler`, `SysTick_Handler`)은 L1 안에 두고, 상위 계층은 결과만 조회한다.
4. 같은 계층의 서비스끼리는 직접 참조하지 않고 L4(`lp_app.c`)에서 연결한다.
5. 소스 파일 이름은 폴더와 관계없이 전체에서 겹치지 않아야 한다. (.o가 한 폴더에 생성됨)

`make check` (Git Bash 등 grep이 있는 셸) : 규칙 2 위반 include 검사.

## 보드·MCU가 바뀔 때 수정 범위

| 바뀌는 것 | 수정할 곳 |
|---|---|
| 같은 STM32F411, 배선만 다름 | `l1_bsp/board/<새보드>/` 추가 후 `make BOARD=<새보드>` |
| 입력캡처 타이머 변경 (예: TIM4 → TIM3) | `board.h`의 `BOARD_US_ECHO_*`, `board_gpio.c`의 ECHO 핀 AF |
| MCU 계열 변경 | `l1_bsp/chip/<새MCU>/`를 같은 `bsp*.h` 인터페이스로 작성, `make CHIP=<새MCU>` |
| 센서 교체 | `l2_driver/` 해당 파일 |
| E84 타임아웃·규격 | `l3_service/e84.h`, `e84.c` |
| 장비 동작 정책 | `l4_app/lp_app.c` |

## 빌드

VS Code 작업(Ctrl+Shift+B) 또는 `make`, 업로드 `make run`.
