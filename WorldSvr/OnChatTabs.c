#include "DatabaseConnection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "ChatTabs.h"

/* Chat tabs per character. The player renames and filters the tabs, so what the client saves (C2S 3145/3146) is stored in
   character_chat_tabs and sent back on entry; a character without a row gets the official default below. */
#define CHAT_TABS_MAX_CHARACTERS 64

typedef struct {
    Int32 CharacterID;
    UInt32 TabMask;
    UInt8 Tabs[75];
    UInt32 ActiveTab;
} ChatTabsEntry;

static ChatTabsEntry Entries[CHAT_TABS_MAX_CHARACTERS];
static Int32 EntryCount;
static Int32 EntryNext; /* the oldest cached entry is replaced once the cache is full */

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
/* Same connection settings as OnSettings.c; table from SQL/PostgreSQL/MasterDB/0009 */
static PGconn* TabsConnection;

static Bool TabsConnectionReady(Void) {
    if (TabsConnection && PQstatus(TabsConnection) == CONNECTION_OK) return true;
    if (TabsConnection) { PQfinish(TabsConnection); TabsConnection = NULL; }
    TabsConnection = ServerOptionsConnectDatabase("cabal-chat-tabs");
    return TabsConnection && PQstatus(TabsConnection) == CONNECTION_OK;
}

static Bool ChatTabsLoad(ChatTabsEntry* Entry) {
    if (!TabsConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", Entry->CharacterID);
    const char* Params[1] = {Id};
    PGresult* Result = PQexecParams(TabsConnection, "SELECT tab_mask, tabs, active_tab FROM character_chat_tabs WHERE character_id=$1::int", 1, NULL, Params, NULL, NULL, 1);
    Bool Found = false;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1 &&
        PQgetlength(Result, 0, 0) == 4 && PQgetlength(Result, 0, 1) == (int)sizeof(Entry->Tabs) && PQgetlength(Result, 0, 2) == 4) {
        UInt32 Mask, Active;
        memcpy(&Mask, PQgetvalue(Result, 0, 0), 4);
        memcpy(&Active, PQgetvalue(Result, 0, 2), 4);
        Mask = ((Mask & 0xff) << 24) | ((Mask & 0xff00) << 8) | ((Mask >> 8) & 0xff00) | (Mask >> 24); /* binary results are big-endian */
        Active = ((Active & 0xff) << 24) | ((Active & 0xff00) << 8) | ((Active >> 8) & 0xff00) | (Active >> 24);
        if (!(Mask & ~0x1fU) && Active <= 4) {
            Entry->TabMask = Mask;
            Entry->ActiveTab = Active;
            memcpy(Entry->Tabs, PQgetvalue(Result, 0, 1), sizeof(Entry->Tabs));
            Found = true;
        }
    }
    PQclear(Result);
    return Found;
}

static Void ChatTabsStore(const ChatTabsEntry* Entry) {
    if (!TabsConnectionReady()) return;
    char Id[16], Mask[16], Active[16];
    snprintf(Id, sizeof(Id), "%d", Entry->CharacterID);
    snprintf(Mask, sizeof(Mask), "%u", Entry->TabMask);
    snprintf(Active, sizeof(Active), "%u", Entry->ActiveTab);
    const char* Params[4] = {Id, Mask, (const char*)Entry->Tabs, Active};
    int Lengths[4] = {0, 0, (int)sizeof(Entry->Tabs), 0};
    int Formats[4] = {0, 0, 1, 0};
    PGresult* Result = PQexecParams(TabsConnection,
        "INSERT INTO character_chat_tabs(character_id,tab_mask,tabs,active_tab) VALUES($1::int,$2::int,$3::bytea,$4::int) "
        "ON CONFLICT (character_id) DO UPDATE SET tab_mask=EXCLUDED.tab_mask, tabs=EXCLUDED.tabs, active_tab=EXCLUDED.active_tab",
        4, NULL, Params, Lengths, Formats, 0);
    if (!Result || PQresultStatus(Result) != PGRES_COMMAND_OK) LogMessageFormat(LOG_LEVEL_ERROR, "Chat tabs store failed for character %d", Entry->CharacterID);
    PQclear(Result);
}
#else
static Bool ChatTabsLoad(ChatTabsEntry* Entry) { (void)Entry; return false; }
static Void ChatTabsStore(const ChatTabsEntry* Entry) { (void)Entry; }
#endif

