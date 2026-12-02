# OHT LoadPort — STM32F411RE 베어메탈 펌웨어

STM32①은 12V Z축 리니어 액추에이터 2개(L298N 두 채널, 함께 구동)와 28BYJ-48 스텝모터 집게(ULN2003)를, STM32②는 X축 바이폴라 스텝모터(TB6600 STEP/DIR 드라이버)를 담당합니다. CMSIS 레지스터 정의를 사용하며 HAL/LL 및 RTOS는 사용하지 않습니다. 두 보드 모두 SPI Slave이고 Jetson이 전체 공정을 조정합니다.

**벤치 검증 현황** (현재 구성·남은 과제: `BENCH_GUIDE.md`, 문제 해결 기록: `TROUBLESHOOTING.md`)
- 완료: 아래 핀맵으로 두 보드 다운로드, Jetson과 SPI 100 kHz 통신, Z 하강·상승, X 이동.
- 완료: SCK 배선 정리(직렬 저항 없음), MISO 보드별 330 Ω 직렬 저항 추가 후 동작 재검증.
- 완료: X 이동 거리·방향을 조그 도구(`tools/jetson_x_jog.c`)로 보정하고 A/B 센서를 설치.
- 남음: Z 상·하단 센서와 집게 KW-10R 스위치 2개 설치 후 PICK/PLACE 전체 검증, SPI 1 MHz 재검증.

## 빌드

필수 도구: `arm-none-eabi-gcc`, GNU Make, Python 3. 호스트 테스트에는 별도 PC용 `gcc`가 필요합니다.

```sh
make both
make test
```

- `build/board1/firmware.elf`, `.bin`: Z축·집게
- `build/board2/firmware.elf`, `.bin`: X축
- `make BOARD=1`, `make BOARD=2`: 개별 빌드
- **Z 백도어(벤치 전용)**: Z 상·하단 센서와 집게 스위치 없이 PICK/PLACE를 돌립니다(가상 센서 입력). 실제 위치는 확인하지 않으므로 액추에이터 내장 리밋이 필요합니다. 상태 LED가 100 ms로 빠르게 깜빡입니다.
  - `make BOARD=1 Z_TIMED=2` → `build/board1_zbutton/`: Nucleo 파란 버튼(B1, PC13)을 누르면 진행 중인 단계(Z 상승/하강 도착, 집게 닫기 접촉)를 완료로 넘깁니다. 집게 열기는 스텝 0에서 스스로 끝납니다. Z 15초, 집게 닫기 1024스텝/3초 제한은 그대로입니다.
  - `make BOARD=2 X_STATION=1` → `build/board2_xstation/`: **X 정거장 백도어**(원점 방식은 자동으로 0 = 전원 인가 시 A로 가정). X에 A/B 센서가 없어도 원점이 잡혀 있고 정지 상태에서 스텝 위치가 정확히 A(0) 또는 B(`CONFIG_X_TRAVEL_STEPS`)이면 relay bit2(유효 정거장)를 켭니다. 이 비트가 없으면 Z의 PICK/PLACE가 INTERLOCK으로 거부되므로, 센서 없이 전체 시퀀스를 돌릴 때는 Z 백도어와 함께 사용합니다. 오픈루프라 탈조는 감지하지 못합니다.
  - `make BOARD=1 Z_TIMED=1` → `build/board1_ztimed/`: Z 상승 `CONFIG_Z_UP_MS`/하강 `CONFIG_Z_DOWN_MS` 구동 시간, 집게 닫기 `CONFIG_GRIP_CLOSE_STEPS` 스텝을 도착/접촉으로 간주합니다. B1 버튼도 동작합니다.
- X 원점 방식 `X_HOME` (보드2): 기본 1 = A/B 센서로 원점 탐색. `make BOARD=2 X_HOME=0` → `build/board2_xhome0/`: 센서 없이 전원 인가 위치를 A로 가정. `X_HOME=2` → `build/board2_xhome2/`: 센서 없는 조그 시험용(탐색도 가속).
- 다운로드: `make BOARD=1 flash` / `make BOARD=2 flash` (STM32CubeProgrammer CLI, ST-Link 두 개면 `STLINK_SN=<SN>`). 또는 해당 ELF/BIN을 0x08000000에 직접 기록합니다.

HSI 16 MHz, Flash 512 KiB, RAM 128 KiB 기준입니다. PLL/FPU 설정은 사용하지 않습니다. ST 공식 GCC용 `firmware/vendor/startup_stm32f411xe.s`가 벡터 테이블과 data/bss 초기화를 담당합니다. IWDG는 약 1초(LSI 편차 있음)이며 슈퍼루프 완료마다 갱신합니다.

