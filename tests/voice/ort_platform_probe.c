#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>

int main(int argc, char **argv)
{
    struct stat info;
    struct timespec timestamp;
    void *aligned = NULL;
    if (argc != 2)
        return 2;
    int fd = open(argv[1], O_RDONLY);
    if (fd < 0)
        return 1;
    unsigned char bytes[16];
    int good = fstat(fd, &info) == 0 && info.st_size >= (off_t)sizeof(bytes) &&
               lseek(fd, 1, SEEK_SET) == 1 && read(fd, bytes, sizeof(bytes)) == sizeof(bytes);
    close(fd);
    good &= !posix_memalign(&aligned, 64, 128) && (uintptr_t)aligned % 64 == 0;
    good &= clock_gettime(CLOCK_MONOTONIC, &timestamp) == 0;
    free(aligned);
    printf("open/fstat/lseek/read, align64, monotonic: %s\n", good ? "PASS" : "FAIL");
    return !good;
}
