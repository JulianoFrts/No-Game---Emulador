#include "WorldSessions.h"

typedef struct _WorldSession {
    Int32 AccountID;
    Char Key[MAX_SESSIONKEY_LENGTH + 1];
    struct _WorldSession* Next;
} WorldSession;

Void WorldSessionRemember(ClientContextRef World, Int32 AccountID, CString SessionKey) {
    if (!World || AccountID < 1 || !SessionKey || !SessionKey[0]) return;
    for (WorldSession* Entry = World->Sessions; Entry; Entry = Entry->Next) {
        if (Entry->AccountID != AccountID) continue;
        strncpy(Entry->Key, SessionKey, MAX_SESSIONKEY_LENGTH); Entry->Key[MAX_SESSIONKEY_LENGTH] = 0;
        return;
    }
    WorldSession* Entry = calloc(1, sizeof(*Entry));
    if (!Entry) FatalError("World session allocation failed");
    Entry->AccountID = AccountID; strncpy(Entry->Key, SessionKey, MAX_SESSIONKEY_LENGTH);
    Entry->Next = World->Sessions; World->Sessions = Entry;
}
Bool WorldSessionForget(ClientContextRef World, Int32 AccountID, CString SessionKey) {
    if (!World || !SessionKey) return false;
    WorldSession** Link = &World->Sessions;
    while (*Link) {
        WorldSession* Entry = *Link;
        if (Entry->AccountID == AccountID && strncmp(Entry->Key, SessionKey, sizeof(Entry->Key)) == 0) {
            *Link = Entry->Next; free(Entry); return true;
        }
        Link = &Entry->Next;
    }
    return false;
}
Void WorldSessionRelease(ServerContextRef Server, ClientContextRef World) {
    if (!Server || !World) return;
    Int32 Count = 0;
    while (World->Sessions) {
        WorldSession* Entry = World->Sessions;
        IPC_DATA_AUTH_NFYLOGOUT* Notice = PacketInit(IPC_DATA_AUTH_NFYLOGOUT);
        Notice->Command = IPC_AUTH_NFYLOGOUT;
        Notice->AccountID = Entry->AccountID;
        memcpy(Notice->SessionKey, Entry->Key, sizeof(Notice->SessionKey));
        SocketSendAll(Server->AuthSocket, Notice);
        World->Sessions = Entry->Next; free(Entry); Count++;
    }
    if (Count) LogMessageFormat(LOG_LEVEL_CONNECTION, "World %u disconnected: releasing %d auth session(s)", (UInt32)World->World.WorldID, Count);
}