시작 순서는 `Reset_Handler → SystemInit → data 복사/bss 초기화 → __libc_init_array → main`입니다. `firmware/startup/system.c`는 프로젝트용 SystemInit(VTOR 설정, 리셋 기본 HSI 유지)과 Newlib의 `_init` 훅을 제공합니다. SystemInit은 RAM 초기화 전에 호출되므로 전역 변수에 접근하지 않습니다. 링커 스크립트는 런타임 초기화 배열을 보존합니다. SysTick·TIM1_UP_TIM10(X 스텝 펄스)·EXTI15_10(SPI NSS) ISR은 ST의 weak 핸들러를 C 함수로 대체합니다. NMI/HardFault/MemManage/BusFault/UsageFault는 브리지 출력 억제 후 리셋하며, 나머지 미구현 인터럽트는 공식 Default_Handler의 무한 루프에 진입합니다(IWDG가 이미 시작됐다면 이후 watchdog 리셋).

## 계층과 파일

계층은 **"무엇을 알고 무엇을 모르는가"**로 정합니다. 호출은 위에서 아래로만 하고, 아래 계층이 위에 알려야 할 때는 위에서 등록한 함수(콜백)를 부릅니다. 각 파일 머리 주석에 그 계층인 이유를 한 줄로 적었습니다.

### 전체 구조

```
 실행        main.c ─▶ controller.c        메인 루프. 모든 계층의 Init/Update 호출 허용
 ════════════════════════════════════════════════════════════════════════════
 L4 app      interlock.c    pick.c [Z]    axis.c [X]
             안다: remote/relay 비트 의미, 기능 조합, 시퀀스, 명령 접수
 ────────────────────────────────────────────────────────────────────────────
 L3 service  zlift.c [Z]  gripper.c [Z]  xmotion.c [X]  │  comm.c  status.c  position.c
             └──────── 축 기능 하나 ─────────────────┘  │  └─ 통신 · 상태 보고 · 진단 ─┘
             안다: 자기 보드 안의 기능 하나      모른다: 상대 보드 상태, 시퀀스
 ────────────────────────────────────────────────────────────────────────────
 L2 driver   linact.c [Z]  gripstep.c [Z]  stepper.c [X]  │  sensor.c  timer.c
             안다: 부품 하나 (L298N, ULN2003, TB6600)  모른다: 어느 축·용도인지
 ────────────────────────────────────────────────────────────────────────────
 L1 bsp      bsp.c (핀 · TIM1 · SysTick · IWDG · LED)    spislave.c (SPI2 · DMA)
             안다: 레지스터, 핀, 인터럽트       모른다: 프레임 내용, 모터 동작 규칙
 ════════════════════════════════════════════════════════════════════════════
 시작/벤더   startup/system.c   vendor/startup_stm32f411xe.s   linker/stm32f411re.ld

 호출 방향   위 ─▶ 아래만 허용
 콜백 (↑)    bsp.c  TIM1 인터럽트  ···▶ stepper_Set_Tick()       (stepper가 부팅 시 등록)
             comm.c 새 명령 접수   ···▶ controller_Get_Receipt() (controller가 부팅 시 등록)
```

### 보드별로 실제 쓰이는 모듈

같은 소스를 `BOARD=1/2`로 빌드합니다. 다른 보드 모듈은 링크할 때 제거됩니다.

```
             보드1 (Z축 · 집게)                     보드2 (X축)
 L4    pick ──▶ interlock                     axis ──▶ interlock
 L3    zlift   gripper   comm status position   xmotion   comm status position
 L2    linact  gripstep  sensor timer           stepper   sensor timer
 L1    bsp  spislave                            bsp  spislave
```

### 모듈별 의존 (부르는 하위 모듈)

