#ifndef REG_H
#define REG_H

#include <stdint.h>
#include <stddef.h>

/*
 * Target register map: STM32F103C8T6 (Cortex-M3, medium density).
 * This file intentionally describes STM32F1 hardware only; it is not
 * register-compatible with the original STM32F407 Reg.h.
 */

#define PERIPH_BASE          0x40000000UL
#define APB1PERIPH_BASE      (PERIPH_BASE + 0x00000000UL)
#define APB2PERIPH_BASE      (PERIPH_BASE + 0x00010000UL)
#define AHBPERIPH_BASE       (PERIPH_BASE + 0x00020000UL)

/* APB1 */
#define USART2_BASE          (APB1PERIPH_BASE + 0x00004400UL)
#define I2C1_BASE            (APB1PERIPH_BASE + 0x00005400UL)
#define CAN1_BASE            (APB1PERIPH_BASE + 0x00006400UL)
#define PWR_BASE             (APB1PERIPH_BASE + 0x00007000UL)

/* APB2 */
#define AFIO_BASE            (APB2PERIPH_BASE + 0x00000000UL)
#define GPIOA_BASE           (APB2PERIPH_BASE + 0x00000800UL)
#define GPIOB_BASE           (APB2PERIPH_BASE + 0x00000C00UL)
#define GPIOC_BASE           (APB2PERIPH_BASE + 0x00001000UL)
#define GPIOD_BASE           (APB2PERIPH_BASE + 0x00001400UL)
#define ADC1_BASE            (APB2PERIPH_BASE + 0x00002400UL)

/* AHB */
#define RCC_BASE             (AHBPERIPH_BASE + 0x00001000UL)
#define FLASH_R_BASE         (AHBPERIPH_BASE + 0x00002000UL)

/* Cortex-M3 system control space */
#define SYSTICK_BASE         0xE000E010UL
#define NVIC_ISER_BASE       0xE000E100UL

/* ---- RCC: STM32F1 register layout ---- */
typedef struct {
    volatile uint32_t CR;        /* 0x00 */
    volatile uint32_t CFGR;      /* 0x04 */
    volatile uint32_t CIR;       /* 0x08 */
    volatile uint32_t APB2RSTR;  /* 0x0C */
    volatile uint32_t APB1RSTR;  /* 0x10 */
    volatile uint32_t AHBENR;    /* 0x14 */
    volatile uint32_t APB2ENR;   /* 0x18 */
    volatile uint32_t APB1ENR;   /* 0x1C */
    volatile uint32_t BDCR;      /* 0x20 */
    volatile uint32_t CSR;       /* 0x24 */
} RCC_t;

/* ---- Flash interface: STM32F1 ---- */
typedef struct {
    volatile uint32_t ACR;       /* 0x00 */
    volatile uint32_t KEYR;      /* 0x04 */
    volatile uint32_t OPTKEYR;   /* 0x08 */
    volatile uint32_t SR;        /* 0x0C */
    volatile uint32_t CR;        /* 0x10 */
    volatile uint32_t AR;        /* 0x14 */
    volatile uint32_t OBR;       /* 0x18 */
    volatile uint32_t WRPR;      /* 0x1C */
} FLASH_t;

typedef struct {
    volatile uint32_t CR;
    volatile uint32_t CSR;
} PWR_t;

/* ---- AFIO: needed for F1 alternate-function remapping ---- */
typedef struct {
    volatile uint32_t EVCR;      /* 0x00 */
    volatile uint32_t MAPR;      /* 0x04 */
    volatile uint32_t EXTICR[4]; /* 0x08..0x14 */
    uint32_t          _reserved; /* 0x18 */
    volatile uint32_t MAPR2;     /* 0x1C; device-dependent availability */
} AFIO_t;

