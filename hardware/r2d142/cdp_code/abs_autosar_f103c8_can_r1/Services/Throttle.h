#ifndef THROTTLE_H
#define THROTTLE_H
#include <stdint.h>
typedef struct {
    uint32_t q8;
    uint16_t start_ms;
    uint8_t initialized, active;
} Throttle_State;
void Throttle_Reset(Throttle_State *s);
uint8_t Throttle_Update(Throttle_State *s, uint16_t raw, uint16_t elapsed_ms);
uint16_t Throttle_Filtered(const Throttle_State *s);
#endif
