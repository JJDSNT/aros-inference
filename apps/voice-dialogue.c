/* Shell dialogue client. Owns conversation history above inference.library. */
#include <devices/ahi.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { turn_limit = 4, line_size = 384, reply_size = 1024, token_limit = 32 };
struct Library *InferenceBase;

struct Turn {
    char user[line_size], reply[reply_size];
};

static double wall_seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return -1;
    return now.tv_sec + now.tv_nsec * 1e-9;
}

static int same_request(struct InfRequestID a, struct InfRequestID b)
{
    return a.slot == b.slot && a.generation == b.generation;
}

static LONG generate(struct InfContext *context, struct InfSession *session,
                     const char *prompt, char *reply, int chatml, ULONG *tokens)
{
    struct InfRequestID id;
    struct InfGenerationOptions options = {
        {chatml ? sizeof(options) : sizeof(options.base), prompt, strlen(prompt), token_limit},
        chatml ? INF_GENERATION_PARSE_SPECIAL : 0
    };
    LONG status = InfSubmitGenerationA(context, session, &options.base, &id);
    if (status != INF_OK)
        return status;

    ULONG length = 0, sequence = 0, final_sequence = 0;
    int terminal = 0, valid = 1;
    struct InfAsyncStatus completion;
    ULONG signal = InfCompletionSignal(context);
    while (!terminal || sequence < final_sequence) {
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)
            InfCancel(context, &id);
        char piece[reply_size];
        struct InfPartial partial;
        LONG next = InfGetPartial(context, &id, &partial, piece, sizeof(piece));
        if (next == INF_OK) {
            if (partial.type != INF_PARTIAL_UTF8_BYTES || partial.sequence != sequence + 1 ||
                partial.bytes >= reply_size - length || memchr(piece, 0, partial.bytes)) {
                valid = 0;
                InfCancel(context, &id);
            } else if (valid) {
                memcpy(reply + length, piece, partial.bytes);
                length += partial.bytes;
            }
            if (InfAckPartial(context, &id, partial.sequence) != INF_OK)
                return INF_EXECUTION_FAILED;
            sequence = partial.sequence;
        } else if (next != INF_EMPTY) {
            return next;
        }
        if (!terminal) {
            LONG result = InfGetCompletion(context, &completion);
            if (result == INF_OK) {
                if (!same_request(id, completion.id) ||
                    InfGetLastSequence(context, &id, &final_sequence) != INF_OK)
                    return INF_EXECUTION_FAILED;
                terminal = 1;
            } else if (result != INF_EMPTY) {
                return result;
            }
        }
        if (next == INF_EMPTY && (!terminal || sequence < final_sequence) &&
            (Wait(signal | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C))
            InfCancel(context, &id);
    }
    if (InfAckCompletion(context, &id) != INF_OK || InfReleaseRequest(context, &id) != INF_OK)
        return INF_EXECUTION_FAILED;
    *tokens = sequence;
    reply[length] = 0;
    return valid ? completion.status : INF_EXECUTION_FAILED;
}

static int append(char *prompt, size_t capacity, size_t *used, const char *format,
                  const char *user, const char *reply)
{
    int count = snprintf(prompt + *used, capacity - *used, format, user, reply);
    if (count < 0 || (size_t)count >= capacity - *used)
        return 0;
    *used += count;
    return 1;
}

static int make_prompt(char *prompt, size_t capacity, const struct Turn *history,
                       size_t count, const char *line, int chatml)
{
    const char *instruction = chatml
        ? "<|im_start|>system\nVocê é um assistente brasileiro. Fale com a pessoa usando você "
          "e responda em uma frase breve."
          "<|im_end|>\n"
        : "Diálogo em português. O assistente responde de forma breve.\n";
    const char *turn_format = chatml
        ? "<|im_start|>user\n%s<|im_end|>\n<|im_start|>assistant\n%s<|im_end|>\n"
        : "Usuário: %s\nAssistente: %s\n";
    const char *request_format = chatml
        ? "<|im_start|>user\n%s<|im_end|>\n<|im_start|>assistant\n%s"
        : "Usuário: %s\nAssistente:%s";
    strcpy(prompt, instruction);
    size_t used = strlen(instruction);
    for (size_t i = 0; i < count; ++i)
        if (!append(prompt, capacity, &used, turn_format, history[i].user, history[i].reply))
            return 0;
    return append(prompt, capacity, &used, request_format, line, "");
}

