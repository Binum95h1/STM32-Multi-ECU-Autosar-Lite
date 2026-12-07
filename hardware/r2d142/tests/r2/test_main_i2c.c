#include <assert.h>
#include <string.h>
#include "Reg.h"
static I2C_t registers;
#undef I2C1
#define I2C1 (&registers)
#include "I2c.c"

enum TestCase { HEALTHY, NACK, ARBITRATION_LOST, TXE_TIMEOUT, FROZEN_BUSY };
static enum TestCase test_case;
static uint32 tick;
static unsigned polls;

/* Set the next hardware state each time the driver checks its deadline. */
uint32 OsIf_GetTimeMs(void)
{
    polls++;
    if (test_case == FROZEN_BUSY) {
        return tick;
    }
    switch (polls) {
    case 3:
        assert((registers.CR1 & I2C_CR1_START) != 0U);
        registers.CR1 &= ~I2C_CR1_START;
        registers.SR1 = I2C_SR1_SB;
        registers.SR2 = I2C_SR2_MSL | I2C_SR2_BUSY;
        break;
    case 4:
        assert(registers.DR == 0x4EU);
        if (test_case == ARBITRATION_LOST) {
            registers.SR1 = I2C_SR1_ARLO;
            registers.SR2 = I2C_SR2_BUSY;
        } else {
            registers.SR1 = test_case == NACK ? I2C_SR1_AF : I2C_SR1_ADDR;
        }
        break;
    case 5:
        registers.SR1 = test_case == TXE_TIMEOUT ? 0U : I2C_SR1_TXE;
        break;
    case 6:
        if (test_case != TXE_TIMEOUT) {
            assert(registers.DR == 0x5AU);
            registers.SR1 = I2C_SR1_BTF;
        }
        break;
    case 7:
        if (test_case != TXE_TIMEOUT) {
            assert((registers.CR1 & I2C_CR1_STOP) != 0U);
            registers.CR1 &= ~I2C_CR1_STOP;
            registers.SR2 = 0U;
        }
        break;
    default:
        break;
    }
    if (test_case == TXE_TIMEOUT && polls >= 5U) {
        tick++;
    }
    return tick;
}

int main(void)
{
    const uint8_t data = 0x5AU;
    for (test_case = HEALTHY; test_case <= FROZEN_BUSY; test_case++) {
        (void)memset(&registers, 0, sizeof(registers));
        polls = 0U;
        tick = UINT32_MAX - 2U;
        if (test_case == FROZEN_BUSY) {
            registers.SR2 = I2C_SR2_BUSY;
        }
        assert(I2c_MasterTransmit(0x27U, &data, 1U) == (test_case == HEALTHY));
        boolean stop = (registers.CR1 & I2C_CR1_STOP) != 0U;
        assert(stop == ((test_case == NACK) || (test_case == TXE_TIMEOUT)));
        assert((registers.SR1 & I2C_ERRORS) == 0U);
        if (test_case == FROZEN_BUSY) {
            assert(polls == I2C_TIMEOUT + 1U);
        }
    }
    return 0;
}
