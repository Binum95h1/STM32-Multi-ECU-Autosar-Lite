/*
 * main_io.c - Register-level ADC, GPIO, I2C master transmit and LCD driver.
 */
#include "main_io.h"
#include "bm_reg.h"
#include "bm_sys.h"
#include "bm_uart.h"

#define LCD_ADDR 0x27U
#define LCD_RETRY_MS 1000U

/* ------------------------------------------------------------------ GPIO */
static void pin_cfg(GPIO_Regs *port, uint32_t pin, uint32_t cfg)
{
    volatile uint32_t *cr = (pin < 8U) ? &port->CRL : &port->CRH;
    uint32_t shift = (pin & 7U) * 4U;
    *cr = (*cr & ~(0xFUL << shift)) | (cfg << shift);
}

void io_init_gpio(void)
{
    RCC->APB2ENR |= (1UL << 0) | (1UL << 2) | (1UL << 3); /* AFIO, GPIOA, GPIOB */
    AFIO_MAPR = 0U;                                       /* default mapping, CAN on PA11/PA12 */
    pin_cfg(GPIOA, 2U, 0xBU);                             /* USART2_TX */
    pin_cfg(GPIOA, 3U, 0x8U);                             /* USART2_RX pull-up */
    GPIOA->ODR |= 1UL << 3;
    pin_cfg(GPIOA, 4U, 0x0U); /* ADC1_IN4 analog */
    pin_cfg(GPIOB, 6U, 0x4U); /* I2C pins released until I2C is ready */
    pin_cfg(GPIOB, 7U, 0x4U);
    pin_cfg(GPIOB, 0U, 0x8U); /* brake switch, pull-up */
    pin_cfg(GPIOB, 1U, 0x8U); /* direction switch, pull-up */
    GPIOB->ODR |= 3UL;
}

uint8_t brake_pressed(void)
{
    return (GPIOB->IDR & 1UL) ? 0U : 1U;
}

uint8_t direction_reverse(void)
{
    return (GPIOB->IDR & 2UL) ? 0U : 1U;
}

/* ------------------------------------------------------------------- ADC */
static uint8_t adc_ready;
static uint8_t adc_ok;

void adc_init(void)
{
    uint32_t left;
    adc_ready = 0U;
    adc_ok = 0U;
    RCC->APB2ENR |= 1UL << 9;
    RCC->CFGR = (RCC->CFGR & ~(3UL << 14)) | (2UL << 14); /* ADCCLK = 12 MHz */
    ADC1->CR1 = 0U;
    ADC1->CR2 = 0U;
    ADC1->SMPR2 = (ADC1->SMPR2 & ~(7UL << 12)) | (5UL << 12); /* ch4: 55.5 cycles */
    ADC1->SQR1 &= ~(0xFUL << 20);
    ADC1->SQR3 = (ADC1->SQR3 & ~0x1FUL) | 4UL;
    ADC1->CR2 = 1UL; /* ADON */
    delay_ms(1U);
    ADC1->CR2 |= 1UL << 3; /* RSTCAL */
    left = 1000000UL;
    while ((ADC1->CR2 & (1UL << 3)) != 0U)
    {
        if (--left == 0U)
        {
            log_print("ADC reset-calibration timeout");
            return;
        }
    }
    ADC1->CR2 |= 1UL << 2; /* CAL */
    left = 1000000UL;
    while ((ADC1->CR2 & (1UL << 2)) != 0U)
    {
        if (--left == 0U)
        {
            log_print("ADC calibration timeout");
            return;
        }
    }
    ADC1->CR2 = (1UL << 20) | (7UL << 17) | 1UL; /* EXTTRIG, SWSTART source, ADON */
    adc_ready = 1U;
}

uint16_t adc_read(void)
{
    uint32_t left = 1000000UL;
    if (!adc_ready)
    {
        adc_ok = 0U;
        return 0U;
    }
    (void)ADC1->DR;
    ADC1->SR = 0U;
    ADC1->CR2 |= 1UL << 22; /* SWSTART */
    while ((ADC1->SR & 2UL) == 0U)
    {
        if (--left == 0U)
        {
            if (adc_ok)
            {
                log_printf("ADC TIMEOUT | SR=0x%08lX CR2=0x%08lX", (unsigned long)ADC1->SR,
                           (unsigned long)ADC1->CR2);
            }
            adc_ok = 0U;
            return 0U;
        }
    }
    adc_ok = 1U;
    return (uint16_t)(ADC1->DR & 0x0FFFU);
}

int adc_healthy(void)
{
    return adc_ok;
}

/* ------------------------------------------------------------------- I2C */
#define SR1_SB (1UL << 0)
#define SR1_ADDR (1UL << 1)
#define SR1_BTF (1UL << 2)
#define SR1_TXE (1UL << 7)
#define SR1_ERR ((1UL << 8) | (1UL << 9) | (1UL << 10) | (1UL << 11))
#define SR2_MSL (1UL << 0)
#define SR2_BUSY (1UL << 1)
#define CR1_START (1UL << 8)
#define CR1_STOP (1UL << 9)

static void i2c_init(void)
{
    GPIOB->CRL = (GPIOB->CRL & 0x00FFFFFFUL) | 0x44000000UL; /* released */
    RCC->APB1ENR |= 1UL << 21;
    RCC->APB1RSTR |= 1UL << 21;
    RCC->APB1RSTR &= ~(1UL << 21);
    I2C1->CR1 = 0U;
    I2C1->CR1 = 1UL << 15; /* SWRST */
    I2C1->CR1 = 0U;
    I2C1->CR2 = 36U;  /* APB1 = 36 MHz */
    I2C1->CCR = 180U; /* 100 kHz */
    I2C1->TRISE = 37U;
    I2C1->OAR1 = 1UL << 14;
    I2C1->CR1 = (1UL << 0) | (1UL << 10); /* PE, ACK */
    GPIOB->CRL = (GPIOB->CRL & 0x00FFFFFFUL) | 0xFF000000UL; /* PB6/PB7 AF open-drain */
}

