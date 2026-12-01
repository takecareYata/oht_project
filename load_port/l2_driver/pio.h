/**
 * @file    pio.h
 * @brief   [L2 Driver] E84 PIO 입출력 드라이버
 * @details CSC : Load Port / CSU : E84 Passive
 *          입력 5개 (OHT Active -> Load Port), 출력 5개 (Load Port -> OHT Active)
 *          실제 핀 배치는 l1_bsp/board/<보드>/board_gpio.c 참고.
 *          신호 극성(Active-High)은 이 드라이버(pio.c)에서만 처리한다.
 */
#ifndef PIO_H
#define PIO_H

#include <stdint.h>
#include <stdbool.h>

/* 입력 비트 */
#define PIO_IN_VALID        (0x01U)
#define PIO_IN_CS_0         (0x02U)
#define PIO_IN_TR_REQ       (0x04U)
#define PIO_IN_BUSY         (0x08U)
#define PIO_IN_COMPT        (0x10U)

/* 출력 비트 */
#define PIO_OUT_L_REQ       (0x01U)
#define PIO_OUT_U_REQ       (0x02U)
#define PIO_OUT_READY       (0x04U)
#define PIO_OUT_HO_AVBL     (0x08U)
#define PIO_OUT_ES          (0x10U)
#define PIO_OUT_ALL         (0x1FU)

void    Pio_Init_Output(void);
uint8_t Pio_Get_Input(void);
void    Pio_Set_Output(uint8_t outMask, bool on);
uint8_t Pio_Get_Output(void);

#endif /* PIO_H */