static ChatTabsEntry* ChatTabsFind(Int32 CharacterID, Bool Create) {
    for (Int32 Index = 0; Index < EntryCount; Index++) if (Entries[Index].CharacterID == CharacterID) return &Entries[Index];
    if (!Create) return NULL;
    ChatTabsEntry* Entry;
    if (EntryCount < CHAT_TABS_MAX_CHARACTERS) Entry = &Entries[EntryCount++];
    else { Entry = &Entries[EntryNext]; EntryNext = (EntryNext + 1) % CHAT_TABS_MAX_CHARACTERS; }
    memset(Entry, 0, sizeof(*Entry));
    Entry->CharacterID = CharacterID;
    if (ChatTabsLoad(Entry)) return Entry;
    /* Official S2C 3144 (89 bytes, same in 14 captures): mask 7, empty names, (type, filter) per tab below */
    Entry->TabMask = 7;
    static const struct { UInt16 Type; UInt16 Filter; } Defaults[5] = {
        { 1, 0x00fe }, { 2, 0x0044 }, { 3, 0x0048 }, { 1, 0x0040 }, { 1, 0x0040 },
    };
    for (Int32 Tab = 0; Tab < 5; Tab++) {
        UInt8* Record = &Entry->Tabs[Tab * 15];
        memcpy(Record + 11, &Defaults[Tab].Type, 2);
        memcpy(Record + 13, &Defaults[Tab].Filter, 2);
    }
    return Entry;
}

Bool ServerChatTabsEnabled(Void) {
    /* On by default (the tabs make the chat window show its default names); Features.ChatTabs=0 turns it off */
    CString Enabled = (ServerOptionsGet()->ChatTabs ? "1" : "0");
    return !Enabled || strcmp(Enabled, "0") != 0;
}

Void ServerSendChatTabs(ServerContextRef Server, SocketConnectionRef Connection, ClientContextRef Client) {
    ChatTabsEntry* Entry = ChatTabsFind(Client->CharacterDatabaseID, true);
    if (!Entry) return;
    S2C_DATA_CHAT_TABS* Response = PacketInit(S2C_DATA_CHAT_TABS);
    Response->Command = S2C_CHAT_TABS;
    Response->TabMask = Entry->TabMask;
    memcpy(Response->Tabs, Entry->Tabs, sizeof(Entry->Tabs));
    Response->ActiveTab = Entry->ActiveTab > 4 ? 0 : Entry->ActiveTab;
    CString LogTabs = (ServerOptionsGet()->LogShout ? "1" : "0");
    if (LogTabs && strcmp(LogTabs, "1") == 0) {
        Char Hex[100 * 3 + 1] = { 0 };
        Int32 Dump = MIN((Int32)Response->Signature.Length, 100);
        for (Int32 Index = 0; Index < Dump; Index++) snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Response)[Index]);
        LogMessageFormat(LOG_LEVEL_ERROR, "CHAT_TABS sent %d bytes: %s", (Int32)Response->Signature.Length, Hex);
    }
    SocketSend(Server->ClientSocket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(SET_CHAT_TABS) {
    if (!Character || !Client) return;
    CString LogTabs = (ServerOptionsGet()->LogShout ? "1" : "0");
    if (LogTabs && strcmp(LogTabs, "1") == 0) {
        Char Hex[100 * 3 + 1] = { 0 };
        Int32 Dump = MIN((Int32)Packet->Signature.Length, 100);
        for (Int32 Index = 0; Index < Dump; Index++) snprintf(Hex + Index * 3, 4, "%02x ", ((UInt8*)Packet)[Index]);
        LogMessageFormat(LOG_LEVEL_ERROR, "SET_CHAT_TABS received %d bytes: %s", (Int32)Packet->Signature.Length, Hex);
    }
    // Invalid data is ignored (never disconnects): the stored tabs stay intact.
    if (Packet->Signature.Length != sizeof(*Packet) || (Packet->TabMask & ~0x1fU)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Chat tabs refused: length=%u mask=%x", (UInt32)Packet->Signature.Length, Packet->TabMask);
        return;
    }
    ChatTabsEntry* Entry = ChatTabsFind(Client->CharacterDatabaseID, true);
    if (!Entry) return;
    Entry->TabMask = Packet->TabMask;
    memcpy(Entry->Tabs, Packet->Tabs, sizeof(Entry->Tabs));
    ChatTabsStore(Entry);
}

CLIENT_PROCEDURE_BINDING(SET_CHAT_TAB_ACTIVE) {
    if (!Character || !Client || Packet->ActiveTab > 4) return;
    ChatTabsEntry* Entry = ChatTabsFind(Client->CharacterDatabaseID, true);
    if (Entry) { Entry->ActiveTab = Packet->ActiveTab; ChatTabsStore(Entry); }
}
