/*
 * airbag_mpu.h - I2C1 (PB6/PB7) register access and MPU6050 cooperative
 * initialisation / sampling (+-8 g, 4096 LSB/g, DRDY check).
 */
#ifndef AIRBAG_MPU_H
#define AIRBAG_MPU_H

#include <stdint.h>

typedef struct
{
    uint8_t address, who_am_i, init_step, ready;
    uint32_t read_errors, last_sample_tick, sample_count;
    uint8_t last_result, last_fault, sample_seen;
} mpu_status_t;

void mpu_reset_state(void);
void mpu_service(void);                             /* one init step per call */
int mpu_read_mg(int16_t *x, int16_t *y, int16_t *z); /* 1 = new sample */
const mpu_status_t *mpu_status(void);

void i2c1_init(void);

#endif