/* ---- GPIO: STM32F1 has CRL/CRH, not MODER/AFR ---- */
typedef struct {
    volatile uint32_t CRL;       /* 0x00: pins 0..7 */
    volatile uint32_t CRH;       /* 0x04: pins 8..15 */
    volatile uint32_t IDR;       /* 0x08 */
    volatile uint32_t ODR;       /* 0x0C */
    volatile uint32_t BSRR;      /* 0x10 */
    volatile uint32_t BRR;       /* 0x14 */
    volatile uint32_t LCKR;      /* 0x18 */
} GPIO_t;

/* ---- USART: register offsets are common to F1/F4 ---- */
typedef struct {
    volatile uint32_t SR;
    volatile uint32_t DR;
    volatile uint32_t BRR;
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t CR3;
    volatile uint32_t GTPR;
} USART_t;

/* ---- I2C: STM32F1 has no F4 FLTR register ---- */
typedef struct {
    volatile uint32_t CR1;       /* 0x00 */
    volatile uint32_t CR2;       /* 0x04 */
    volatile uint32_t OAR1;      /* 0x08 */
    volatile uint32_t OAR2;      /* 0x0C */
    volatile uint32_t DR;        /* 0x10 */
    volatile uint32_t SR1;       /* 0x14 */
    volatile uint32_t SR2;       /* 0x18 */
    volatile uint32_t CCR;       /* 0x1C */
    volatile uint32_t TRISE;     /* 0x20 */
} I2C_t;

/* ---- ADC1: F1 ADC register layout ---- */
typedef struct {
    volatile uint32_t SR;        /* 0x00 */
    volatile uint32_t CR1;       /* 0x04 */
    volatile uint32_t CR2;       /* 0x08 */
    volatile uint32_t SMPR1;     /* 0x0C */
    volatile uint32_t SMPR2;     /* 0x10 */
    volatile uint32_t JOFR[4];   /* 0x14..0x20 */
    volatile uint32_t HTR;       /* 0x24 */
    volatile uint32_t LTR;       /* 0x28 */
    volatile uint32_t SQR1;      /* 0x2C */
    volatile uint32_t SQR2;      /* 0x30 */
    volatile uint32_t SQR3;      /* 0x34 */
    volatile uint32_t JSQR;      /* 0x38 */
    volatile uint32_t JDR[4];    /* 0x3C..0x48 */
    volatile uint32_t DR;        /* 0x4C */
} ADC_t;

/* ---- bxCAN: same register block, F103C8 has 14 filter banks ---- */
typedef struct {
    volatile uint32_t MCR;       /* 0x000 */
    volatile uint32_t MSR;       /* 0x004 */
    volatile uint32_t TSR;       /* 0x008 */
    volatile uint32_t RF0R;      /* 0x00C */
    volatile uint32_t RF1R;      /* 0x010 */
    volatile uint32_t IER;       /* 0x014 */
    volatile uint32_t ESR;       /* 0x018 */
    volatile uint32_t BTR;       /* 0x01C */
    uint32_t          _r[88];
    volatile uint32_t TI0R; volatile uint32_t TDT0R; volatile uint32_t TDL0R; volatile uint32_t TDH0R;
    volatile uint32_t TI1R; volatile uint32_t TDT1R; volatile uint32_t TDL1R; volatile uint32_t TDH1R;
    volatile uint32_t TI2R; volatile uint32_t TDT2R; volatile uint32_t TDL2R; volatile uint32_t TDH2R;
    volatile uint32_t RI0R; volatile uint32_t RDT0R; volatile uint32_t RDL0R; volatile uint32_t RDH0R;
    volatile uint32_t RI1R; volatile uint32_t RDT1R; volatile uint32_t RDL1R; volatile uint32_t RDH1R;
    uint32_t          _r2[12];
    volatile uint32_t FMR;       /* 0x200 */
    volatile uint32_t FM1R;      /* 0x204 */
    uint32_t          _r3;
    volatile uint32_t FS1R;      /* 0x20C */
    uint32_t          _r4;
    volatile uint32_t FFA1R;     /* 0x214 */
    uint32_t          _r5;
    volatile uint32_t FA1R;      /* 0x21C */
    uint32_t          _r6[8];
    volatile uint32_t FR[28];    /* 14 banks x 2 words from 0x240 */
} CAN_t;