| 계층 | 모듈 | 부르는 모듈 | 그 계층인 이유 |
|---|---|---|---|
| 실행 | `main.c` | bsp, stepper/linact/gripstep 초기화, controller, comm, interlock, spislave | 진입점 |
| 실행 | `app/controller.c` | pick/axis, interlock, comm, status, position, sensor, gripper, xmotion, bsp | 명령 접수 판정, ARM, 정지 우선순위. 메인 루프 |
| L4 | `app/interlock.c` | sensor, status, xmotion | remote 해석(동작 허용)과 relay 생성. 상대 보드 비트의 의미는 여기서만 다룸 |
| L4 | `app/pick.c` [Z] | zlift, gripper, interlock, sensor, status | 하강 → 개폐/파지 확인 → 상승 시퀀스 |
| L4 | `app/axis.c` [X] | xmotion, interlock | X 이동 + Z 상단 인터록 |
| L3 | `service/zlift.c` [Z] | linact, sensor, position, timer | Z축 하나: 도착, 출발 센서 이탈, 시간 초과 |
| L3 | `service/gripper.c` [Z] | gripstep, sensor, timer | 집게 하나: 스텝 이동, 접촉 스위치 |
| L3 | `service/xmotion.c` [X] | stepper, sensor, timer | X축 하나: 가감속, 원점, 시간 초과 |
| L3 | `service/comm.c` | spislave, status, position, sensor, timer | 통신 하나: CRC, seq, 링크. 접수 판정은 콜백, relay는 인자로 받음 |
| L3 | `service/status.c` | bsp(LED), timer | 상태 보고 값 보관, heartbeat |
| L3 | `service/position.c` | sensor, stepper, xmotion, timer | 진단용 위치. 남의 상태를 읽기만 함 |
| L2 | `driver/stepper.c` [X] | bsp | TB6600 펄스·방향 |
| L2 | `driver/linact.c` [Z] | bsp | L298N 방향·온오프 |
| L2 | `driver/gripstep.c` [Z] | bsp | ULN2003 하프스텝 패턴 |
| L2 | `driver/sensor.c` | bsp, timer | 입력 3개 디바운스 |
| L2 | `driver/timer.c` | — | SysTick → ms |
| L1 | `bsp/bsp.c` | — (콜백만) | 핀, 타이머, 클록, 워치독 |
| L1 | `bsp/spislave.c` | — | SPI2 + DMA 프레임 송수신 |

L2 시간 API `timer_Get_Tick_Ms()`는 `timer.c`의 SysTick 카운터에서 제공합니다. 보드별 설정은 `CONFIG_BOARD_ID` 컴파일 옵션으로 분리합니다. 미사용 함수는 링크 시 제거합니다.

| 헤더 | 내용 |
|---|---|
| `include/control.h` | 모든 공개 함수 선언, 상태·에러·명령 코드(Jetson 규약 값), **에러 처리 지도**(어느 모듈이 어떤 에러를 내고 어떻게 올라가는지) |
| `include/config.h` | 튜닝·설정 값(`CONFIG_*`), 빌드 옵션 |
| `include/macro.h` | 레지스터 비트 조작 매크로(`MACRO_SET_BIT`, `MACRO_WRITE_BLOCK` 등). bsp 계층에서만 사용 |

## 기본 핀맵 — 기존 연결과 반드시 대조

두 보드는 같은 핀 번호를 사용해도 물리적으로 별도 보드입니다. PA2/PA3(ST-Link VCP)와 PA13/PA14(SWD)는 사용하지 않습니다.

| 신호 | STM32① Z/집게 | STM32② X |
|---|---|---|
| Z: L298N IN1 | PA0 (Nucleo A0) | 미사용 (Low 유지) |
| Z: L298N IN2 | PA1 (Nucleo A1) | 미사용 (Low 유지) |
| Z: L298N ENA | PB0 / GPIO (Nucleo A3, High=구동) | 미사용 (Low 유지) |
| Z2: L298N IN3 | PA4 (Nucleo A2) | 미사용 (Low 유지) |
| Z2: L298N IN4 | PA6 (Nucleo D12) | 미사용 (Low 유지) |
| Z2: L298N ENB | PB1 / GPIO (Morpho CN10-24, High=구동) | 미사용 (Low 유지) |
| X: TB6600 PUL+ | — | PA8 / TIM1 CH1 (Nucleo D7) |
| X: TB6600 DIR+ | — | PA9 / GPIO (Nucleo D8) |
| X: TB6600 ENA+ | — | PC7 / GPIO (Nucleo D9, High=모터 해제, 미연결 가능) |
| TB6600 PUL− / DIR− / ENA− | — | STM32 GND |
| 센서 0 | PC0 (A5): Z 상단 | PC0 (A5): A/Home, 가리면 감지 |
| 센서 1 | PC1 (A4): Z 하단 | PC1 (A4): B/Load Port, 가리면 감지 |
| 집게 왼쪽 NO | PC2 (CN7-35) | 미사용 |
| 집게 왼쪽 NC | PC3 (CN7-37) | 미사용 |
| 집게 오른쪽 NO | PC5 (CN10-6) | 미사용 |
| 집게 오른쪽 NC | PC6 (CN10-4) | 미사용 |
| 집게 스위치 COM (각각) | GND (예: CN7-20 / CN7-22) | — |
| 집게 ULN2003 IN1 | PA8 (Nucleo D7) | — (X PUL) |
| 집게 ULN2003 IN2 | PA9 (Nucleo D8) | — (X DIR) |
| 집게 ULN2003 IN3 | PA10 (Nucleo D2) | 미사용 |
| 집게 ULN2003 IN4 | PB4 (Nucleo D5) | 미사용 |
| 상태 LED | PA5 | PA5 |
| SPI2 NSS | PB12 | PB12 |
| SPI2 SCK | PB13 | PB13 |
| SPI2 MISO | PB14 → 330 Ω 직렬 → 공유 MISO선 | PB14 → 330 Ω 직렬 → 공유 MISO선 |
| SPI2 MOSI | PB15 | PB15 |

