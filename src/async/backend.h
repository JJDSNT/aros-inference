#ifndef INF_ASYNC_BACKEND_H
#define INF_ASYNC_BACKEND_H

#include <libraries/inference.h>
#include "worker.h"
#include "../language/generation.h"

#ifdef __cplusplus
extern "C" {
#endif

LONG inf_async_pin(struct InfSession *session, const void *context,
                   ULONG operation, const struct InfRequest *request,
                   struct InfTensorInfo *output);
LONG inf_async_pin_generation(struct InfSession *session, const void *context);
LONG inf_async_generate(struct InfSession *session, InfLanguageRun *run,
                        const char *prompt, ULONG bytes, InfLanguagePiece *piece,
                        bool (*cancel)(void *), void *cancel_data, InfBackendTrace *trace);
void inf_async_unpin(struct InfSession *session);
void inf_async_reap_owner(struct Task *owner, ULONG id);
LONG inf_async_execute(struct InfSession *session, ULONG operation,
                       const struct InfRequest *request, InfWorker *worker,
                       InfQueueEntry *entry);

#ifdef __cplusplus
}
#endif
#endif
