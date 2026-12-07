#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "Reg.h"

static I2C_t registers;
#undef I2C1
#define I2C1 (&registers)
#include "I2c.c"

int main(int argc, char *argv[])
{
    assert(argc == 2);
    unsigned scenario = (unsigned)strtoul(argv[1], NULL, 10);
    const uint32_t ready = I2C_SR1_SB | I2C_SR1_ADDR | I2C_SR1_BTF | I2C_SR1_RXNE;
    const uint32_t errors[] = {I2C_SR1_BERR, I2C_SR1_ARLO, I2C_SR1_AF, I2C_SR1_OVR};
    (void)memset(&registers, 0, sizeof(registers));

    switch (scenario) {
    case 1:
        registers.SR1 = ready;
        assert(I2C_WaitSet(&registers.SR1, I2C_SR1_RXNE) == 1U);
        assert(I2C_WaitClear(&registers.CR1, I2C_CR1_STOP) == 1U);
        assert(I2C_SendAddress(0x68U, 1U) == 1U);
        assert(registers.DR == 0xD1U);
        break;
    case 2:
        for (unsigned i = 0U; i < sizeof(errors) / sizeof(errors[0]); i++) {
            registers.SR1 = ready | errors[i];
            assert(I2C_WaitSet(&registers.SR1, I2C_SR1_RXNE) == 0U);
        }
        break;
    case 3:
        for (unsigned i = 0U; i < sizeof(errors) / sizeof(errors[0]); i++) {
            registers.SR1 = errors[i];
            assert(I2C_WaitClear(&registers.CR1, I2C_CR1_STOP) == 0U);
        }
        break;
    case 4:
        registers.SR1 = I2C_SR1_ARLO;
        registers.SR2 = I2C_SR2_BUSY;
        registers.CR1 = I2C_CR1_POS;
        assert(I2C_SendAddress(0x68U, 0U) == 0U);
        assert((registers.CR1 & I2C_CR1_STOP) == 0U);
        I2C_Abort();
        assert(registers.CR1 == I2C_CR1_ACK);
        assert(registers.SR1 == 0U);
        break;
    case 5:
        registers.SR1 = I2C_SR1_AF;
        registers.SR2 = I2C_SR2_BUSY | 1U;
        registers.CR1 = I2C_CR1_POS;
        assert(I2C_SendAddress(0x68U, 0U) == 0U);
        I2C_Abort();
        assert(registers.CR1 == (I2C_CR1_ACK | I2C_CR1_STOP));
        assert(registers.SR1 == 0U);
        break;
    case 6:
        assert(I2C_WaitSet(&registers.SR1, I2C_SR1_BTF) == 0U);
        registers.SR2 = I2C_SR2_BUSY;
        assert(I2C_WaitClear(&registers.SR2, I2C_SR2_BUSY) == 0U);
        break;
    default:
        return 2;
    }
    return 0;
}