X축: TB6600 A+/A−에 한 코일, B+/B−에 다른 코일을 연결합니다. 실제 모터 선 색은 빨강·초록·노랑·파랑이며, 코일 쌍은 저항 측정으로 확인하십시오(같은 코일 수 Ω). TB6600 VCC/GND에 모터 전원(DC 9~42V)을 연결하고, 신호 입력은 옵토 절연이므로 모터 전원 GND와 STM32 GND를 연결할 필요가 없습니다. 펌웨어는 PA8(TIM1 CH1 PWM)에 STEP 펄스, PA9에 DIR, PC7에 ENA(High=해제)를 출력합니다. DIP 스위치 마이크로스텝(SW1~3)은 `CONFIG_X_MICROSTEP`(기본 2)과 일치시키고, 전류(SW4~6)는 모터 정격 이하로 설정합니다. TB6600 입력은 5V 기준이므로 3.3V 직결이 불안정하면 74HCT 버퍼를 사용합니다. Z축 액추에이터 1은 L298N OUT1/OUT2, 액추에이터 2는 OUT3/OUT4입니다. 두 개는 항상 같은 명령으로 함께 움직이며, 액추에이터 2만 반대로 움직이면 OUT3/OUT4를 바꾸거나 `CONFIG_Z2_REVERSE`를 1로 둡니다. 채널당 연속 2A 이하로 쓰고 방열판을 답니다.

ENA/ENB를 MCU로 제어할 채널은 모듈의 해당 enable 점퍼를 제거해야 합니다. 리셋 중 구동 방지를 위해 enable에 외부 풀다운을 사용하십시오. Z 모터 전원은 확인된 12V를 사용하고, ULN2003 보드와 28BYJ-48은 5V(모터 약 240 mA)로 공급하고 12V를 연결하지 않습니다. ULN2003 GND는 STM32 GND와 공유합니다. 비절연 신호는 MCU·드라이버 전원의 GND 기준을 공유합니다. 드라이버 모듈 5V 레귤레이터 점퍼는 모듈 사양에 따라 설정하며 Nucleo 전원과 임의로 병렬 연결하지 않습니다.

센서는 3.3V 입력 기준, 내부 풀업입니다. 극성과 사용 여부는 `config.h`의 `CONFIG_SENSOR_ACTIVE_LOW_MASK` / `CONFIG_SENSOR_USED_MASK`로 입력별로 정합니다. Z 보드 상·하단은 LOW = 비어 있음, HIGH = 가림(감지)이며 집게는 아래 NO/NC 조합으로 판단합니다. X 보드 A/B는 포토인터럽터(ES92B4: 3.3V–220Ω–A, K–GND, C–PC0/PC1, E–GND)이며 **가리면 HIGH = 감지**입니다. X 보드는 A(PC0)와 B(PC1)를 모두 사용합니다. 풀업 때문에 비어 있는 HIGH 감지 입력은 늘 감지로 읽히므로, 센서를 떼면 `CONFIG_SENSOR_USED_MASK`에서 그 비트를 0으로 둡니다(B만 떼면 `0x01U`). 집게 스위치 배선은 아래 KW-10R 절을 따릅니다. 전압 출력형 포토센서는 출력 전압을 확인하고 필요 시 레벨 변환합니다. 포토인터럽터를 차단하는 플래그가 실제로 이동부와 함께 움직여야 합니다. SPI NSS는 내부 풀업만 사용하고 Jetson에서 PB12로 점퍼 직결합니다. SCK는 직렬 저항 없이 짧게 배선해 두 보드로 분기하고, MISO는 보드마다 330 Ω 직렬 저항을 거쳐 공유선에 합칩니다(현재 배선: `BENCH_GUIDE.md` 1절).

## 동작과 튜닝

### 집게 KW-10R 롤러 스위치 2개

각 COM은 GND, 왼쪽 NO/NC는 PC2/PC3, 오른쪽 NO/NC는 PC5/PC6에 **개별 연결**합니다.
직렬 연결이 아닙니다. 4개 입력 모두 내부 풀업이며 스위치에 5V/12V를 공급하지 않습니다.
일반 빌드 `make BOARD=1 Z_TIMED=0`에서 사용합니다. 기존 PC2 단일 스위치 배선으로는 SENSOR 오류가 납니다.