typedef struct {
    volatile uint32_t CTRL;
    volatile uint32_t LOAD;
    volatile uint32_t VAL;
    volatile uint32_t CALIB;
} SysTick_t;

#define RCC      ((RCC_t   *)RCC_BASE)
#define FLASH    ((FLASH_t *)FLASH_R_BASE)
#define PWR      ((PWR_t   *)PWR_BASE)
#define AFIO     ((AFIO_t  *)AFIO_BASE)
#define GPIOA    ((GPIO_t  *)GPIOA_BASE)
#define GPIOB    ((GPIO_t  *)GPIOB_BASE)
#define GPIOC    ((GPIO_t  *)GPIOC_BASE)
#define GPIOD    ((GPIO_t  *)GPIOD_BASE)
#define USART2   ((USART_t *)USART2_BASE)
#define I2C1     ((I2C_t   *)I2C1_BASE)
#define ADC1     ((ADC_t   *)ADC1_BASE)
#define CAN1     ((CAN_t   *)CAN1_BASE)
#define SYSTICK  ((SysTick_t *)SYSTICK_BASE)

/* Register-layout assertions: fail compilation if a struct drifts. */
_Static_assert(offsetof(RCC_t, CFGR) == 0x04U, "F103 RCC CFGR offset");
_Static_assert(offsetof(AFIO_t, MAPR2) == 0x1CU, "F103 AFIO MAPR2 offset");
_Static_assert(offsetof(RCC_t, AHBENR) == 0x14U, "F103 RCC AHBENR offset");
_Static_assert(offsetof(RCC_t, APB2ENR) == 0x18U, "F103 RCC APB2ENR offset");
_Static_assert(offsetof(RCC_t, APB1ENR) == 0x1CU, "F103 RCC APB1ENR offset");
_Static_assert(offsetof(GPIO_t, CRL) == 0x00U, "F103 GPIO CRL offset");
_Static_assert(offsetof(GPIO_t, IDR) == 0x08U, "F103 GPIO IDR offset");
_Static_assert(offsetof(I2C_t, TRISE) == 0x20U, "F103 I2C TRISE offset");
_Static_assert(offsetof(ADC_t, DR) == 0x4CU, "F103 ADC DR offset");
_Static_assert(offsetof(CAN_t, TI0R) == 0x180U, "F103 CAN TX mailbox offset");
_Static_assert(offsetof(CAN_t, FMR) == 0x200U, "F103 CAN filter control offset");
_Static_assert(offsetof(CAN_t, FR) == 0x240U, "F103 CAN filter bank offset");

/* RCC clock control bits common to F1 RCC_CR. */
#define RCC_CR_HSEON              (1UL << 16)
#define RCC_CR_HSERDY             (1UL << 17)
#define RCC_CR_PLLON              (1UL << 24)
#define RCC_CR_PLLRDY             (1UL << 25)

/* RCC_CFGR fields on STM32F1 (note field positions differ from F4). */
#define RCC_CFGR_SW_PLL           (0x2UL << 0)
#define RCC_CFGR_SWS_PLL          (0x2UL << 2)
#define RCC_CFGR_HPRE_DIV1        (0x0UL << 4)
#define RCC_CFGR_PPRE1_DIV2       (0x4UL << 8)
#define RCC_CFGR_PPRE1_DIV4       (0x5UL << 8)
#define RCC_CFGR_PPRE2_DIV1       (0x0UL << 11)
#define RCC_CFGR_PPRE2_DIV2       (0x4UL << 11)
#define RCC_CFGR_PLLSRC_HSE       (1UL << 16)
#define RCC_CFGR_PLLMUL9          (0x7UL << 18)
#define RCC_CFGR_ADCPRE_DIV6      (0x2UL << 14)
#define RCC_CFGR_ADCPRE_DIV8      (0x3UL << 14)

