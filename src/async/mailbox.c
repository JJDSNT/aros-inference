#include <proto/exec.h>
#include "mailbox.h"

bool inf_mailbox_open(InfMailbox *mailbox)
{
    mailbox->events = CreateMsgPort();
    if (!mailbox->events)
        return false;
    mailbox->receipts = CreateMsgPort();
    if (!mailbox->receipts) {
        DeleteMsgPort(mailbox->events);
        mailbox->events = NULL;
        return false;
    }
    return true;
}

void inf_mailbox_close(InfMailbox *mailbox)
{
    DeleteMsgPort(mailbox->receipts);
    DeleteMsgPort(mailbox->events);
    mailbox->receipts = NULL;
    mailbox->events = NULL;
}

void inf_mailbox_publish(InfMailbox *mailbox, const InfQueueEntry *entry)
{
    InfTerminalMessage *envelope = &mailbox->envelopes[entry->key.slot];
    envelope->message.mn_ReplyPort = mailbox->receipts;
    envelope->message.mn_Length = sizeof(*envelope);
    envelope->key = entry->key;
    envelope->canceled = entry->canceled;
    envelope->effects_started = entry->effects_started;
    PutMsg(mailbox->events, &envelope->message);
}

InfQueueEntry *inf_mailbox_receipt(InfMailbox *mailbox, InfQueue *queue)
{
    struct Message *message = GetMsg(mailbox->receipts);
    if (!message)
        return NULL;
    for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i) {
        InfTerminalMessage *envelope = &mailbox->envelopes[i];
        if (message == &envelope->message && envelope->key.slot == i)
            return inf_queue_find(queue, envelope->key);
    }
    return NULL;
}
