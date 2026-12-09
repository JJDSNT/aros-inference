/* Send one complete native-endian stereo S16 test signal through ahi.device. */
#include <devices/ahi.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    enum { bytes = 44100 * 4 * 3 };
    if (argc != 2)
        return 2;
    FILE *input = fopen(argv[1], "rb");
    void *pcm = malloc(bytes);
    if (!input || !pcm || fread(pcm, 1, bytes, input) != bytes || fgetc(input) != EOF) {
        if (input)
            fclose(input);
        free(pcm);
        return 1;
    }
    fclose(input);

    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *request = port ? (struct AHIRequest *)CreateIORequest(port, sizeof(*request)) : NULL;
    int status = 1;
    if (request) {
        request->ahir_Version = 4;
        struct IORequest *io = (struct IORequest *)request;
        int error = OpenDevice((CONST_STRPTR)AHINAME, 0, io, 0);
        printf("ahi_unit=0 open=%d\n", error);
        if (!error) {
            request->ahir_Std.io_Command = CMD_WRITE;
            request->ahir_Std.io_Data = pcm;
            request->ahir_Std.io_Length = bytes;
            request->ahir_Frequency = 44100;
            request->ahir_Type = AHIST_S16S;
            request->ahir_Volume = 0x10000;
            request->ahir_Position = 0x8000;
            error = DoIO(io);
            printf("write=%d bytes=%lu\n", error, (unsigned long)request->ahir_Std.io_Actual);
            status = error != 0 || request->ahir_Std.io_Actual != bytes;
            CloseDevice(io);
        }
        DeleteIORequest((struct IORequest *)request);
    }
    if (port)
        DeleteMsgPort(port);
    free(pcm);
    return status;
}
