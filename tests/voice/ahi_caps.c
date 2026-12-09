/* Read-only AHI audio database probe. Does not start capture or playback. */
#include <devices/ahi.h>
#include <proto/ahi.h>
#include <proto/exec.h>
#include <stdio.h>

struct Library *AHIBase;

int main(void)
{
    struct MsgPort *port = CreateMsgPort();
    if (!port)
        return 1;
    struct AHIRequest *request = (struct AHIRequest *)CreateIORequest(port, sizeof(*request));
    int status = 1;
    if (request) {
        request->ahir_Version = 4;
        if (OpenDevice((CONST_STRPTR)AHINAME, AHI_NO_UNIT, (struct IORequest *)request, 0) == 0) {
            AHIBase = (struct Library *)request->ahir_Std.io_Device;
            unsigned modes = 0, recordable = 0;
            ULONG id = AHI_INVALID_ID;
            while (modes < 128 && (id = AHI_NextAudioID(id)) != AHI_INVALID_ID) {
                char name[80] = {0};
                BOOL record = FALSE, duplex = FALSE;
                if (!AHI_GetAudioAttrs(id, NULL, AHIDB_BufferLen, sizeof(name),
                                       AHIDB_Name, (IPTR)name, AHIDB_Record, (IPTR)&record,
                                       AHIDB_FullDuplex, (IPTR)&duplex, TAG_DONE))
                    break;
                name[sizeof(name) - 1] = 0;
                printf("ahi id=%08lx record=%d duplex=%d name=%s\n",
                       (unsigned long)id, !!record, !!duplex, name);
                ++modes;
                recordable += !!record;
            }
            printf("modes=%u recording_advertised=%u\n", modes, recordable);
            status = id != AHI_INVALID_ID;
            CloseDevice((struct IORequest *)request);
        } else {
            puts("ahi.device open failed");
        }
        DeleteIORequest((struct IORequest *)request);
    }
    DeleteMsgPort(port);
    return status;
}
