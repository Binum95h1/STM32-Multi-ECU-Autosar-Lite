/*
 * airbag_mpu.c - Polling I2C master (RM0008 / AN2824 receive sequences) and
 * MPU6050 driver. Same register sequence as the AUTOSAR-lite I2c/AccelIf.
 */
#include "airbag_mpu.h"
#include "bm_reg.h"
#include "bm_sys.h"
#include <string.h>

#define CR1_PE (1UL << 0)
#define CR1_START (1UL << 8)
#define CR1_STOP (1UL << 9)
#define CR1_ACK (1UL << 10)
#define CR1_POS (1UL << 11)
#define CR1_SWRST (1UL << 15)
#define SR1_SB (1UL << 0)
#define SR1_ADDR (1UL << 1)
#define SR1_BTF (1UL << 2)
#define SR1_RXNE (1UL << 6)
#define SR1_TXE (1UL << 7)
#define SR1_ERR ((1UL << 8) | (1UL << 9) | (1UL << 10) | (1UL << 11))
#define SR2_MSL (1UL << 0)
#define SR2_BUSY (1UL << 1)

static inline uint32_t irq_off(void)
{
    uint32_t p;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(p)::"memory");
    return p;
}

static inline void irq_on(uint32_t p)
{
    __asm volatile("msr primask, %0" ::"r"(p) : "memory");
}

static int wait(volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
    uint32_t left = 100000UL;
    do
    {
        uint32_t v = *reg;
        if ((I2C1->SR1 & SR1_ERR) != 0U)
            return 0;
        if ((v & mask) == value)
            return 1;
    } while (--left != 0U);
    return 0;
}

static void clear_addr(void)
{
    volatile uint32_t t = I2C1->SR1;
    t = I2C1->SR2;
    (void)t;
}

static void abort_xfer(void)
{
    if (((I2C1->SR2 & SR2_MSL) != 0U) && ((I2C1->CR1 & CR1_STOP) == 0U))
        I2C1->CR1 |= CR1_STOP;
    I2C1->CR1 |= CR1_ACK;
    I2C1->CR1 &= ~CR1_POS;
    I2C1->SR1 &= ~SR1_ERR;
}

void i2c1_init(void)
{
    RCC->APB1ENR |= 1UL << 21;
    RCC->APB1RSTR |= 1UL << 21;
    RCC->APB1RSTR &= ~(1UL << 21);
    I2C1->CR1 &= ~CR1_PE;
    I2C1->CR1 |= CR1_SWRST;
    I2C1->CR1 &= ~CR1_SWRST;
    I2C1->CR2 = 36U;
    I2C1->CCR = 180U; /* 100 kHz */
    I2C1->TRISE = 37U;
    I2C1->OAR1 = 1UL << 14;
    I2C1->CR1 |= CR1_PE;
    I2C1->CR1 |= CR1_ACK;
}

static int start_addr(uint8_t addr7, uint8_t rd)
{
    I2C1->CR1 |= CR1_START;
    if (!wait(&I2C1->SR1, SR1_SB, SR1_SB))
        return 0;
    I2C1->DR = (uint8_t)((addr7 << 1) | rd);
    return wait(&I2C1->SR1, SR1_ADDR, SR1_ADDR);
}

static int put(uint8_t b)
{
    if (!wait(&I2C1->SR1, SR1_TXE, SR1_TXE))
        return 0;
    I2C1->DR = b;
    return 1;
}

static int reg_write(uint8_t addr7, uint8_t reg, uint8_t value)
{
    if (!wait(&I2C1->SR2, SR2_BUSY, 0U))
        goto fail;
    I2C1->SR1 &= ~SR1_ERR;
    if (!start_addr(addr7, 0U))
        goto fail;
    clear_addr();
    if (!put(reg) || !put(value))
        goto fail;
    if (!wait(&I2C1->SR1, SR1_BTF, SR1_BTF))
        goto fail;
    I2C1->CR1 |= CR1_STOP;
    if (!wait(&I2C1->CR1, CR1_STOP, 0U))
        goto fail;
    return 1;
fail:
    abort_xfer();
    return 0;
}