/* RCC enable/reset bits on STM32F1. */
#define RCC_APB1ENR_PWREN         (1UL << 28)
#define RCC_APB1ENR_USART2EN      (1UL << 17)
#define RCC_APB1ENR_I2C1EN        (1UL << 21)
#define RCC_APB1ENR_CAN1EN        (1UL << 25)
#define RCC_APB1RSTR_I2C1RST      (1UL << 21)
#define RCC_APB1RSTR_CAN1RST      (1UL << 25)
#define RCC_APB2ENR_AFIOEN        (1UL << 0)
#define RCC_APB2ENR_ADC1EN        (1UL << 9)
#define RCC_APB2ENR_GPIOAEN       (1UL << 2)
#define RCC_APB2ENR_GPIOBEN       (1UL << 3)
#define RCC_APB2ENR_GPIOCEN       (1UL << 4)
#define RCC_APB2ENR_GPIODEN       (1UL << 5)

/* Flash ACR on STM32F1: latency[2:0], prefetch bit 4; no F4 I/D cache. */
#define FLASH_ACR_LATENCY_MASK    (0x7UL)
#define FLASH_ACR_LATENCY_0WS     (0x0UL)
#define FLASH_ACR_LATENCY_1WS     (0x1UL)
#define FLASH_ACR_LATENCY_2WS     (0x2UL)
#define FLASH_ACR_PRFTBE          (1UL << 4)

/* GPIO CRL/CRH 4-bit per-pin configuration helpers. */
#define GPIO_MODE_INPUT           0UL
#define GPIO_MODE_OUTPUT_10MHZ    1UL
#define GPIO_MODE_OUTPUT_2MHZ     2UL
#define GPIO_MODE_OUTPUT_50MHZ    3UL
#define GPIO_CNF_ANALOG           0UL
#define GPIO_CNF_INPUT_FLOAT      1UL
#define GPIO_CNF_INPUT_PUPD       2UL
#define GPIO_CNF_OUTPUT_PP        0UL
#define GPIO_CNF_OUTPUT_OD        1UL
#define GPIO_CNF_AF_PP            2UL
#define GPIO_CNF_AF_OD            3UL
#define GPIO_CFG_INPUT_ANALOG     ((GPIO_MODE_INPUT) | (GPIO_CNF_ANALOG << 2))
#define GPIO_CFG_INPUT_FLOAT      ((GPIO_MODE_INPUT) | (GPIO_CNF_INPUT_FLOAT << 2))
#define GPIO_CFG_INPUT_PUPD       ((GPIO_MODE_INPUT) | (GPIO_CNF_INPUT_PUPD << 2))
#define GPIO_CFG_OUTPUT_PP_50MHZ  ((GPIO_MODE_OUTPUT_50MHZ) | (GPIO_CNF_OUTPUT_PP << 2))
#define GPIO_CFG_AF_PP_50MHZ      ((GPIO_MODE_OUTPUT_50MHZ) | (GPIO_CNF_AF_PP << 2))
#define GPIO_CFG_AF_OD_50MHZ      ((GPIO_MODE_OUTPUT_50MHZ) | (GPIO_CNF_AF_OD << 2))
#define GPIO_CFG_2BIT_SHIFT(pin)  (((uint32_t)(pin) & 7UL) * 4UL)
#define GPIO_CFG_REG(pin, port)   (((pin) < 8U) ? &(port)->CRL : &(port)->CRH)
#define GPIO_CFG_SHIFT(pin)       (((uint32_t)(pin) & 7UL) * 4UL)

