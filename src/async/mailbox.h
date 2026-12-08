#ifndef INF_ASYNC_MAILBOX_H
#define INF_ASYNC_MAILBOX_H

#include <exec/ports.h>
#include "requests.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    struct Message message;
    InfQueueKey key;
    bool canceled;
    bool effects_started;
} InfTerminalMessage;

typedef struct {
    struct MsgPort *events;
    struct MsgPort *receipts;
    struct MsgPort passive_events;
    struct MsgPort passive_receipts;
    bool passive;
    InfTerminalMessage envelopes[INF_QUEUE_SLOTS];
} InfMailbox;

/* The owner creates and destroys the ports. Keep both valid through drain. */
bool inf_mailbox_open(InfMailbox *mailbox);
/* Passive ports are owned by the context and carry no task or signal bit. */
void inf_mailbox_open_passive(InfMailbox *mailbox);
void inf_mailbox_close(InfMailbox *mailbox);
/* Call once per terminal transition with the scheduler lock held. */
void inf_mailbox_publish(InfMailbox *mailbox, const InfQueueEntry *entry);
/* Returns the matching entry for the caller to acknowledge under lock. */
InfQueueEntry *inf_mailbox_receipt(InfMailbox *mailbox, InfQueue *queue);

#ifdef __cplusplus
}
#endif
#endif
