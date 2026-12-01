# Tool information
TOOL_DIR		= C:\arm-gnu-toolchain-15.2.rel1-mingw-w64-i686-arm-none-eabi
VERSION			= 15.2.1
TARGET			= arm-none-eabi

# Target selection
#   CHIP  : l1_bsp/chip/<CHIP>/   MCU 종속 코드 (시작 코드, 레지스터 제어, CMSIS, 링커 스크립트)
#   BOARD : l1_bsp/board/<BOARD>/ 보드 종속 설정 (핀 배치, 클럭·타이머 배정)
#   보드만 바뀌면 BOARD 폴더를 새로 만들고 make BOARD=<새 보드>
CHIP			?= stm32f411
BOARD			?= nucleo_f411re
CHIP_DEFINE		= -DSTM32F411xE
CHIP_DIR		= l1_bsp/chip/$(CHIP)
BOARD_DIR		= l1_bsp/board/$(BOARD)

# Project name & Link script
OUT_FILE_NAME 	= rom_0x08000000
LDS_FILE_NAME	= $(CHIP_DIR)/rom_0x08000000.lds

# Compiler & Linker Option, Cortex-M4 & FPU(hard-float)
CFLAGS  		= -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard $(CHIP_DEFINE) 
CFLAGS 			+= -std=gnu99 -O3 -Wall -g -c -fno-builtin -funsigned-char -fno-strict-aliasing -fno-common
LDFLAGS 		= -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
LDFLAGS    		+= --specs=nano.specs --specs=nosys.specs -u _printf_float -u _scanf_float -nostartfiles -ffreestanding
LDFLAGS    		+= -Wl,-Map=$(OUT_FILE_NAME).map -Wl,--cref -Wl,-EL -T $(LDS_FILE_NAME)

# Output File definition
OUT_BIN_FILE	= $(OUT_FILE_NAME).bin
OUT_ELF_FILE	= $(OUT_FILE_NAME).elf
OUT_MAP_FILE	= $(OUT_FILE_NAME).map
OUT_DUMP_FILE	= $(OUT_FILE_NAME).dmp

# Tool setting
AS				= "$(TOOL_DIR)/bin/$(TARGET)-as"
CC				= "$(TOOL_DIR)/bin/$(TARGET)-gcc"
LD 				= "$(TOOL_DIR)/bin/$(TARGET)-ld"
OBJCOPY			= "$(TOOL_DIR)/bin/$(TARGET)-objcopy"
OBJDUMP			= "$(TOOL_DIR)/bin/$(TARGET)-objdump"

# Source & Header File (Load Port : 계층별 폴더)
#   l4_app                : L4 Application (main, lp_app)
#   l3_service            : L3 Service     (e84, loadport, system)
#   l2_driver             : L2 Driver      (pio, hcsr04)
#   l1_bsp                : L1 BSP 인터페이스 헤더 (MCU·보드 무관)
#   l1_bsp/chip/<CHIP>    : L1 BSP MCU 구현 (bsp, clock, tick, gpio, icap, wdg, crt0, runtime)
#   l1_bsp/chip/<CHIP>/cmsis : ST/ARM CMSIS (레지스터 정의)
#   l1_bsp/board/<BOARD>  : L1 BSP 보드 설정 (board.h, board_gpio.c)
#   common                : 공통 (하드웨어 독립, 무상태)
# 오브젝트(.o)는 기존과 같이 이 폴더에 생성된다. (링커 스크립트의 crt0.o 지정 유지)
# .o 이름이 폴더와 관계없이 같아지므로 소스 파일 이름은 전체에서 겹치지 않아야 한다.
SRC_DIRS		= l4_app l3_service l2_driver l1_bsp $(CHIP_DIR) $(CHIP_DIR)/cmsis $(BOARD_DIR) common
CSRC 			= $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.c))
ASRC 			= $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.s))
HEADER 			= $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.h))
OBJS    		= $(notdir $(CSRC:.c=.o)) $(notdir $(ASRC:.s=.o))
DUMP 			= $(wildcard *.txt)

# Library and include folder
C_DIR			= $(TOOL_DIR)/$(TARGET)
GCC_DIR			= $(TOOL_DIR)/lib/gcc/$(TARGET)/$(VERSION)
LIB_OPTION		= -L "$(C_DIR)/lib/thumb2" -L "$(GCC_DIR)/thumb2" -lc -lgcc
INCLUDE			= -nostdinc $(addprefix -I,$(SRC_DIRS)) -I "$(C_DIR)/include" -I "$(GCC_DIR)/include" 

all : $(OUT_BIN_FILE)

$(OUT_BIN_FILE): $(OUT_ELF_FILE)
	$(OBJCOPY) $(OUT_ELF_FILE) $(OUT_BIN_FILE) -O binary
	$(OBJDUMP) -x -D .\$(OUT_ELF_FILE) > .\__dump.txt
	$(OBJDUMP) -x -D -S .\$(OUT_ELF_FILE) > .\__dump_all.txt

$(OUT_FILE_NAME).elf: $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) $(LIB_OPTION) -o $@

$(OBJS): $(ASRC) $(CSRC) $(HEADER)
	$(CC) $(ASRC) $(CSRC) $(INCLUDE) $(CFLAGS) 

clean :
	rm -f $(OUT_BIN_FILE)
	rm -f $(OUT_ELF_FILE)
	rm -f $(OUT_MAP_FILE)
	rm -f $(OBJS)
	rm -f $(DUMP)

# 계층 규칙 검사 (Git Bash 등 grep이 있는 셸에서 실행)
#   L2 이상(l2_driver, l3_service, l4_app)과 common은 레지스터·chip·board 헤더를 include하면 안 된다.
LAYER_UPPER_DIRS	= l2_driver l3_service l4_app common l1_bsp/*.h
LAYER_BAN_PATTERN	= \#include *"(stm32f4xx|stm32f411xe|core_cm4|chip|board|device_driver)\.h"
check :
	@! grep -rnE '$(LAYER_BAN_PATTERN)' $(LAYER_UPPER_DIRS) || (echo "LAYER RULE VIOLATION" && false)
	@echo "layer check OK"

run: # for STM32CubeProgrammer
	STM32_Programmer_CLI.exe -c port=SWD -w ./rom_0x08000000.elf -v -rst -q