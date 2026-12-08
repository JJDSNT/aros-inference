#include <pthread.h>
#include <stdio.h>
#include <exec/types.h>
LONG E4RunProbe(CONST_STRPTR path)
{
    pthread_mutex_t mutex;
    if (pthread_mutex_init(&mutex, 0))
        return 20;
    pthread_mutex_destroy(&mutex);
    FILE *file = fopen((const char *)path, "rb");
    return file ? fclose(file) : 20;
}
