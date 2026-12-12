#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Runtime state only: never persisted or sent as a native memory block. */
typedef struct {
    UInt32 Sequence;
    UInt32 PendingSequence;
    UInt32 PendingMask;
    UInt32 PendingPriority;
    Timestamp SentAt;
} DBSyncState;

UInt32 DBSyncBegin(
    DBSyncState* State,
    UInt32 Mask,
    UInt32 Priority,
    Timestamp Now
);

Bool DBSyncComplete(
    DBSyncState* State,
    UInt32 Sequence,
    UInt32 FailureMask,
    UInt32* RetryMask,
    UInt32* RetryPriority
);

Bool DBSyncRecover(
    DBSyncState* State,
    Timestamp Now,
    Timestamp Timeout,
    Bool Connected,
    UInt32* RetryMask,
    UInt32* RetryPriority
);

/* Moves a timed out or disconnected pending request back into SyncMask. */
Bool DBSyncUpdate(
    DBSyncState* State,
    UInt32* SyncMask,
    UInt32* SyncPriority,
    Timestamp Now,
    Timestamp Timeout,
    Bool Connected
);

/* Starts a request for SyncMask and clears it; returns 0 while a request is pending. */
UInt32 DBSyncSend(
    DBSyncState* State,
    UInt32* SyncMask,
    UInt32* SyncPriority,
    Timestamp Now
);

/* Applies an acknowledgement; failed parts are merged back into SyncMask. Stale sequences are ignored. */
Bool DBSyncAcknowledge(
    DBSyncState* State,
    UInt32* SyncMask,
    UInt32* SyncPriority,
    UInt32 Sequence,
    UInt32 FailureMask
);

/* Payload length of the blocks selected by Mask, in bit order; false if Mask has a bit without a block. */
Bool DBSyncGetDataLength(
    UInt32 Mask,
    Int32* BlockLengths,
    Int32 BlockCount,
    Int32* Length
);

EXTERN_C_END