| NO / NC 입력 | 해석 |
|---|---|
| HIGH / LOW | 해제 |
| LOW / HIGH | 눌림 |
| HIGH / HIGH 또는 LOW / LOW | 전환 중 또는 배선/접점 이상 |

정상 조합은 10ms 안정 후 반영합니다. 비정상 조합이 30ms(`CONFIG_GRIP_CONTACT_FAULT_MS`) 지속되면
SENSOR 오류로 Z와 집게를 정지하고 ARM을 해제합니다. 배선을 복구해도 새 ARM 전까지 고장을 유지합니다.
양쪽 모두 눌려야 파지 성공이며 SPI sensors bit2가 1입니다. 열림 확인은 양쪽 모두 해제되어야 합니다.
파지 후 한쪽이라도 해제되면 GRIP 오류입니다. SPI 24바이트 형식과 기존 끝 센서 bit0/1은 유지합니다.

COM 단선과 현재 닫혀 있는 접점 선의 단선을 검출할 수 있습니다. 현재 열려 있는 접점 선의 단선은
스위치가 전환되기 전까지 정상 상태와 구분되지 않습니다. 모든 배선 고장을 검출하는 회로는 아닙니다.
먼저 닿은 스위치가 과하게 눌리지 않도록 양쪽 기구 위치를 맞추십시오.
`Z_TIMED=1/2`는 센서 없는 벤치용으로 접점 이상 진단을 우회하며 가상 접촉을 허용합니다.
이 모드로 실제 파지 스위치/단선 검증을 하지 마십시오.

### 축 설정

`firmware/include/config.h`에서 방향 반전, 속도, 시간 제한, 집게 스텝 수를 수정합니다. 핀 배치는 `bsp.c`와 SPI 핀 설정은 `spislave.c`에 있습니다.

- X축: 스텝 수 위치 제어 + A/B 끝 센서. 2분할, 400펄스/회전. 2000 Hz에서 출발해 20 ms마다 40 Hz씩 약 1초 동안 4000 Hz까지 가속하고, 목표 펄스 전에 감속해 정확히 목표 펄스에서 정지합니다. `X_MOVE 0`은 위치 0(A), `X_MOVE 1`은 `CONFIG_X_TRAVEL_STEPS` = 59,200펄스(148회전, 조그 실측으로 보정, A→B 약 15 s)로 이동합니다. STOP 후에도 위치를 유지합니다. **기본 `CONFIG_X_HOME_MODE=1`**: 전원 인가 시 위치를 모르므로 첫 `RECOVER`(또는 `X_MOVE`)가 2000 Hz로 A(또는 B) 센서까지 탐색해 원점을 잡습니다. 탐색 거리가 TRAVEL의 110%를 넘으면 SENSOR 고장입니다. 어느 모드에서든 A/B 센서가 감지되면 즉시 정지하고 위치를 0/TRAVEL로 보정합니다. `CONFIG_X_HOME_MODE=0`(센서 없음, `X_HOME=0`)은 전원 인가 시 캐리지가 A에 있다고 가정합니다.
- Z축: L298N 두 채널 온/오프 제어(PB0 ENA·PB1 ENB High=구동, PWM 없음, 100% 속도). 액추에이터 2개를 함께 구동하며, 상·하단 센서는 하나만 보므로 두 액추에이터가 기구적으로 함께 움직여야 합니다. 상/하단 감지에서 정지. 상·하단 두 위치만 제어하므로 홈/Load Port 지지 높이를 맞춰야 합니다.
- 센서: 10 ms 안정 상태 후 반영. 펄스가 이보다 짧으면 감지하지 않으므로 플래그 폭과 이동 속도를 맞춰야 합니다.
- 이동 제한: Z 15초, X 30초(TIMEOUT). 출발 센서가 1.5초 이상 계속 감지되면 SENSOR. 두 끝 센서가 동시에 감지되면 SENSOR.
- 집게(28BYJ-48 + ULN2003): 하프스텝, 2 ms마다 1스텝(500스텝/s, 약 4096스텝/회전). **전원 인가 시 집게가 열린 상태(스텝 0)라고 가정**하므로 손으로 연 뒤 Z 보드 전원을 켭니다. 닫기는 양쪽 KW-10R이 모두 눌린 뒤 `CONFIG_GRIP_CONTACT_EXTRA_STEPS`(기본 20)만큼 더 진행하고, 이후 코일 전류를 유지합니다. 접촉 전 `CONFIG_GRIP_CLOSE_MAX_STEPS`(기본 1024, 미보정) 또는 3초 안에 미감지면 GRIP 오류이며, 추가 닫기 중 최대 스텝에 닿아도 GRIP 오류입니다. 열기는 스텝 0으로 복귀 후 스위치 해제를 확인합니다. 닫는 방향이 반대면 `CONFIG_GRIP_REVERSE`를 1로 바꿉니다.
- 닫기는 직전에 열기가 완료됐고 스위치가 풀려 있을 때만 시작합니다(아니면 GRIP). 열림 완료는 스텝 0 복귀 + 스위치 해제이며 실제 각도 피드백은 없습니다.
- `PICK`: 하강 → 지지면에서 열림/스위치 해제 확인 → 닫기/접촉 → 상승. `PLACE`: 파지 상태 확인 → 하강 → 열림 → 상승.
- 파지 후 스위치가 해제되면 파지 상실 오류를 발생시킵니다. 리미트 스위치는 접촉 확인이지 파지력 보증이 아닙니다.
- STOP/오류는 진행 명령을 취소하고 ARM을 해제합니다. 새 ARM 이후에도 이전 명령은 재개하지 않습니다. 새 명령 번호로 명시적으로 시작해야 합니다.
- X STOP 기본값은 코일 출력 해제입니다. 필요하면 온도/전류 확인 후 `CONFIG_X_HOLD_ON_STOP`을 변경합니다. Z STOP은 ENA Low, IN1=IN2=Low로 출력을 끄며 기계적 제동을 보장하지 않습니다.
- 집게는 파지 접촉이 확인된 뒤 이동 중에도 마지막 스텝 패턴의 코일 전류를 유지해 닫힘 토크를 유지합니다. STOP·오류·열림 완료 시에는 즉시 코일 전류를 끕니다. 스텝 위치는 STOP 후에도 유지되지만 리셋 시 0(열림)으로 초기화되므로, 리셋 전 집게가 닫혀 있었다면 손으로 연 뒤 재가동합니다.

