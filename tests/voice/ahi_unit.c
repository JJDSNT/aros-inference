/* Unit-level cancellation and simultaneous I/O against hosted ahi.device. */
#include <devices/ahi.h>
#include <exec/errors.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

enum { rate = 44100, frame_bytes = 4 };
static WORD playback[rate * 2 * 12];
static WORD capture[rate / 5 * 2];

static struct AHIRequest *open_unit(struct MsgPort *port)
{
    struct AHIRequest *request = (struct AHIRequest *)CreateIORequest(port, sizeof(*request));
    if (request) {
        request->ahir_Version = 4;
        if (!OpenDevice((CONST_STRPTR)AHINAME, 0, (struct IORequest *)request, 0))
            return request;
        DeleteIORequest((struct IORequest *)request);
    }
    return NULL;
}

static void close_unit(struct AHIRequest *request)
{
    if (request) {
        CloseDevice((struct IORequest *)request);
        DeleteIORequest((struct IORequest *)request);
    }
}

static void submit(struct AHIRequest *request, UWORD command, APTR buffer, ULONG length)
{
    request->ahir_Std.io_Command = command;
    request->ahir_Std.io_Data = buffer;
    request->ahir_Std.io_Length = length;
    request->ahir_Type = AHIST_S16S;
    request->ahir_Frequency = rate;
    request->ahir_Volume = 0x10000;
    request->ahir_Position = 0x8000;
    SendIO((struct IORequest *)request);
}

static int finish(struct AHIRequest *request, unsigned ticks, BOOL expect_abort, ULONG expected)
{
    struct IORequest *io = (struct IORequest *)request;
    for (unsigned tick = 0; tick < ticks && !CheckIO(io); ++tick)
        Delay(1);
    BOOL pending = !CheckIO(io);
    if (pending)
        AbortIO(io);
    int error = WaitIO(io);
    ULONG actual = request->ahir_Std.io_Actual;
    printf("pending=%d result=%d bytes=%lu target=%lu\n", !!pending, error,
           (unsigned long)actual, (unsigned long)expected);
    fflush(stdout);
    return expect_abort ? (!pending || error != IOERR_ABORTED || !actual || actual >= expected) :
                          (pending || error || actual != expected);
}

static int check(struct MsgPort *port, BOOL loss, BOOL read_first, BOOL underrun)
{
    struct AHIRequest *write = open_unit(port);
    struct AHIRequest *read = (loss || underrun) ? NULL : open_unit(port);
    int failed = 1;
    if (write && (loss || underrun || read)) {
        if (read_first)
            submit(read, CMD_READ, capture, sizeof(capture));
        submit(write, CMD_WRITE, playback, (loss || underrun) ? sizeof(playback) : rate * frame_bytes);
        if (read && !read_first)
            submit(read, CMD_READ, capture, sizeof(capture));
        failed = 0;
        if (read) {
            BOOL overlapping = !CheckIO((struct IORequest *)write);
            failed |= finish(read, 180, FALSE, sizeof(capture));
            printf("write_pending_at_read=%d\n", !!overlapping);
            failed |= !overlapping;
        }
        failed |= finish(write, loss ? 220 : underrun ? 850 : 180, loss, (loss || underrun) ? sizeof(playback) : rate * frame_bytes);
    }
    close_unit(read);
    close_unit(write);
    if (!loss || failed)
        return failed;

    write = open_unit(port);
    if (!write)
        return 1;
    submit(write, CMD_WRITE, playback, rate * frame_bytes);
    failed = finish(write, 180, FALSE, rate * frame_bytes);
    close_unit(write);
    return failed;
}

/* The baseline unit has four voices. A fifth equal-priority write
 * must advance while those voices remain occupied. */
static int check_silent(struct MsgPort *port)
{
    enum { voices = 4 };
    struct AHIRequest *writers[voices + 1] = {0};
    int failed = 0;
    for (unsigned i = 0; i <= voices; ++i) {
        writers[i] = open_unit(port);
        if (!writers[i]) {
            failed = 1;
            break;
        }
        ULONG bytes = i == voices ? rate * frame_bytes : sizeof(playback);
        submit(writers[i], CMD_WRITE, playback, bytes);
    }
    if (!failed) {
        failed = finish(writers[voices], 160, FALSE, rate * frame_bytes);
        unsigned occupied = 0;
        for (unsigned i = 0; i < voices; ++i)
            occupied += !CheckIO((struct IORequest *)writers[i]);
        printf("occupied_at_fifth_completion=%u\n", occupied);
        failed |= occupied != voices;
    }
    for (unsigned i = 0; i <= voices; ++i) {
        if (!writers[i])
            continue;
        if (i < voices) {
            struct IORequest *io = (struct IORequest *)writers[i];
            BOOL pending = !CheckIO(io);
            if (pending)
                AbortIO(io);
            int error = WaitIO(io);
            failed |= !pending || error != IOERR_ABORTED;
        }
        close_unit(writers[i]);
    }
    return failed;
}

int main(int argc, char **argv)
{
    BOOL loss = argc == 2 && strcmp(argv[1], "--loss") == 0;
    BOOL underrun = argc == 2 && strcmp(argv[1], "--xrun") == 0;
    BOOL silent = argc == 2 && strcmp(argv[1], "--silent") == 0;
    if (argc != 1 && !loss && !underrun && !silent)
        return 2;
    struct MsgPort *port = CreateMsgPort();
    if (!port)
        return 1;
    int failed = silent ? check_silent(port) : check(port, loss, FALSE, underrun);
    if (!loss && !underrun && !silent)
        failed |= check(port, FALSE, TRUE, FALSE);
    DeleteMsgPort(port);
    printf("status=%d\n", failed);
    return failed;
}
