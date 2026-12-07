/*
 * bm_reg.h - Minimal STM32F103C8 register map for the bare-metal baseline.
 *
 * Only the peripherals used by the three ECUs are described. Offsets follow
 * RM0008 (STM32F101/F102/F103 reference manual).
 */
#ifndef BM_REG_H
#define BM_REG_H

#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define REG16(addr) (*(volatile uint16_t *)(addr))

/* ---------------- Core peripherals ---------------- */
typedef struct
{
    volatile uint32_t CTRL, LOAD, VAL, CALIB;
} SysTick_Regs;
#define SYSTICK ((SysTick_Regs *)0xE000E010UL)

#define NVIC_ISER(n) REG32(0xE000E100UL + 4UL * (n))
#define NVIC_ICPR(n) REG32(0xE000E280UL + 4UL * (n))
#define NVIC_IPR8(irq) (*(volatile uint8_t *)(0xE000E400UL + (irq)))

/* ---------------- RCC / FLASH ---------------- */
typedef struct
{
    volatile uint32_t CR, CFGR, CIR, APB2RSTR, APB1RSTR, AHBENR, APB2ENR, APB1ENR, BDCR, CSR;
} RCC_Regs;
#define RCC ((RCC_Regs *)0x40021000UL)
#define FLASH_ACR REG32(0x40022000UL)

/* ---------------- GPIO / AFIO ---------------- */
typedef struct
{
    volatile uint32_t CRL, CRH, IDR, ODR, BSRR, BRR, LCKR;
} GPIO_Regs;
#define GPIOA ((GPIO_Regs *)0x40010800UL)
#define GPIOB ((GPIO_Regs *)0x40010C00UL)
#define AFIO_MAPR REG32(0x40010004UL)

/* ---------------- USART2 ---------------- */
typedef struct
{
    volatile uint32_t SR, DR, BRR, CR1, CR2, CR3, GTPR;
} USART_Regs;
#define USART2 ((USART_Regs *)0x40004400UL)
#define USART2_IRQ 38U

/* ---------------- ADC1 ---------------- */
typedef struct
{
    volatile uint32_t SR, CR1, CR2, SMPR1, SMPR2, JOFR[4], HTR, LTR, SQR1, SQR2, SQR3, JSQR,
        JDR[4], DR;
} ADC_Regs;
#define ADC1 ((ADC_Regs *)0x40012400UL)

/* ---------------- I2C1 ---------------- */
typedef struct
{
    volatile uint32_t CR1, CR2, OAR1, OAR2, DR, SR1, SR2, CCR, TRISE;
} I2C_Regs;
#define I2C1 ((I2C_Regs *)0x40005400UL)

/* ---------------- Timers ---------------- */
typedef struct
{
    volatile uint32_t CR1, CR2, SMCR, DIER, SR, EGR, CCMR1, CCMR2, CCER, CNT, PSC, ARR, RCR, CCR1,
        CCR2, CCR3, CCR4, BDTR;
} TIM_Regs;
#define TIM1 ((TIM_Regs *)0x40012C00UL)
#define TIM2 ((TIM_Regs *)0x40000000UL)
#define TIM3 ((TIM_Regs *)0x40000400UL)

/* ---------------- bxCAN ---------------- */
typedef struct
{
    volatile uint32_t TIR, TDTR, TDLR, TDHR;
} CAN_TxMailbox;
typedef struct
{
    volatile uint32_t RIR, RDTR, RDLR, RDHR;
} CAN_FifoMailbox;
typedef struct
{
    volatile uint32_t FR1, FR2;
} CAN_FilterBank;
typedef struct
{
    volatile uint32_t MCR, MSR, TSR, RF0R, RF1R, IER, ESR, BTR;
    uint32_t reserved0[88];
    CAN_TxMailbox TX[3];
    CAN_FifoMailbox RX[2];
    uint32_t reserved1[12];
    volatile uint32_t FMR, FM1R;
    uint32_t reserved2;
    volatile uint32_t FS1R;
    uint32_t reserved3;
    volatile uint32_t FFA1R;
    uint32_t reserved4;
    volatile uint32_t FA1R;
    uint32_t reserved5[8];
    CAN_FilterBank FB[14];
} CAN_Regs;
#define CAN1 ((CAN_Regs *)0x40006400UL)
#define CAN1_RX1_IRQ 21U

#endif /* BM_REG_H */