## SPI 프로토콜 v2 — 24바이트

첨부한 24바이트 규약을 구현합니다. 기존 16바이트 v1 및 28바이트 제안과 호환되지 않습니다. 상세 필드 정의는 `jetson_STM32_v5_24바이트_제안.md`를 참조하십시오. 이 저장소에는 TSspi/TScontrol 소스가 없으므로 Jetson 태스크·큐·FSM 변경은 포함하지 않습니다. `tools/protocol.py`는 v2 참조 코덱이고, `tools/jetson_*.c`는 Jetson에서 빌드해 쓰는 벤치 도구(`jetson_xz_bench` X·Z 시퀀스, `jetson_x_jog` X 조그·거리 측정, `jetson_z_test`, `jetson_start_test`)입니다.

| 대상 | 빌드 | wire axis | Jetson CS/장치 |
|---|---|---|---|
| Z·집게 STM32① | BOARD=1 | 2 | CS1, /dev/spidev0.1 |
| X STM32② | BOARD=2 | 1 | CS0, /dev/spidev0.0 |

SPI2 slave, mode 0 (CPOL=0, CPHA=0), MSB first, 8 bit/word. 모든 다중 바이트 정수와 CRC는 **big endian**입니다. **운용 SCK는 100 kHz**(벤치 도구 기본값)이며 1 MHz는 재검증 전입니다. MISO는 두 보드가 공유하므로 STM이 CS LOW 동안에만 PB14를 출력으로 켜고, 보드마다 330 Ω 직렬 저항으로 전환 순간의 충돌 전류를 제한합니다. 출력을 켜는 시점이 늦어 응답 앞 3바이트(`5A 02 axis`)가 깨질 수 있어 Jetson 도구는 이 고정값을 복원한 뒤 CRC로 판정합니다. CS LOW 한 번에 정확히 24바이트, 프레임 사이 CS HIGH 최소 1 ms를 사용합니다. RX DMA1 Stream3/Channel0, TX DMA1 Stream4/Channel0이며 DMA/게시/완료 버퍼를 분리합니다. NSS 상승에서 길이·overrun·DMA 오류를 검사하여 TRANSPORT 고장으로 정지합니다.

요청과 동시에 받은 응답은 버리고 1 ms 후 NOP로 읽습니다. DMA TX 버퍼가 앞선 CS 상승에서 준비되므로 첫 NOP에는 이전 응답이 나올 수 있습니다. 작업을 재전송하지 말고 500 ms 안에서 NOP로 ack_seq를 확인하십시오. 축별 100 ms 조회, 모든 요청에 최신 remote를 사용합니다.

| 요청 오프셋 | 내용 |
|---|---|
| 0..3 | A5, version=2, axis, cmd |
| 4..7 | seq uint16, arg, remote |
| 8..11 | target int32, 현재 0 |
| 12..21 | option/reserved, 모두 0 |
| 22..23 | CRC-16/CCITT-FALSE, 바이트 0..21 대상 |