/* Shell helpers exchange bounded files in a private RAM directory. */
static int speak(const char *reply, double turn_start)
{
    char dir[64], path[96], command[512];
    snprintf(dir, sizeof(dir), "RAM:voice-%p", (void *)FindTask(NULL));
    BPTR lock = CreateDir((CONST_STRPTR)dir);
    if (!lock)
        return 0;
    UnLock(lock);
    snprintf(path, sizeof(path), "%s/text", dir);
    FILE *file = fopen(path, "wb");
    int ok = file != NULL;
    if (file) {
        ok = fputs(reply, file) >= 0;
        ok = fclose(file) == 0 && ok;
    }
    BPTR input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    ok = input && ok;
    if (ok) {
        snprintf(command, sizeof(command),
                 "C:piper-phonemize SYS:Voice SYS:Voice/faber.map %s/text %s/reply", dir, dir);
        ok = SystemTags((CONST_STRPTR)command, SYS_Input, input, TAG_DONE) == 0;
    }
    if (ok) {
        snprintf(command, sizeof(command),
                 "C:piper-pcm SYS:Voice/faber.ort --join-shared %s/reply %s/audio", dir, dir);
        ok = SystemTags((CONST_STRPTR)command, SYS_Input, input, TAG_DONE) == 0;
    }
    if (input)
        Close(input);
    snprintf(path, sizeof(path), "%s/audio", dir);
    static int16_t pcm[22050 * 20];
    size_t bytes = 0;
    if (ok) {
        file = fopen(path, "rb");
        if (file) {
            bytes = fread(pcm, 1, sizeof(pcm), file);
            ok = bytes && bytes % 2 == 0 && fgetc(file) == EOF && !ferror(file);
            fclose(file);
        } else {
            ok = 0;
        }
    }
    if (ok) {
        struct MsgPort *port = CreateMsgPort();
        struct AHIRequest *request = port ?
            (struct AHIRequest *)CreateIORequest(port, sizeof(*request)) : NULL;
        ok = 0;
        if (request) {
            struct IORequest *io = (struct IORequest *)request;
            request->ahir_Version = 4;
            if (!OpenDevice((CONST_STRPTR)AHINAME, 0, io, 0)) {
                request->ahir_Std.io_Command = CMD_WRITE;
                request->ahir_Std.io_Data = pcm;
                request->ahir_Std.io_Length = bytes;
                request->ahir_Frequency = 22050;
                request->ahir_Type = AHIST_M16S;
                request->ahir_Volume = 0x10000;
                request->ahir_Position = 0x8000;
                printf("audio_submit_wall_seconds=%.6f guest_free=%lu\n", wall_seconds() - turn_start,
                       (unsigned long)AvailMem(MEMF_ANY));
                fflush(stdout);
                SendIO(io);
                ULONG signal = 1UL << port->mp_SigBit;
                while (!CheckIO(io)) {
                    if (Wait(signal | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
                        if (!CheckIO(io))
                            AbortIO(io);
                        break;
                    }
                }
                LONG status = WaitIO(io);
                printf("ahi_playback=%ld bytes=%lu\n", (long)status,
                       (unsigned long)request->ahir_Std.io_Actual);
                fflush(stdout);
                ok = !status && request->ahir_Std.io_Actual == bytes;
                CloseDevice(io);
                puts("ahi_closed=pass");
                fflush(stdout);
            }
            DeleteIORequest(io);
        }
        if (port)
            DeleteMsgPort(port);
    }
    /* Numbered outputs are contiguous even if the phonemizer fails mid-job. */
    for (unsigned i = 1;; ++i) {
        snprintf(path, sizeof(path), "%s/reply-%u.in", dir, i);
        if (remove(path))
            break;
    }
    snprintf(path, sizeof(path), "%s/reply.count", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/audio", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/text", dir);
    remove(path);
    int removed = DeleteFile((CONST_STRPTR)dir);
    printf("spoken_workspace_removed=%d\n", removed != 0);
    fflush(stdout);
    return removed && ok;
}

static int dialogue(struct InfContext *context, struct InfSession *session, int chatml, int spoken)
{
    struct Turn history[turn_limit];
    size_t count = 0;
    char line[line_size];
    while (fgets(line, sizeof(line), stdin)) {
        char *end = strchr(line, '\n');
        if (!end && !feof(stdin)) {
            int character;
            while ((character = getchar()) != EOF && character != '\n')
                ;
            puts("input=too_long");
            continue;
        }
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "/quit"))
            break;
        if (!strcmp(line, "/reset")) {
            count = 0;
            puts("history=reset");
            fflush(stdout);
            continue;
        }
        if (!*line)
            continue;
        if (chatml && strstr(line, "<|")) {
            puts("input=reserved_marker");
            continue;
        }

        char prompt[4097], generated[reply_size];
        size_t first = count == turn_limit ? 1 : 0;
        LONG status;
        ULONG tokens = 0;
        double start = wall_seconds();
        for (;;) {
            status = make_prompt(prompt, sizeof(prompt), history + first, count - first, line, chatml)
                ? generate(context, session, prompt, generated, chatml, &tokens) : INF_INVALID;
            if (status != INF_INVALID || first == count)
                break;
            ++first;
        }
        if (status == INF_CANCELED || status == INF_INVALID) {
            printf("request_status=%ld\n", (long)status);
            continue;
        }
        if (status != INF_OK) {
            fprintf(stderr, "Generation failed: %ld\n", (long)status);
            return 0;
        }
        char *reply = generated + strspn(generated, " \t\r\n");
        reply[strcspn(reply, "\r\n")] = 0;
        if (!*reply || (chatml && strstr(reply, "<|"))) {
            puts("reply=empty");
            continue;
        }
        printf("reply=%s\n", reply);
        printf("history_turns=%lu\n", (unsigned long)(count - first));
        printf("generated_tokens=%lu request_wall_seconds=%.6f\n",
               (unsigned long)tokens, wall_seconds() - start);
        fflush(stdout);
        if (spoken && !speak(reply, start)) {
            fputs("Spoken reply failed\n", stderr);
            return 0;
        }
        count -= first;
        memmove(history, history + first, count * sizeof(*history));
        strcpy(history[count].user, line);
        strcpy(history[count].reply, reply);
        ++count;
    }
    return !ferror(stdin);
}

