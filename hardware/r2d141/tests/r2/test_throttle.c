#include <assert.h>
#include <stdio.h>
#include "Throttle.h"
int main(void)
{
    Throttle_State s;Throttle_Reset(&s);
    for(unsigned i=0;i<1000;i++)assert(!Throttle_Update(&s,(i%2)?60:140,20));
    Throttle_Reset(&s);assert(!Throttle_Update(&s,160,20));assert(!Throttle_Update(&s,160,20));assert(Throttle_Update(&s,160,20));
    assert(Throttle_Update(&s,100,20));assert(!Throttle_Update(&s,80,20));assert(Throttle_Filtered(&s)==0);
    assert(!Throttle_Update(&s,4095,1000));assert(!Throttle_Update(&s,4095,20));assert(Throttle_Update(&s,4095,20));
    assert(!Throttle_Update(&s,0,1));assert(!s.active);
    assert(!Throttle_Update(&s,4095,20));assert(!Throttle_Update(&s,100,20));
    assert(!Throttle_Update(&s,4095,20));assert(!Throttle_Update(&s,4095,20));assert(Throttle_Update(&s,4095,20));
    uint16_t old=Throttle_Filtered(&s);Throttle_Update(&s,100,20);assert(Throttle_Filtered(&s)<old && Throttle_Filtered(&s)>100);
    Throttle_Reset(&s);for(unsigned i=0;i<3;i++)Throttle_Update(&s,65535,20);assert(Throttle_Filtered(&s)<=4095);
    puts("THROTTLE_MODEL_PASS; immediate-neutral/hysteresis/qualification/filter/bounds");return 0;
}
