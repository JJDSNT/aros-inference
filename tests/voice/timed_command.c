/* Matched-SDK timing wrapper for existing native contention clients. */
#include <dos/dostags.h>
#include <proto/dos.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>
#include <time.h>

static int64_t now_us(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return -1;
    return (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000;
}

static int ready(const char *path, const char *marker)
{
    if (!marker) {
        struct stat info;
        return stat(path, &info) == 0 && info.st_size > 0;
    }
    FILE *file = fopen(path, "r");
    if (!file)
        return 0;
    char line[256];
    int found = 0;
    while (fgets(line, sizeof(line), file) && !found)
        found = strncmp(line, marker, strlen(marker)) == 0;
    fclose(file);
    return found;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 4)
        return 2;
    if (argc >= 3) {
        unsigned attempt;
        for (attempt = 0; attempt < 500; ++attempt) {
            if (ready(argv[2], argc == 4 ? argv[3] : NULL))
                break;
            Delay(1);
        }
        if (attempt == 500) {
            puts("replay did not produce audio before timeout");
            return 1;
        }
    }
    int64_t start = now_us();
    printf("command_start_us=%" PRId64 "\n", start);
    fflush(stdout);
    LONG status = SystemTags((CONST_STRPTR)argv[1], TAG_DONE);
    int64_t end = now_us();
    printf("command_end_us=%" PRId64 " status=%ld\n", end, (long)status);
    return start < 0 || end < start || status != 0;
}