int main(int argc, char **argv)
{
    int spoken = argc == 3 && !strcmp(argv[2], "--speak");
    int chatml = spoken || (argc == 3 && !strcmp(argv[2], "--chatml"));
    if (argc != 2 && !chatml) {
        fputs("Usage: voice-dialogue model.gguf [--chatml|--speak] (one turn per line, /reset, /quit)\n", stderr);
        return 20;
    }
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library",
                              chatml ? INF_GENERATION_OPTIONS_VERSION : INF_E4_VERSION);
    if (!InferenceBase)
        return 20;

    ULONG before = AvailMem(MEMF_ANY);
    double start = wall_seconds();
    printf("guest_free_before_load=%lu largest=%lu\n", (unsigned long)before,
           (unsigned long)AvailMem(MEMF_LARGEST));
    fflush(stdout);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    LONG status = InfLoadModelFile(INF_BACKEND_LLAMA_CPU, INF_FORMAT_GGUF_V3,
                                   (CONST_STRPTR)argv[1], &model);
    printf("model_load_status=%ld\n", (long)status);
    fflush(stdout);
    if (status == INF_OK)
        status = InfCreateSession(model, &session, NULL);
    printf("session_open_status=%ld\n", (long)status);
    fflush(stdout);
    if (status == INF_OK)
        status = InfCreateContext(&context);
    int passed = status == INF_OK;
    if (passed) {
        printf("guest_free_before=%lu guest_free_loaded=%lu startup_wall_seconds=%.6f\n",
               (unsigned long)before, (unsigned long)AvailMem(MEMF_ANY), wall_seconds() - start);
        passed = dialogue(context, session, chatml, spoken);
    } else {
        fprintf(stderr, "Dialogue startup failed: %ld\n", (long)status);
    }
    if (context && InfCloseContext(context) != INF_OK)
        passed = 0;
    if (session && InfReleaseSession(session) != INF_OK)
        passed = 0;
    if (model && InfReleaseModel(model) != INF_OK)
        passed = 0;
    if (spoken) {
        puts("dialogue_handles_released");
        fflush(stdout);
    }
    RemLibrary(InferenceBase);
    CloseLibrary(InferenceBase);
    Forbid();
    int expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    if (passed && expunged)
        puts("dialogue_closed=pass");
    return passed && expunged ? 0 : 20;
}
