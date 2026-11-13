#include "Dio.h"
#include "Reg.h"
static uint8_t direction_state = 255U;
static uint32_t direction_changes;
void Dio_Init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN | RCC_APB2ENR_IOPDEN;
    AFIO->MAPR = (2UL << 24U); /* Default mappings, SWD on, JTAG off. */
    GPIOA->CRL &= ~((0xFUL<<(4U*4U)) | (0xFUL<<(5U*4U)));
    GPIOA->CRL |=  ((0x2UL<<(4U*4U)) | (0x2UL<<(5U*4U))); /* PA4 PA5 output */
    /* Preload both direct inputs LOW before switching GPIO mode. */
    GPIOB->BSRR = 3UL << 16U;
    GPIOB->CRL &= ~((0xFUL<<(0U*4U)) | (0xFUL<<(1U*4U)));
    GPIOB->CRL |=  ((0x2UL<<(0U*4U)) | (0x2UL<<(1U*4U))); /* PB0 PB1 output */
    direction_state = 255U; direction_changes = 0U;
    Dio_WriteMotor1(0,0); Dio_WriteMotor2(0,0);
}
void Dio_WriteMotor1(uint8_t in1, uint8_t in2)
{
    uint8_t next = (uint8_t)((in1 ? 1U : 0U) | (in2 ? 2U : 0U));
    if (next == 3U) next = 0U;
    if (next != direction_state) {
        /* One BSRR write changes both pins without a software intermediate 11. */
        GPIOB->BSRR = (uint32_t)next | ((uint32_t)(3U & ~next) << 16U);
        if (direction_state != 255U) direction_changes++;
        direction_state = next;
    }
}
uint8_t Dio_GetMotor1State(void) { return direction_state == 255U ? 0U : direction_state; }
uint32_t Dio_GetMotor1Changes(void) { return direction_changes; }
void Dio_WriteMotor2(uint8_t in1, uint8_t in2)
{ 
    if(in1) GPIOA->BSRR=(1UL<<5); 
    else GPIOA->BRR=(1UL<<5); 
    
    if(in2) GPIOA->BSRR=(1UL<<4); 
    else GPIOA->BRR=(1UL<<4); 
}
