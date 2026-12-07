#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define I2C_CR1_STOP (1UL<<9)
#define I2C_CR1_ACK (1UL<<10)
#define I2C_CR1_POS (1UL<<11)
#define I2C_SR1_BTF (1UL<<2)
#define I2C_SR1_RXNE (1UL<<6)
#define I2C_SR2_BUSY (1UL<<1)
typedef struct { volatile uint32_t CR1, SR1, SR2, DR; } FakeI2c;
static FakeI2c peripheral;
#define I2C1 (&peripheral)
static unsigned irq_mask, initial_irq, length, position, available, receiver;
static unsigned stop_seen, abort_seen, calls, fail_at, checks, bad, final_rxne;
static uint8_t bytes[256];

static void Require(int ok, const char *message)
{
    if (!ok) { fprintf(stderr, "MODEL_FAIL: %s len=%u pos=%u call=%u\n", message,length,position,calls); exit(2); }
}
static int Fault(void) { return ++calls == fail_at; }
static uint32_t I2C_SaveIrq(void) { uint32_t old=irq_mask; irq_mask=1U; return old; }
static void I2C_RestoreIrq(uint32_t old) { irq_mask=old; }
static void I2C_ClearErrors(void) { }
static void I2C_ClearADDR(void)
{
    if (receiver && length==2U) {
        Require(irq_mask==1U, "ADDR two-byte critical section");
        Require((I2C1->CR1 & (I2C_CR1_ACK|I2C_CR1_POS)) == (I2C_CR1_ACK|I2C_CR1_POS), "POS/ACK before clearing ADDR");
    }
}
static uint8_t I2C_Start(void) { return Fault()?0U:1U; }
static uint8_t I2C_SendAddress(uint8_t address, uint8_t read)
{ (void)address; if (Fault()) return 0U; receiver=read; return 1U; }
static uint8_t I2C_WriteByte(uint8_t value) { (void)value; return Fault()?0U:1U; }
static void I2C_Stop(void)
{
    Require(irq_mask==1U, "STOP protected from interruption");
    Require((I2C1->CR1&I2C_CR1_ACK)==0U, "last byte NACK enabled");
    Require(position==(length>1U?length-2U:0U), "STOP at correct remaining count");
    stop_seen++; I2C1->CR1|=I2C_CR1_STOP;
}
static void I2C_Abort(void)
{ abort_seen++; I2C1->CR1=(I2C1->CR1|I2C_CR1_ACK)&~I2C_CR1_POS; }
static uint8_t I2C_WaitSet(volatile uint32_t *reg, uint32_t flag)
{
    (void)reg;
    Require(irq_mask==initial_irq, "no waits in newly masked critical section");
    if (Fault()) return 0U;
    if (!receiver) return 1U;
    if (flag==I2C_SR1_BTF) {
        Require(length-position>=2U, "BTF requires two pending bytes"); available=2U;
    } else if (flag==I2C_SR1_RXNE) {
        Require(length-position>=1U, "RXNE has pending byte");
        if (position==length-1U) {
            Require(stop_seen==1U, "last byte received after STOP requested"); final_rxne++;
        }
        if (available==0U) available=1U;
    } else Require(0,"unexpected flag");
    return 1U;
}
static uint8_t I2C_WaitClear(volatile uint32_t *reg, uint32_t flag)
{
    Require(irq_mask==initial_irq, "wait-clear restores original IRQ mask");
    if (Fault()) return 0U;
    if (reg==&I2C1->CR1 && flag==I2C_CR1_STOP) {
        Require(position==length, "all bytes read before STOP completion");
        Require((I2C1->CR1&I2C_CR1_ACK)==0U,"ACK not restored while STOP pending");
        I2C1->CR1 &= ~I2C_CR1_STOP;
    }
    return 1U;
}
static uint8_t Model_ReadDR(void)
{
    if (!available || position>=length) { bad++; return position?bytes[position-1U]:0U; }
    if (length>=3U && position==length-3U) {
        Require(irq_mask==1U, "N-2 read protected");
        Require((I2C1->CR1&I2C_CR1_ACK)==0U,"ACK clear before N-2 read");
    }
    if (length>1U && position==length-2U) Require(irq_mask==1U && stop_seen==1U,"N-1 protected after STOP");
    if (position==length-1U) Require(final_rxne==1U,"explicit final RXNE wait");
    available--; return bytes[position++];
}

/* ACTUAL_RECEIVE_FUNCTION */

static void Reset(unsigned len,unsigned mask,unsigned inject,unsigned seed)
{
    memset(&peripheral,0,sizeof(peripheral));
    initial_irq=irq_mask=mask; length=len; position=available=receiver=0U;
    stop_seen=abort_seen=calls=bad=final_rxne=0U; fail_at=inject;
    I2C1->CR1=I2C_CR1_ACK;
    for (unsigned i=0U;i<256U;i++) bytes[i]=(uint8_t)(seed+i*37U);
}
int main(void)
{
    static const unsigned lengths[]={1U,2U,3U,4U,6U,14U,255U};
    uint8_t output[256];
    for (unsigned m=0U;m<2U;m++) {
        for (unsigned k=0U;k<sizeof(lengths)/sizeof(lengths[0]);k++) {
            unsigned n=lengths[k];
            for (unsigned seed=0U;seed<3U;seed++) {
                Reset(n,m,0U,seed*83U); memset(output,0xCC,sizeof(output));
                Require(I2C_ReadRegMulti(0x68U,0x3BU,output,(uint8_t)n)==1U,"successful read");
                Require(memcmp(output,bytes,n)==0,"exact byte order/no duplicate");
                Require(output[n]==0xCCU,"buffer bound preserved");
                Require(irq_mask==m && !bad && !abort_seen && final_rxne==1U,"successful cleanup");
                Require((I2C1->CR1&(I2C_CR1_ACK|I2C_CR1_POS|I2C_CR1_STOP))==I2C_CR1_ACK,"ACK/POS/STOP final state"); checks++;
            }
            Reset(n,m,0U,42U); (void)I2C_ReadRegMulti(0x68U,0x3BU,output,(uint8_t)n);
            unsigned total_calls=calls;
            for (unsigned f=1U;f<=total_calls;f++) {
                Reset(n,m,f,42U);
                Require(I2C_ReadRegMulti(0x68U,0x3BU,output,(uint8_t)n)==0U,"injected timeout/error propagates");
                Require(irq_mask==m && abort_seen==1U,"failure cleanup restores IRQ");checks++;
            }
        }
        Reset(6U,m,0U,0U);Require(I2C_ReadRegMulti(0x68U,0x3BU,NULL,6U)==0U,"null buffer rejected");checks++;
        Reset(0U,m,0U,0U);Require(I2C_ReadRegMulti(0x68U,0x3BU,output,0U)==0U,"zero length rejected");checks++;
    }
    printf("HOST_I2C_RECEIVE_MODEL_PASS=%u\n",checks);return 0;
}
