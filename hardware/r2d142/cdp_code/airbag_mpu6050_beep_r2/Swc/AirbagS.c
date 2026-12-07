#include "AirbagS.h"
#include "AirbagS_Cfg.h"
#include "Rte_Airbag.h"
#include "Project_Protocol.h"
#include "Uart.h"
#include "SystemHealth.h"
static boolean deploy;
static uint8 health, good_samples;
static uint32 last_print, last_diag;
static AccelIf_AxesMgType axes;
void AirbagS_Init(void)
{
    deploy = FALSE;
    health = SENSOR_INITIALIZING;
    good_samples = 0U;
    last_print = Rte_Call_AirbagS_OsIf_GetTimeMs();
    last_diag = last_print;
    (void)Rte_Call_AirbagS_Buzzer_SetAlarm(FALSE);
}
void AirbagS_MainFunction(void)
{
    AccelIf_StatusType sensor;
    uint32 now = Rte_Call_AirbagS_OsIf_GetTimeMs(), age = 2550U;
    Rte_Call_AirbagS_Sensor_Service();
    Std_ReturnType read = Rte_Read_AirbagS_Acceleration(&axes);
    Rte_Read_AirbagS_SensorStatus(&sensor);
    now = Rte_Call_AirbagS_OsIf_GetTimeMs();
    if (read == E_OK)
    {
        if (good_samples < 3U)
            good_samples++;
        sint64 x = axes.x, y = axes.y, z = axes.z;
        if ((x * x + y * y + z * z) > (sint64)AIRBAGS_FORCE_THRESHOLD_SQ)
            deploy = TRUE;
    }
    else if (sensor.last_result == 2U || !sensor.ready)
        good_samples = 0U;
    if (sensor.sample_seen)
        age = (uint32)(now - sensor.last_sample_tick);
    if (read != E_OK && age >= 150U)
        good_samples = 0U;
    if (!sensor.ready)
        health = sensor.last_fault == 2U   ? SENSOR_READ_FAULT
                 : sensor.last_fault == 1U ? SENSOR_INIT_FAULT
                                           : SENSOR_INITIALIZING;
    else if (!sensor.sample_seen || age >= 150U)
        health = SENSOR_STALE;
    else if (good_samples < 3U)
        health = SENSOR_RECOVERING;
    else
        health = SENSOR_HEALTHY;
    (void)Rte_Call_AirbagS_Buzzer_SetAlarm(deploy);
    const uint8 age_10ms = (uint8)((age >= 2550U) ? 255U : age / 10U);
    const uint8 tx_seq = Rte_Call_AirbagS_Com_GetDeploySeqCounter();
    const Std_ReturnType tx_result =
        Rte_Call_AirbagS_Com_SendHealth(deploy, health, sensor.init_step, age_10ms);
    if ((uint32)(now - last_print) >= 1000U)
    {
        Uart_Stats u;
        Uart_GetStats(&u);
        last_print = now;
        uint8 trace[8] = {(deploy != FALSE) ? 1U : 0U, tx_seq, health, sensor.init_step,
                          age_10ms, 0U, 0U, 0U};
        Protocol_Seal(0x111U, trace, SystemHealth_GetSession());
        Rte_Call_AirbagS_Det_Logf(
            "[AIR TX MAIN] ID=0x111 DLC=8 DEPLOY=%u SEQ=%u HEALTH=%u AGE10=%u "
            "RESULT=%s RAW=%02X %02X %02X %02X %02X %02X %02X %02X",
            deploy, tx_seq, health, age_10ms, (tx_result == E_OK) ? "ENQUEUE" : "REJECTED",
            trace[0], trace[1], trace[2], trace[3], trace[4], trace[5], trace[6], trace[7]);
        Rte_Call_AirbagS_Det_Logf(
            "[AIR HEALTH] DEPLOY=%u HEALTH=%u AGE=%lu STEP=%u GOOD=%u SAMPLE=%lu ERR=%lu "
            "MG=%d,%d,%d DROP=%lu LOOP=%lu SEQ_NEXT=%u TX_ENQUEUE=%lu TX_FAIL=%lu",
            deploy, health, (unsigned long)age, sensor.init_step, good_samples,
            (unsigned long)sensor.sample_count, (unsigned long)sensor.read_errors, axes.x, axes.y,
            axes.z, (unsigned long)u.droppedRecords, (unsigned long)SystemHealth_GetCycleMaxMs(),
            (unsigned int)Rte_Call_AirbagS_Com_GetDeploySeqCounter(),
            (unsigned long)Rte_Call_AirbagS_Com_GetDeployTxOkCount(),
            (unsigned long)Rte_Call_AirbagS_Com_GetDeployTxFailCount());
    }
    if ((uint32)(now - last_diag) >= 1000U)
    {
        Can_DebugStatusType d;
        last_diag = now;
        if (Rte_Call_AirbagS_CanIf_GetDebugStatus(&d) == E_OK)
        {
            (void)Rte_Call_AirbagS_Com_SendCanDiagStatus(&d);
            Rte_Call_AirbagS_Det_Logf(
                "[AIR CAN] NODE=AIRBAG ID=0x213 LEC=%u TEC=%u REC=%u EWGF=%u EPVF=%u BOFF=%u STATE=%u MODE=%u",
                d.lec, d.tec, d.rec, d.ewgf, d.epvf, d.boff,
                (unsigned int)d.errorState, (unsigned int)d.controllerMode);
        }
    }
}