| 응답 오프셋 | 내용 |
|---|---|
| 0..3 | 5A, version=2, axis, state |
| 4..7 | ack_seq uint16, receipt, fault |
| 8..9 | sensors, relay(bit0..2)/stage(bit3..6)/link(bit7) |
| 10..11 | op_seq uint16 |
| 12..16 | position int32 (‰), pos_src |
| 17 | reserved=0 |
| 18..19 | heartbeat uint16, 메인 루프에서 100 ms마다 증가 |
| 20..21 | reserved=0 |
| 22..23 | CRC |

state: UNKNOWN=0, IDLE=1, MOVING=2, COMPLETE=3, FAULT=4. 내부 C 이름 STOPPED/BUSY/DONE/ERROR도 이 값을 사용합니다. 오류: OK=0, STOP=1, LINK=2, SENSOR=3, TIMEOUT=4, INTERLOCK=5, GRIP=6, BUSY=7, COMMAND=8, SEQUENCE=9, TRANSPORT=10. BUSY/COMMAND/SEQUENCE는 receipt에만 기록합니다.

외부 명령: NOP=0, ARM=1, STOP=2, RECOVER=3, X_MOVE=16(arg=0/1), PICK=36, PLACE=37. 기존 Z_UP/Z_DOWN/OPEN/CLOSE는 내부 코드일 뿐 SPI에서 수락하지 않습니다. 잘못된 cmd/arg/target은 COMMAND로 거부합니다. header/axis/CRC/option/reserved 오류는 폐기하고 링크를 갱신하지 않습니다(이유별 개수는 진단 변수 `stCommDiag`에 집계). NOP는 seq/arg/target=0만 유효합니다.

STOP은 seq·MOVING 검사를 우회하여 정지하고 ARM을 해제합니다. 잘못된 STOP arg/target도 출력은 정지시키되 receipt=COMMAND를 보고합니다. 정상 STOP은 UNKNOWN/fault=STOP, 기존 FAULT에서는 최초 fault와 stage를 유지합니다. ARM 성공만 고장을 해제합니다. 부팅은 UNKNOWN/fault=0/stage=BOOT(15), ARM 성공 후 IDLE/stage=NONE입니다.

새 seq는 16비트 차이 1..32767이며 65535 다음은 1입니다. 동일 seq/cmd/arg/target은 재실행하지 않습니다. 거부된 새 요청도 번호를 소비하고 STOP도 이력을 갱신합니다. op_seq는 수락한 작업에만 기록하고 ARM/STOP/NOP에는 유지합니다. 완료는 센서 확인 후에만 보고하며 다음 작업까지 유지합니다.

X 이동/RECOVER는 remote bit0(Z 상단), Z RECOVER는 bit1(X 정지), PICK/PLACE는 bit1+bit2(X 유효 정거장)가 필요합니다. 동작 중 조건 상실 시 INTERLOCK 정지합니다. Z RECOVER는 집게를 열지 않습니다. Z relay bit0은 상단 센서 및 비이동, X bit1은 비이동, bit2는 유효 끝 센서를 나타냅니다.

Jetson은 X 요청 remote=최신 Z relay & 1, Z 요청 remote=최신 X relay & 6을 사용하고 상대 응답이 300 ms보다 오래되면 0을 넣어야 합니다. ARM 중 유효 요청이 500 ms 없으면 LINK 정지합니다. NOP 횟수는 heartbeat에 영향을 주지 않습니다.

위치 표시(0..1000)는 진단용입니다. 단, X축 이동 완료는 스텝 카운터(펄스 수)로 판정합니다. 끝 센서는 pos_src=2, 0/1000; 이후 X 스텝/Z 시간 추정은 pos_src=1, 1..999; 끝 센서 미확인/모순은 pos_src=0입니다. `CONFIG_X_TRAVEL_STEPS`는 조그 실측으로 보정한 59,200펄스입니다. `CONFIG_Z_TRAVEL_MS=10000`(Z 위치 표시용)은 **미보정 초기값**이므로 실측값으로 수정하십시오. Z축 완료와 인터락에는 위치를 사용하지 않습니다.

CRC C 참조: `firmware/service/comm.c`의 `comm_Get_Crc()`, 123456789 → 0x29B1. 고정 시험 벡터: `tests/protocol_vectors.json`.

```sh
python tools/protocol.py 2 arm --seq 1
python tools/protocol.py 2 recover --seq 2 --remote 2
python tools/protocol.py 1 x_move --seq 2 --arg 1 --remote 1
python tools/protocol.py 1 nop
```

## 시작 순서와 검증 범위