static int reg_read(uint8_t addr7, uint8_t reg, uint8_t *data, uint8_t len)
{
    uint32_t p;
    if (!wait(&I2C1->SR2, SR2_BUSY, 0U))
        goto fail;
    I2C1->SR1 &= ~SR1_ERR;
    if (!start_addr(addr7, 0U))
        goto fail;
    clear_addr();
    if (!put(reg) || !wait(&I2C1->SR1, SR1_BTF, SR1_BTF))
        goto fail;
    if (len == 1U)
    {
        I2C1->CR1 &= ~(CR1_ACK | CR1_POS);
        if (!start_addr(addr7, 1U))
            goto fail;
        p = irq_off();
        clear_addr();
        I2C1->CR1 |= CR1_STOP;
        irq_on(p);
        if (!wait(&I2C1->SR1, SR1_RXNE, SR1_RXNE))
            goto fail;
        data[0] = (uint8_t)I2C1->DR;
    }
    else if (len == 2U)
    {
        I2C1->CR1 |= CR1_ACK | CR1_POS;
        if (!start_addr(addr7, 1U))
            goto fail;
        p = irq_off();
        clear_addr();
        I2C1->CR1 &= ~CR1_ACK;
        irq_on(p);
        if (!wait(&I2C1->SR1, SR1_BTF, SR1_BTF))
            goto fail;
        p = irq_off();
        I2C1->CR1 |= CR1_STOP;
        data[0] = (uint8_t)I2C1->DR;
        irq_on(p);
        if (!wait(&I2C1->SR1, SR1_RXNE, SR1_RXNE))
            goto fail;
        data[1] = (uint8_t)I2C1->DR;
    }
    else
    {
        uint8_t i = 0U;
        uint8_t left = len;
        I2C1->CR1 = (I2C1->CR1 | CR1_ACK) & ~CR1_POS;
        if (!start_addr(addr7, 1U))
            goto fail;
        clear_addr();
        while (left > 3U)
        {
            if (!wait(&I2C1->SR1, SR1_BTF, SR1_BTF))
                goto fail;
            data[i++] = (uint8_t)I2C1->DR;
            left--;
        }
        if (!wait(&I2C1->SR1, SR1_BTF, SR1_BTF))
            goto fail;
        p = irq_off(); /* N-2, N-1 must be read without interruption */
        I2C1->CR1 &= ~CR1_ACK;
        data[i++] = (uint8_t)I2C1->DR;
        I2C1->CR1 |= CR1_STOP;
        data[i++] = (uint8_t)I2C1->DR;
        irq_on(p);
        if (!wait(&I2C1->SR1, SR1_RXNE, SR1_RXNE))
            goto fail;
        data[i] = (uint8_t)I2C1->DR;
    }
    if (!wait(&I2C1->CR1, CR1_STOP, 0U))
        goto fail;
    I2C1->CR1 = (I2C1->CR1 | CR1_ACK) & ~CR1_POS;
    return 1;
fail:
    abort_xfer();
    return 0;
}

/* ------------------------------------------------------------ MPU6050 */
static mpu_status_t st;
static uint8_t phase;
static uint8_t retry_wait;
static uint32_t stage_tick;

static void fail(uint8_t kind)
{
    st.ready = 0U;
    st.last_fault = kind;
    st.last_result = 2U;
    if (kind == 2U)
        st.read_errors++;
    retry_wait = 1U;
    stage_tick = millis();
    phase = 0U;
}

static int write_verify(uint8_t reg, uint8_t value)
{
    uint8_t back = 0U;
    return reg_write(st.address, reg, value) && reg_read(st.address, reg, &back, 1U) &&
           (back == value);
}

