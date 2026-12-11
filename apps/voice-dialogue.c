/* Shell dialogue client. Owns conversation history above inference.library. */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>
#include <string.h>

enum { turn_limit = 4, line_size = 384, reply_size = 1024, token_limit = 32 };
struct Library *InferenceBase;

struct Turn {
    char user[line_size], reply[reply_size];
};

static int same_request(struct InfRequestID a, struct InfRequestID b)
{
    return a.slot == b.slot && a.generation == b.generation;
}

static LONG generate(struct InfContext *context, struct InfSession *session,
                     const char *prompt, char *reply)
{
    struct InfRequestID id;
    struct InfGeneration options = {sizeof(options), prompt, strlen(prompt), token_limit};
    LONG status = InfSubmitGenerationA(context, session, &options, &id);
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
                       size_t count, const char *line)
{
    const char instruction[] = "Diálogo em português. O assistente responde de forma breve.\n";
    memcpy(prompt, instruction, sizeof(instruction));
    size_t used = sizeof(instruction) - 1;
    for (size_t i = 0; i < count; ++i)
        if (!append(prompt, capacity, &used, "Usuário: %s\nAssistente: %s\n",
                    history[i].user, history[i].reply))
            return 0;
    return append(prompt, capacity, &used, "Usuário: %s\nAssistente:%s", line, "");
}

static int dialogue(struct InfContext *context, struct InfSession *session)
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
            continue;
        }
        if (!*line)
            continue;

        char prompt[4097], generated[reply_size];
        size_t first = count == turn_limit ? 1 : 0;
        LONG status;
        for (;;) {
            status = make_prompt(prompt, sizeof(prompt), history + first, count - first, line)
                ? generate(context, session, prompt, generated) : INF_INVALID;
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
        if (!*reply) {
            puts("reply=empty");
            continue;
        }
        printf("reply=%s\n", reply);
        printf("history_turns=%lu\n", (unsigned long)(count - first));
        fflush(stdout);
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
    if (argc != 2) {
        fputs("Usage: voice-dialogue model.gguf (one turn per line, /reset, /quit)\n", stderr);
        return 20;
    }
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    if (!InferenceBase)
        return 20;

    ULONG before = AvailMem(MEMF_ANY);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    LONG status = InfLoadModelFile(INF_BACKEND_LLAMA_CPU, INF_FORMAT_GGUF_V3,
                                   (CONST_STRPTR)argv[1], &model);
    if (status == INF_OK)
        status = InfCreateSession(model, &session, NULL);
    if (status == INF_OK)
        status = InfCreateContext(&context);
    int passed = status == INF_OK;
    if (passed) {
        printf("guest_free_before=%lu guest_free_loaded=%lu\n",
               (unsigned long)before, (unsigned long)AvailMem(MEMF_ANY));
        passed = dialogue(context, session);
    } else {
        fprintf(stderr, "Dialogue startup failed: %ld\n", (long)status);
    }
    if (context && InfCloseContext(context) != INF_OK)
        passed = 0;
    if (session && InfReleaseSession(session) != INF_OK)
        passed = 0;
    if (model && InfReleaseModel(model) != INF_OK)
        passed = 0;
    RemLibrary(InferenceBase);
    CloseLibrary(InferenceBase);
    Forbid();
    int expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    if (passed && expunged)
        puts("dialogue_closed=pass");
    return passed && expunged ? 0 : 20;
}