static int i2c_wait(volatile uint32_t *reg, uint32_t mask, uint32_t value, uint32_t t0,
                    uint32_t budget_ms, uint32_t *polls)
{
    while (*polls != 0U)
    {
        (*polls)--;
        if (((I2C1->SR1 & SR1_ERR) != 0U) || ((uint32_t)(millis() - t0) >= budget_ms))
        {
            break;
        }
        if ((*reg & mask) == value)
        {
            return 1;
        }
    }
    return 0;
}

static int i2c_write(uint8_t addr7, const uint8_t *data, uint8_t len)
{
    uint32_t t0 = millis();
    uint32_t budget = 5U + (len / 10U);
    uint32_t polls = 100000UL;

    I2C1->SR1 &= ~SR1_ERR;
    if (!i2c_wait(&I2C1->SR2, SR2_BUSY, 0U, t0, budget, &polls))
    {
        return 0;
    }
    I2C1->CR1 |= CR1_START;
    if (!i2c_wait(&I2C1->SR1, SR1_SB, SR1_SB, t0, budget, &polls))
    {
        goto fail;
    }
    I2C1->DR = (uint8_t)(addr7 << 1);
    if (!i2c_wait(&I2C1->SR1, SR1_ADDR, SR1_ADDR, t0, budget, &polls))
    {
        goto fail;
    }
    (void)I2C1->SR1;
    (void)I2C1->SR2;
    for (uint8_t i = 0U; i < len; i++)
    {
        if (!i2c_wait(&I2C1->SR1, SR1_TXE, SR1_TXE, t0, budget, &polls))
        {
            goto fail;
        }
        I2C1->DR = data[i];
    }
    if (!i2c_wait(&I2C1->SR1, SR1_BTF, SR1_BTF, t0, budget, &polls))
    {
        goto fail;
    }
    I2C1->CR1 |= CR1_STOP;
    if (!i2c_wait(&I2C1->CR1, CR1_STOP, 0U, t0, budget, &polls))
    {
        goto fail;
    }
    return 1;
fail:
    if (((I2C1->SR2 & SR2_MSL) != 0U) && ((I2C1->CR1 & (CR1_START | CR1_STOP)) == 0U))
    {
        I2C1->CR1 |= CR1_STOP;
    }
    I2C1->SR1 &= ~SR1_ERR;
    return 0;
}

/* ------------------------------------------------------- LCD (PCF8574) */
static uint8_t lcd_phase;
static uint8_t lcd_ok;
static uint8_t lcd_fault;
static uint16_t lcd_wait;
static uint32_t lcd_tick;

static int lcd_packet(const uint8_t *p, uint8_t n)
{
    if (!i2c_write(LCD_ADDR, p, n))
    {
        lcd_fault = 1U;
        lcd_ok = 0U;
        lcd_phase = 0U;
        lcd_tick = millis();
        lcd_wait = LCD_RETRY_MS;
        return 0;
    }
    return 1;
}

static int lcd_byte(uint8_t value, uint8_t rs)
{
    uint8_t hi = value & 0xF0U;
    uint8_t lo = (uint8_t)(value << 4);
    uint8_t ctl = (uint8_t)(0x08U | rs); /* backlight + RS */
    uint8_t p[6] = {(uint8_t)(hi | ctl), (uint8_t)(hi | ctl | 0x04U), (uint8_t)(hi | ctl),
                    (uint8_t)(lo | ctl), (uint8_t)(lo | ctl | 0x04U), (uint8_t)(lo | ctl)};
    return lcd_packet(p, 6U);
}

static int lcd_nibble(uint8_t nib)
{
    uint8_t v = (uint8_t)(((nib & 0x0FU) << 4) | 0x08U);
    uint8_t p[3] = {v, (uint8_t)(v | 0x04U), v};
    return lcd_packet(p, 3U);
}

void lcd_init(void)
{
    i2c_init();
    lcd_ok = 0U;
    lcd_phase = 0U;
    lcd_tick = millis();
    lcd_wait = 50U;
}

void lcd_service(void)
{
    static const uint8_t val[9] = {0x03U, 0x03U, 0x03U, 0x02U, 0x28U, 0x08U, 0x01U, 0x06U, 0x0CU};
    static const uint8_t dly[9] = {5U, 1U, 10U, 10U, 1U, 1U, 2U, 1U, 0U};
    int ok;

    if (lcd_ok || ((uint32_t)(millis() - lcd_tick) < lcd_wait))
    {
        return;
    }
    if ((lcd_phase == 0U) && lcd_fault)
    {
        i2c_init();
    }
    ok = (lcd_phase < 4U) ? lcd_nibble(val[lcd_phase]) : lcd_byte(val[lcd_phase], 0U);
    if (!ok)
    {
        return;
    }
    lcd_tick = millis();
    lcd_wait = dly[lcd_phase];
    lcd_phase++;
    if (lcd_phase == 9U)
    {
        lcd_fault = 0U;
        lcd_ok = 1U;
    }
}

int lcd_ready(void)
{
    return lcd_ok;
}

void lcd_set_cursor(uint8_t row, uint8_t col)
{
    if (lcd_ok)
    {
        (void)lcd_byte((uint8_t)(col | ((row == 0U) ? 0x80U : 0xC0U)), 0U);
    }
}

void lcd_putc(char c)
{
    if (lcd_ok)
    {
        (void)lcd_byte((uint8_t)c, 1U);
    }
}