void mpu_reset_state(void)
{
    (void)memset(&st, 0, sizeof(st));
    phase = 0U;
    retry_wait = 0U;
    stage_tick = millis();
    st.last_result = 3U;
}

void mpu_service(void)
{
    static const uint8_t cfg_reg[6] = {0x6BU, 0x6CU, 0x1AU, 0x19U, 0x1CU, 0x38U};
    static const uint8_t cfg_val[6] = {0x00U, 0x07U, 0x01U, 9U, 0x10U, 0x01U};
    uint32_t now = millis();
    uint8_t id = 0U;

    if (st.ready)
        return;
    if (retry_wait && ((uint32_t)(now - stage_tick) < 1000U))
        return;
    retry_wait = 0U;
    st.init_step = phase;
    switch (phase)
    {
    case 0U:
        i2c1_init();
        st.address = 0U;
        phase = 1U;
        break;
    case 1U:
    case 2U:
    {
        uint8_t addr = (phase == 1U) ? 0x68U : 0x69U;
        if (reg_read(addr, 0x75U, &id, 1U) && (id == 0x68U))
        {
            st.address = addr;
            st.who_am_i = id;
            phase = 3U;
        }
        else if (phase == 1U)
            phase = 2U;
        else
            fail(1U);
        break;
    }
    case 3U:
        if (!reg_write(st.address, 0x6BU, 0x80U)) /* device reset */
        {
            fail(1U);
            break;
        }
        stage_tick = now;
        phase = 4U;
        break;
    case 4U:
        if ((uint32_t)(now - stage_tick) >= 100U)
            phase = 5U;
        break;
    case 11U:
        if ((uint32_t)(now - stage_tick) >= 20U)
        {
            st.ready = 1U;
            st.init_step = 0U;
            st.last_result = 1U;
        }
        break;
    default: /* 5..10: write and verify one configuration register */
        if (!write_verify(cfg_reg[phase - 5U], cfg_val[phase - 5U]))
        {
            fail(1U);
            break;
        }
        phase++;
        stage_tick = now;
        break;
    }
}

static int16_t to_mg(uint8_t hi, uint8_t lo)
{
    int32_t raw = (int32_t)(int16_t)(((uint16_t)hi << 8) | lo);
    int32_t n = raw * 1000L;
    n += (n >= 0) ? 2048L : -2048L;
    return (int16_t)(n / 4096L);
}

int mpu_read_mg(int16_t *x, int16_t *y, int16_t *z)
{
    uint8_t b[6];
    uint8_t status = 0U;
    if (!st.ready)
    {
        st.last_result = 3U;
        return 0;
    }
    if ((st.sample_count % 20U) == 0U) /* re-verify scale/power/interrupt config */
    {
        uint8_t scale = 0U, power = 0U, irq = 0U;
        if (!reg_read(st.address, 0x1CU, &scale, 1U) || !reg_read(st.address, 0x6BU, &power, 1U) ||
            !reg_read(st.address, 0x38U, &irq, 1U))
        {
            fail(2U);
            return 0;
        }
        if ((scale != 0x10U) || (power != 0x00U) || (irq != 0x01U))
        {
            st.init_step = 12U;
            fail(1U);
            return 0;
        }
    }
    if (!reg_read(st.address, 0x3AU, &status, 1U))
    {
        fail(2U);
        return 0;
    }
    if ((status & 1U) == 0U) /* no DRDY */
    {
        st.last_result = 1U;
        return 0;
    }
    if (!reg_read(st.address, 0x3BU, b, 6U))
    {
        fail(2U);
        return 0;
    }
    *x = to_mg(b[0], b[1]);
    *y = to_mg(b[2], b[3]);
    *z = to_mg(b[4], b[5]);
    st.last_sample_tick = millis();
    st.sample_seen = 1U;
    st.sample_count++;
    st.last_result = 0U;
    st.last_fault = 0U;
    return 1;
}

const mpu_status_t *mpu_status(void)
{
    return &st;
}
