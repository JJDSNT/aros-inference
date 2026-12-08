#ifndef INF_LANGUAGE_LLAMA_H
#define INF_LANGUAGE_LLAMA_H

#include <exec/types.h>
#include "generation.h"

#ifdef __cplusplus
extern "C" {
#endif

struct InfLanguageSession;
LONG inf_llama_load(CONST_STRPTR path, void **model);
void inf_llama_release_model(void *model);
LONG inf_llama_create_session(void *model, struct InfLanguageSession **session);
void inf_llama_release_session(struct InfLanguageSession *session);
LONG inf_llama_slice(struct InfLanguageSession *session, InfLanguageRun *run,
                     const char *prompt, ULONG prompt_bytes, InfLanguagePiece *piece,
                     bool (*cancel)(void *), void *cancel_data);

#ifdef __cplusplus
}
#endif
#endif
