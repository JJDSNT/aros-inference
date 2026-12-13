#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static uint32_t bits(float f){uint32_t u;memcpy(&u,&f,4);return u;}
int main(void){
    for (int i = 0; i <= 40000; ++i) {
        volatile float x = -40.0f + (float)i * 0.001f;
        printf("%08x %08x\n", bits(x), bits(expf(x)));
    }
    return 0;
}
