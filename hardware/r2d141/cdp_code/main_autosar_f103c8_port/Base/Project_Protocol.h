#ifndef PROJECT_PROTOCOL_H
#define PROJECT_PROTOCOL_H
#include "Std_Types.h"
#define PROTOCOL_VERSION 2U
#define PROTOCOL_DLC 8U
#define SENSOR_INITIALIZING 0U
#define SENSOR_HEALTHY 1U
#define SENSOR_READ_FAULT 2U
#define SENSOR_INIT_FAULT 3U
#define SENSOR_RECOVERING 4U
#define SENSOR_STALE 5U
#define PROTOCOL_SAMPLE_MAX_AGE_10MS 15U
/* Custom application protection. This is NOT an AUTOSAR E2E profile. */
static inline uint8 Protocol_Crc8(uint16 id, const uint8 *data, uint8 n)
{
    uint8 crc = 0xFFU;
    for (uint8 i = 0U; i < (uint8)(n + 2U); i++)
    {
        uint8 v = (i == 0U) ? (uint8)(id >> 8U) : (i == 1U) ? (uint8)id : data[i - 2U];
        crc ^= v;
        for (uint8 j = 0U; j < 8U; j++)
            crc = (uint8)((crc & 0x80U) ? ((uint32)crc << 1U) ^ 0x1DU : ((uint32)crc << 1U));
    }
    return (uint8)(crc ^ 0xFFU);
}
static inline void Protocol_Seal(uint16 id, uint8 *d, uint8 session)
{
    d[5] = session;
    d[6] = PROTOCOL_VERSION;
    d[7] = Protocol_Crc8(id, d, 7U);
}
static inline boolean Protocol_Valid(uint16 id, const uint8 *d, uint8 n)
{
    return (d != NULL_PTR && n == 8U && d[6] == PROTOCOL_VERSION &&
            d[7] == Protocol_Crc8(id, d, 7U))
               ? TRUE
               : FALSE;
}
static inline uint16 Protocol_Crc16(const char *s, uint16 n)
{
    uint16 crc = 0xFFFFU;
    for (uint16 i = 0U; i < n; i++)
    {
        crc ^= (uint16)((uint16)(uint8)s[i] << 8U);
        for (uint8 j = 0U; j < 8U; j++)
            crc = (uint16)((crc & 0x8000U) ? ((uint32)crc << 1U) ^ 0x1021U : ((uint32)crc << 1U));
    }
    return crc;
}
#endif
