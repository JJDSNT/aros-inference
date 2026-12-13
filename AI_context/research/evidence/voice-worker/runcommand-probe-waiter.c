#include <stdio.h>
#include <stdlib.h>
#include <proto/exec.h>
#include <proto/dos.h>
int main(int argc, char **argv)
{
    char *buffer = malloc(1 << 20);
    printf("waiter_start argc=%d arg=%s buffer=%d\n", argc, argc > 1 ? argv[1] : "-", buffer != NULL);
    fflush(stdout);
    for (int i = 0; i < 500; ++i) {
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
            printf("waiter_interrupted after=%d\n", i);
            fflush(stdout);
            free(buffer);
            return 6;
        }
        Delay(1);
    }
    puts("waiter_timeout");
    free(buffer);
    return 0;
}