/* USART */
#define USART_SR_TXE              (1UL << 7)
#define USART_SR_TC               (1UL << 6)
#define USART_CR1_UE              (1UL << 13)
#define USART_CR1_TE              (1UL << 3)
#define USART_CR1_RE              (1UL << 2)

/* I2C */
#define I2C_CR1_PE                (1UL << 0)
#define I2C_CR1_START             (1UL << 8)
#define I2C_CR1_STOP              (1UL << 9)
#define I2C_CR1_ACK               (1UL << 10)
#define I2C_CR1_SWRST             (1UL << 15)
#define I2C_SR1_SB                (1UL << 0)
#define I2C_SR1_ADDR              (1UL << 1)
#define I2C_SR1_BTF               (1UL << 2)
#define I2C_SR1_TXE               (1UL << 7)
#define I2C_SR1_AF                (1UL << 10)
#define I2C_SR2_BUSY              (1UL << 1)

/* ADC: F1 has no ADC_CMN block and no EOCS bit. */
#define ADC_SR_EOC                (1UL << 1)
#define ADC_CR2_ADON              (1UL << 0)
#define ADC_CR2_CONT              (1UL << 1)
#define ADC_CR2_CAL               (1UL << 2)
#define ADC_CR2_RSTCAL            (1UL << 3)
#define ADC_CR2_EXTTRIG           (1UL << 20)
#define ADC_CR2_SWSTART           (1UL << 22)
#define ADC_CR2_EXTSEL_SWSTART    (0x7UL << 17U)

/* CAN / bxCAN status and control bits. */
#define CAN_MCR_INRQ              (1UL << 0)
#define CAN_MCR_SLEEP             (1UL << 1)
#define CAN_MCR_NART              (1UL << 4)
#define CAN_MCR_ABOM              (1UL << 6)
#define CAN_MSR_INAK              (1UL << 0)
#define CAN_MSR_SLAK              (1UL << 1)
#define CAN_TSR_TME0              (1UL << 26)
#define CAN_TSR_TME1              (1UL << 27)
#define CAN_TSR_TME2              (1UL << 28)
#define CAN_TIR_TXRQ              (1UL << 0)
#define CAN_RF1R_FMP1              (0x3UL)
#define CAN_RF1R_RFOM1             (1UL << 5)
#define CAN_IER_FMPIE1             (1UL << 4)
#define CAN_FMR_FINIT              (1UL << 0)
#define CAN_RI1R_STID_S             21U
#define CAN_RI1R_IDE                (1UL << 2)
#define CAN_TSR_RQCP0               (1UL << 0)
#define CAN_TSR_TXOK0               (1UL << 1)
#define CAN_TSR_ALST0               (1UL << 2)
#define CAN_TSR_TERR0               (1UL << 3)
#define CAN_TSR_ABRQ0               (1UL << 7)
#define CAN_TSR_RQCP1               (1UL << 8)
#define CAN_TSR_TXOK1               (1UL << 9)
#define CAN_TSR_ALST1               (1UL << 10)
#define CAN_TSR_TERR1               (1UL << 11)
#define CAN_TSR_ABRQ1               (1UL << 15)
#define CAN_TSR_RQCP2               (1UL << 16)
#define CAN_TSR_TXOK2               (1UL << 17)
#define CAN_TSR_ALST2               (1UL << 18)
#define CAN_TSR_TERR2               (1UL << 19)
#define CAN_TSR_ABRQ2               (1UL << 23)
#define CAN1_RX1_IRQn               21U

/* SysTick */
#define SYSTICK_ENABLE              (1UL << 0)
#define SYSTICK_TICKINT             (1UL << 1)
#define SYSTICK_CLKSRC              (1UL << 2)

/* Driver-local polling timeouts. */
#define I2C_TIMEOUT                 200000UL
#define ADC_TIMEOUT                 100000UL
#define CAN_TIMEOUT                 100000UL
#define UART_TIMEOUT                100000UL

void nvic_enable(uint32_t irq);

#endif
