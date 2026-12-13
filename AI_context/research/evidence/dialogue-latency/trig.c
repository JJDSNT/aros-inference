#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static uint32_t bits(float f){uint32_t u;memcpy(&u,&f,4);return u;}
int main(void){
    volatile float base = 100000.0f;
    float scale = powf(base, -2.0f/64.0f);
    printf("scale %08x\n", bits(scale));
    unsigned long long h = 1469598103934665603ULL; unsigned diff = 0;
    for (int p = 0; p < 300; ++p) {
        float theta = (float)p;
        for (int i = 0; i < 32; ++i) {
            float c = cosf(theta), s = sinf(theta);
            printf("%d %d %08x %08x %08x\n", p, i, bits(theta), bits(c), bits(s));
            theta *= scale;
        }
    }
    (void)h; (void)diff;
    return 0;
}
