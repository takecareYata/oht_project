/**
 * @file    lp_app.h
 * @brief   [L4 Application] Load Port 동작 시나리오
 * @details CSC : Load Port
 *          L3 서비스(E84 프로토콜, FOUP 감지, Fault·Watchdog)를 연결하고 주기 순서를 정한다.
 */
#ifndef LP_APP_H
#define LP_APP_H

void Lp_App_Init(void);
void Lp_App_Run(void);

#endif /* LP_APP_H */
