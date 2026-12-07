#include "Throttle.h"
#include "Project_Cfg.h"
void Throttle_Reset(Throttle_State *s)
{
    s->q8 = 0U;
    s->start_ms = 0U;
    s->initialized = 0U;
    s->active = 0U;
}
uint16_t Throttle_Filtered(const Throttle_State *s)
{
    return (uint16_t)(s->q8 >> 8U);
}
uint8_t Throttle_Update(Throttle_State *s, uint16_t raw, uint16_t elapsed_ms)
{
    uint32_t target;
    if (raw > 4095U) raw = 4095U;
    /* Neutral cuts demand immediately, bypassing the smoothing delay. */
    if (raw <= ABS_NEUTRAL_ADC_MAX) {
        Throttle_Reset(s);
        return 0U;
    }
    target = (uint32_t)raw << 8U;
    if (!s->initialized) {
        s->q8 = target;
        s->initialized = 1U;
    } else if (target >= s->q8) {
        s->q8 += (target - s->q8) / 4U;
    } else {
        s->q8 -= (s->q8 - target) / 4U;
    }
    if (!s->active) {
        /* Both raw and filtered input must confirm start. A delayed cycle
         * cannot replace the required successive 20 ms observations. */
        if (raw >= ABS_THROTTLE_START_ADC && Throttle_Filtered(s) >= ABS_THROTTLE_START_ADC) {
            if (elapsed_ms > ABS_MOTOR_CONTROL_PERIOD_MS) elapsed_ms = ABS_MOTOR_CONTROL_PERIOD_MS;
            s->start_ms += elapsed_ms;
            if (s->start_ms >= ABS_THROTTLE_START_CONFIRM_MS) s->active = 1U;
        } else {
            s->start_ms = 0U;
        }
    }
    return s->active;
}
