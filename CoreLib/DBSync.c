#include "DBSync.h"

static Void DBSyncClearPending(
    DBSyncState* State
) {
    State->PendingSequence = 0;
    State->PendingMask = 0;
    State->PendingPriority = 0;
    State->SentAt = 0;
}

UInt32 DBSyncBegin(
    DBSyncState* State,
    UInt32 Mask,
    UInt32 Priority,
    Timestamp Now
) {
    if (!Mask || State->PendingMask) return 0;

    State->Sequence += 1;
    if (State->Sequence == 0) State->Sequence += 1;

    State->PendingSequence = State->Sequence;
    State->PendingMask = Mask;
    State->PendingPriority = Priority;
    State->SentAt = Now;
    return State->PendingSequence;
}

Bool DBSyncComplete(
    DBSyncState* State,
    UInt32 Sequence,
    UInt32 FailureMask,
    UInt32* RetryMask,
    UInt32* RetryPriority
) {
    *RetryMask = 0;
    *RetryPriority = 0;

    if (!State->PendingMask || Sequence != State->PendingSequence) return false;

    *RetryMask = FailureMask & State->PendingMask;
    *RetryPriority = (*RetryMask) ? State->PendingPriority : 0;
    DBSyncClearPending(State);
    return true;
}

Bool DBSyncRecover(
    DBSyncState* State,
    Timestamp Now,
    Timestamp Timeout,
    Bool Connected,
    UInt32* RetryMask,
    UInt32* RetryPriority
) {
    *RetryMask = 0;
    *RetryPriority = 0;

    if (!State->PendingMask) return false;
    if (Connected && Now >= State->SentAt && Now - State->SentAt < Timeout) return false;

    *RetryMask = State->PendingMask;
    *RetryPriority = State->PendingPriority;
    DBSyncClearPending(State);
    return true;
}

Bool DBSyncUpdate(
    DBSyncState* State,
    UInt32* SyncMask,
    UInt32* SyncPriority,
    Timestamp Now,
    Timestamp Timeout,
    Bool Connected
) {
    UInt32 RetryMask = 0;
    UInt32 RetryPriority = 0;
    if (!DBSyncRecover(State, Now, Timeout, Connected, &RetryMask, &RetryPriority)) return false;

    *SyncMask |= RetryMask;
    *SyncPriority |= RetryPriority;
    return true;
}

UInt32 DBSyncSend(
    DBSyncState* State,
    UInt32* SyncMask,
    UInt32* SyncPriority,
    Timestamp Now
) {
    UInt32 Sequence = DBSyncBegin(State, *SyncMask, *SyncPriority, Now);
    if (!Sequence) return 0;

    *SyncMask = 0;
    *SyncPriority = 0;
    return Sequence;
}

Bool DBSyncAcknowledge(
    DBSyncState* State,
    UInt32* SyncMask,
    UInt32* SyncPriority,
    UInt32 Sequence,
    UInt32 FailureMask
) {
    UInt32 RetryMask = 0;
    UInt32 RetryPriority = 0;
    if (!DBSyncComplete(State, Sequence, FailureMask, &RetryMask, &RetryPriority)) return false;

    *SyncMask |= RetryMask;
    *SyncPriority |= RetryPriority;
    return true;
}

Bool DBSyncGetDataLength(
    UInt32 Mask,
    Int32* BlockLengths,
    Int32 BlockCount,
    Int32* Length
) {
    *Length = 0;

    if (BlockCount < 32 && (Mask >> BlockCount)) return false;

    for (Int32 Index = 0; Index < BlockCount; Index++) {
        if (Mask & (1u << Index)) *Length += BlockLengths[Index];
    }

    return true;
}
