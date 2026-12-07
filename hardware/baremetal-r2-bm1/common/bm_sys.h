/*
 * bm_sys.h - Clock, 1 ms tick, boot session and fault trap (bare-metal).
 */
#ifndef BM_SYS_H
#define BM_SYS_H

#include <stdint.h>

void sys_init_clock(void);   /* HSE 8 MHz -> PLL 72 MHz, APB1 36 MHz, APB2 72 MHz */
void sys_init_tick(void);    /* SysTick 1 kHz */
void sys_init_session(void); /* boot counter in backup registers */
uint32_t millis(void);
void delay_ms(uint32_t ms);
uint8_t sys_session(void);
uint32_t sys_reset_flags(void);
void sys_loop_begin(void);
void sys_loop_end(void);
uint32_t sys_loop_max_ms(void);
void sys_force_safe_outputs(void); /* provided by each ECU */
void sys_trap(void);

#endif
