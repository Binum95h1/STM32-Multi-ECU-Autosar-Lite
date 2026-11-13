#include "I2c.h"
#include "Reg.h"
#include "OsIf.h"


void I2c_Init(void)
{
    /* Keep SCL/SDA released while the peripheral is reset and configured. */
    RCC->APB2ENR |= RCC_APB2ENR_GPIOBEN;
    (void)RCC->APB2ENR;
    GPIOB->CRL = (GPIOB->CRL & 0x00FFFFFFUL) | 0x44000000UL;

    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    (void)RCC->APB1ENR;

    RCC->APB1RSTR |= RCC_APB1RSTR_I2C1RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_I2C1RST;

    I2C1->CR1 = 0U;
    I2C1->CR1 = I2C_CR1_SWRST;
    I2C1->CR1 = 0U;

    I2C1->CR2 = 36U;       /* APB1 clock: 36 MHz. */
    I2C1->CCR = 180U;      /* Standard-mode I2C: 100 kHz. */
    I2C1->TRISE = 37U;
    I2C1->OAR1 = (1UL << 14);

    /* Enable I2C before connecting its outputs to PB6/PB7. */
    I2C1->CR1 = I2C_CR1_PE | I2C_CR1_ACK;
    GPIOB->CRL = (GPIOB->CRL & 0x00FFFFFFUL) | 0xFF000000UL;
}

#define I2C_SR1_BERR (1UL << 8)
#define I2C_SR1_ARLO (1UL << 9)
#define I2C_SR1_OVR  (1UL << 11)
#define I2C_SR2_MSL  (1UL << 0)
#define I2C_ERRORS (I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_AF | I2C_SR1_OVR)

typedef struct {
    uint32_t start;
    uint32_t timeout_ms;
    uint32_t polls_left;
} I2c_Deadline;

static uint8_t I2c_Wait(volatile uint32_t *reg, uint32_t mask,
                        uint32_t expected, I2c_Deadline *deadline)
{
    while (deadline->polls_left != 0U) {
        deadline->polls_left--;
        if (((I2C1->SR1 & I2C_ERRORS) != 0U) ||
            ((uint32_t)(OsIf_GetTimeMs() - deadline->start) >= deadline->timeout_ms)) {
            break;
        }
        if ((*reg & mask) == expected) {
            return 1U;
        }
    }
    return 0U;
}

uint8_t I2c_MasterTransmit(uint8_t addr7, const uint8_t *data, uint8_t len)
{
    if ((data == NULL_PTR) || (len == 0U) || (addr7 > 0x7FU)) {
        return 0U;
    }

    /* One budget per transfer. The poll limit also covers a stopped tick. */
    I2c_Deadline deadline = {OsIf_GetTimeMs(), 5U + (len / 10U), I2C_TIMEOUT};
    I2C1->SR1 &= ~I2C_ERRORS;
    if (!I2c_Wait(&I2C1->SR2, I2C_SR2_BUSY, 0U, &deadline)) {
        return 0U;
    }

    I2C1->CR1 |= I2C_CR1_START;
    if (!I2c_Wait(&I2C1->SR1, I2C_SR1_SB, I2C_SR1_SB, &deadline)) {
        goto fail;
    }

    I2C1->DR = (uint8_t)(addr7 << 1U);
    if (!I2c_Wait(&I2C1->SR1, I2C_SR1_ADDR, I2C_SR1_ADDR, &deadline)) {
        goto fail;
    }
    (void)I2C1->SR1;
    (void)I2C1->SR2; /* Clear ADDR before writing payload. */

    for (uint8_t i = 0U; i < len; i++) {
        if (!I2c_Wait(&I2C1->SR1, I2C_SR1_TXE, I2C_SR1_TXE, &deadline)) {
            goto fail;
        }
        I2C1->DR = data[i];
    }

    if (!I2c_Wait(&I2C1->SR1, I2C_SR1_BTF, I2C_SR1_BTF, &deadline)) {
        goto fail;
    }
    I2C1->CR1 |= I2C_CR1_STOP;
    if (!I2c_Wait(&I2C1->CR1, I2C_CR1_STOP, 0U, &deadline)) {
        goto fail;
    }
    return 1U;

fail:
    /* Release only a bus we own. LCD recovery resets a stuck peripheral. */
    if (((I2C1->SR2 & I2C_SR2_MSL) != 0U) &&
        ((I2C1->CR1 & (I2C_CR1_START | I2C_CR1_STOP)) == 0U)) {
        I2C1->CR1 |= I2C_CR1_STOP;
    }
    I2C1->SR1 &= ~I2C_ERRORS;
    return 0U;
}
