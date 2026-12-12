/* Send Ctrl-C to the controlled dialogue and wait for its cleanup marker. */
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 3)
        return 20;
    int signaled = 0;
    for (unsigned i = 0; i < 3000; ++i) {
        FILE *log = fopen(argv[1], "r");
        if (log) {
            char line[512];
            ULONG id = 0;
            int ready = 0, closed = 0;
            while (fgets(line, sizeof(line), log)) {
                if (!strncmp(line, "dialogue_task=", 14))
                    id = strtoul(line + 14, NULL, 10);
                ready |= strstr(line, argv[2]) != NULL;
                closed |= strncmp(line, "dialogue_closed=pass", 20) == 0;
            }
            fclose(log);
            if (closed)
                return signaled ? 0 : 20;
            if (id && ready && !signaled) {
                Forbid();
                struct Task *task = FindTaskByPID(id);
                if (task)
                    Signal(task, SIGBREAKF_CTRL_C);
                Permit();
                if (!task)
                    return 20;
                signaled = 1;
            }
        }
        Delay(1);
    }
    return 20;
}