1. 핀맵, 입력 극성, 모터 방향, 집게 기구 범위를 실제 배선과 맞춥니다.
2. 부팅 후 25 ms 이상 기다리고 두 보드에 NOP를 시작합니다. 부팅 직후에는 모터/집게 출력이 비활성입니다.
3. 실제 상태로 원격 비트를 갱신하면서 양축 NOP로 ack_seq 동기화 → STOP → ARM → Z RECOVER 완료 → X RECOVER 완료(A 센서 탐색으로 원점 설정) 순서로 기준 위치를 잡습니다. Z가 움직이는 동안 X 이동 명령을 보내지 않습니다.
4. 홈에서 PICK 완료와 Z 상단을 확인한 뒤 X_MOVE(B), 도착 후 PLACE를 실행합니다.
5. 구동 중 STOP, 통신 중단, 센서 미검출, 스위치 미접촉을 시험합니다. 실제 SPI 프레임 경계·타이머 파형·정지 거리·하중 유지도 실측해야 합니다.

호스트 테스트는 실제 app/service/driver 코드를 링크하고 GPIO·시간·SPI transport만 대체합니다. 센서 도착, STOP/ARM, 통신 단절, 인터록 상실, 센서 모순, 이동/출발 이탈 타임아웃, 중복 명령, CRC, BUSY 거부, transport 오류, tick wrap, 디바운스, PICK/PLACE, 파지 실패·상실을 확인합니다. DMA/NVIC/전기적 특성은 이 테스트로 검증되지 않습니다.

## 진단 (ST-Link로 읽기, 프로토콜 영향 없음)

| 변수 | 위치 | 내용 |
|---|---|---|
| `stSpislaveDiag` | `bsp/spislave.c` | SPI 프레임 수, 길이·DMA 오류, CS 글리치, 마지막 수신 원시 바이트 |
| `stCommDiag` | `service/comm.c` | 버려진 요청 프레임 수: CRC / 헤더 / 예약 바이트 / NOP 형식 |
| `stBspDiag` | `bsp/bsp.c` | 직전 리셋 원인: 전원 / 전압 저하 / 리셋 핀 / 워치독 / CPU 예외 |

동작 중인 보드에 리셋 없이 붙는 방법과 필드 해석은 `BENCH_GUIDE.md` 6절을 보십시오.

## 코딩 규칙과 외부 코드

MISRA C:2012를 고려한 명명 규칙을 따릅니다.

| 대상 | 규칙 | 예 |
|---|---|---|
| 함수 | `파일명_Init/Get/Set_기능`, 단어는 `_`로 구분, 각 단어 첫 글자 대문자 | `xmotion_Set_Target` |
| 전역 변수 | 파일명 + 변수명 (camelCase) | `pickState`, `commLastSeq` |
| 구조체 변수 / 포인터 | `st` / `p_st` 접두어 | `stCommCommand`, `p_stCommand` |
| 매크로 | 파일명 + 매크로명, 전부 대문자 | `CONFIG_X_STEP_HZ`, `MACRO_SET_BIT` |
| 타입 | 파일명 + 타입명, 소문자 시작. enum `_e`, 구조체 `_s`(태그 동일) | `controlState_e`, `controlCommand_s` |
| enum 값 | 타입명에서 `_e`를 빼고 대문자 + `_` 구분 | `CONTROL_STATE_IDLE` |

`main`, CMSIS ISR/Reset 벡터 이름, `SystemInit`, `SystemCoreClock`, Newlib `_init`, CMSIS 레지스터 구조체 포인터(`GPIO_TypeDef *`)는 연동상 예외입니다. 응답 바이트로 나가는 state·fault 값은 enum에 숫자를 모두 명시하고 `_Static_assert`로 고정해, 값이 바뀌면 빌드가 실패합니다.

고정 크기 버퍼/명시적 상태/시간 wrap 처리/동적 할당 배제 구조이나 **MISRA 정적 분석과 정식 준수 판정은 수행하지 않았습니다.** 하드웨어 주소/포인터 변환과 외부 CMSIS·어셈블리 코드 등은 별도 deviation 검토 대상입니다.

공식 CMSIS 헤더와 수정하지 않은 ST GCC 시작 파일을 `firmware/vendor`에 포함했습니다. ST cmsis-device-f4 v2.6.10과 ARM CMSIS_5 5.9.0을 사용하며 각각의 라이선스를 동봉했습니다. 재다운로드는 `python tools/fetch_cmsis.py`입니다.

참조:
- ST STM32F411 RM0383: https://www.st.com/resource/en/reference_manual/dm00119316.pdf
- ST L298 데이터시트: https://www.st.com/resource/en/datasheet/l298.pdf
- ST CMSIS: https://github.com/STMicroelectronics/cmsis-device-f4/tree/v2.6.10
- ARM CMSIS: https://github.com/ARM-software/CMSIS_5/tree/5.9.0
