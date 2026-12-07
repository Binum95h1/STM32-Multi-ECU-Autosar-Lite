#include "Can_Cfg.h"
#include "Project_Cfg.h"

#if ABS_STANDALONE_TEST
const Can_ConfigType Can_Config = {
    500000UL, 0x00180005UL | (1UL << 30U) | (1UL << 31U)
};
#else
const Can_ConfigType Can_Config = {500000UL, 0x00180005UL};
#endif