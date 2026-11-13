#include "Dio.h"
#include "Reg.h"

/* STM32F1 configures each GPIO pin with one 4-bit field in CRL/CRH. */
static void Dio_ConfigPin(GPIO_t *port, uint8_t pin, uint32_t config)
{
    volatile uint32_t *cr = (pin < 8U) ? &port->CRL : &port->CRH;
    uint32_t shift = ((uint32_t)pin & 7UL) * 4UL;
    uint32_t mask = 0xFUL << shift;

    *cr = (*cr & ~mask) | ((config & 0xFUL) << shift);
}

void Dio_Init(void)
{
    /* Pin assignment is a provisional software mapping; the schematic/wiring
     * still needs confirmation. Avoid PD0/PD1 because they are HSE pins.
     * CAN1 uses its default F1 mapping PA11=RX, PA12=TX.
     */
    RCC->APB2ENR |= RCC_APB2ENR_AFIOEN
                  | RCC_APB2ENR_GPIOAEN
                  | RCC_APB2ENR_GPIOBEN;
    (void)RCC->APB2ENR;

    /* Keep CAN1 on default mapping PA11/PA12 (CAN_REMAP = 00). */
    AFIO->MAPR = 0U; /* All default mappings; keep full SWJ enabled. */

    /* PA2 = USART2_TX (alternate-function push-pull, 50 MHz). */
    Dio_ConfigPin(GPIOA, 2U, GPIO_CFG_AF_PP_50MHZ);

    /* PA3 = USART2_RX (input with pull-up). On F1 the pull-up is selected
     * by the input-pull configuration plus ODR=1. */
    Dio_ConfigPin(GPIOA, 3U, GPIO_CFG_INPUT_PUPD);
    GPIOA->ODR |= (1UL << 3U);

    /* PA4 = ADC1_IN4, analog input. */
    Dio_ConfigPin(GPIOA, 4U, GPIO_CFG_INPUT_ANALOG);

    /* Leave I2C pins released; I2c_Init connects AF outputs after setup. */
    Dio_ConfigPin(GPIOB, 6U, GPIO_CFG_INPUT_FLOAT);
    Dio_ConfigPin(GPIOB, 7U, GPIO_CFG_INPUT_FLOAT);

    /* PB0/PB1 = provisional active-low brake/direction switches. */
    Dio_ConfigPin(GPIOB, 0U, GPIO_CFG_INPUT_PUPD);
    Dio_ConfigPin(GPIOB, 1U, GPIO_CFG_INPUT_PUPD);
    GPIOB->ODR |= (1UL << 0U) | (1UL << 1U);

    /* Keep CAN RX recessive when no transceiver drives the pin. */
    GPIOA->ODR |= (1UL << 11U);
    Dio_ConfigPin(GPIOA, 11U, GPIO_CFG_INPUT_PUPD);
    Dio_ConfigPin(GPIOA, 12U, GPIO_CFG_AF_PP_50MHZ);
}

uint8 Dio_ReadChannel(Dio_ChannelType ChannelId)
{
    switch (ChannelId) {
    case DIO_CHANNEL_BRAKE_SW:
        return (uint8)(((GPIOB->IDR & (1UL << 0U)) == 0U) ? 1U : 0U);
    case DIO_CHANNEL_DIRECTION_SW:
        return (uint8)(((GPIOB->IDR & (1UL << 1U)) == 0U) ? 1U : 0U);
    default:
        return 0U;
    }
}
