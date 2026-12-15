/* Shared native library state using the runtime selected by the test link. */
#include <aros/symbolsets.h>
#include <exec/semaphores.h>
#include <proto/exec.h>
#include <stdlib.h>
#include <sys/stat.h>

static struct SignalSemaphore lock;
static long *shared;

static int initialize(struct ExecBase *base)
{
    (void)base;
    InitSemaphore(&lock);
    return TRUE;
}

static void destroy(struct ExecBase *base)
{
    (void)base;
    free(shared);
}

ADD2INIT(initialize, 0);
ADD2EXIT(destroy, 0);

LONG CrtProbeCheck(ULONG action)
{
    char *end;
    const long token = strtol("41263", &end, 10);
    if (*end || token != 41263)
        return -1;

    LONG result = 0;
    ObtainSemaphore(&lock);
    if (action == 0) {
        if (!shared)
            shared = malloc(sizeof(*shared));
        if (shared) {
            *shared = token;
            umask(0123);
        }
    }
    if (action < 2) {
        result = shared && *shared == token;
    } else {
        free(shared);
        shared = NULL;
        result = 1;
    }
    ReleaseSemaphore(&lock);
    return result;
}
