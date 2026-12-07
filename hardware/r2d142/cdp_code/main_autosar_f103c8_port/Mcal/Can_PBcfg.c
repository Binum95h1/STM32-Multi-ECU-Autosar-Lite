#include "Can_Cfg.h"
#include "Project_Cfg.h"

/* 36 MHz / (6 * (1 + 9 + 2)) = 500 kbit/s; sample point 83.33%. */
#if CAN_SILENT_LOOPBACK_TEST
const Can_ConfigType Can_Config = { 500000UL, 0xC0180005UL };
#else
const Can_ConfigType Can_Config = { 500000UL, 0x00180005UL };
#endif
