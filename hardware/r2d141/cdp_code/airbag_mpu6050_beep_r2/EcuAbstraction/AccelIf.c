#include "AccelIf.h"
#include "I2c.h"
#include "OsIf.h"
#include "Project_Cfg.h"
#include <string.h>
static AccelIf_StatusType state;
static uint8 phase, retry_wait;
static uint32 stage_tick;
static Std_ReturnType Fail(uint8 kind)
{
    state.ready = 0U;
    state.last_fault = kind;
    state.last_result = 2U;
    if (kind == 2U)
        state.read_errors++;
    retry_wait = 1U;
    stage_tick = OsIf_GetTimeMs();
    phase = 0U;
    return E_NOT_OK;
}
static Std_ReturnType WriteVerify(uint8 reg, uint8 value)
{
    uint8 actual = 0U;
    if (I2c_WriteReg(state.address, reg, value) != E_OK)
        return E_NOT_OK;
    if (I2c_ReadReg(state.address, reg, &actual) != E_OK)
        return E_NOT_OK;
    return actual == value ? E_OK : E_NOT_OK;
}
Std_ReturnType AccelIf_Init(void)
{
    (void)memset(&state, 0, sizeof(state));
    phase = 0U;
    retry_wait = 0U;
    stage_tick = OsIf_GetTimeMs();
    state.last_result = 3U;
    return E_NOT_OK;
}
Std_ReturnType AccelIf_Service(void)
{
    uint32 now = OsIf_GetTimeMs();
    uint8 id = 0U;
    if (state.ready)
        return E_OK;
    if (retry_wait && (uint32)(now - stage_tick) < 1000U)
        return E_NOT_OK;
    retry_wait = 0U;
    state.init_step = phase;
    if (phase == 0U)
    {
        I2c_Init(&I2c_Config);
        state.address = 0U;
        phase = 1U;
        return E_NOT_OK;
    }
    if (phase == 1U || phase == 2U)
    {
        uint8 addr = phase == 1U ? 0x68U : 0x69U;
        if (I2c_ReadReg(addr, 0x75U, &id) == E_OK && id == 0x68U)
        {
            state.address = addr;
            state.who_am_i = id;
            phase = 3U;
        }
        else if (phase == 1U)
            phase = 2U;
        else
            return Fail(1U);
        return E_NOT_OK;
    }
    if (phase == 3U)
    {
        if (I2c_WriteReg(state.address, 0x6BU, 0x80U) != E_OK)
            return Fail(1U);
        stage_tick = now;
        phase = 4U;
        return E_NOT_OK;
    }
    if (phase == 4U)
    {
        if ((uint32)(now - stage_tick) >= 100U)
            phase = 5U;
        return E_NOT_OK;
    }
    if (phase >= 5U && phase <= 10U)
    {
        static const uint8 reg[6] = {0x6BU, 0x6CU, 0x1AU, 0x19U, 0x1CU, 0x38U};
        static const uint8 val[6] = {0x00U, 0x07U, 0x01U, 9U, 0x10U, 0x01U};
        if (WriteVerify(reg[phase - 5U], val[phase - 5U]) != E_OK)
            return Fail(1U);
        phase++;
        stage_tick = now;
        return E_NOT_OK;
    }
    if (phase == 11U && (uint32)(now - stage_tick) >= 20U)
    {
        state.ready = 1U;
        state.init_step = 0U;
        state.last_result = 1U;
        return E_OK;
    }
    return E_NOT_OK;
}
static sint16 Decode(uint8 hi, uint8 lo)
{
    sint32 v = (sint32)(((uint16)hi << 8U) | lo);
    if (v & 0x8000L)
        v -= 65536L;
    return (sint16)v;
}
static sint16 ToMg(sint16 raw)
{
    sint32 n = (sint32)raw * 1000L;
    n += (n >= 0) ? 2048L : -2048L;
    return (sint16)(n / 4096L);
}
Std_ReturnType AccelIf_ReadAxesMg(AccelIf_AxesMgType *axes)
{
    uint8 b[6], status = 0U;
    if (axes == NULL_PTR || !state.ready)
    {
        state.last_result = 3U;
        return E_NOT_OK;
    }
#if PROJECT_TEST_HOOKS && defined(AIRBAG_TEST_SENSOR_FAULT)
    if (OsIf_GetTimeMs() >= 10000U && OsIf_GetTimeMs() < 15000U)
        return Fail(2U);
#endif
    if ((state.sample_count % 20U) == 0U)
    {
        uint8 scale = 0U, power = 0U, interrupts = 0U;
        if (I2c_ReadReg(state.address, 0x1CU, &scale) != E_OK ||
            I2c_ReadReg(state.address, 0x6BU, &power) != E_OK ||
            I2c_ReadReg(state.address, 0x38U, &interrupts) != E_OK)
            return Fail(2U);
        if (scale != 0x10U || power != 0x00U || interrupts != 0x01U)
        {
            state.init_step = 12U;
            return Fail(1U);
        }
    }
    if (I2c_ReadReg(state.address, 0x3AU, &status) != E_OK)
        return Fail(2U);
    if (!(status & 1U))
    {
        state.last_result = 1U;
        return E_NOT_OK;
    }
    if (I2c_ReadRegMulti(state.address, 0x3BU, b, 6U) != E_OK)
        return Fail(2U);
    (void)memcpy(state.sample_bytes, b, 6U);
    state.raw_x = Decode(b[0], b[1]);
    state.raw_y = Decode(b[2], b[3]);
    state.raw_z = Decode(b[4], b[5]);
    axes->x = ToMg(state.raw_x);
    axes->y = ToMg(state.raw_y);
    axes->z = ToMg(state.raw_z);
    state.last_sample_tick = OsIf_GetTimeMs();
    state.sample_seen = 1U;
    state.sample_count++;
    state.last_result = 0U;
    state.last_fault = 0U;
    return E_OK;
}
void AccelIf_GetStatus(AccelIf_StatusType *out)
{
    if (out != NULL_PTR)
        *out = state;
}
