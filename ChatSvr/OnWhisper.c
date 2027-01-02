#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>

// Shared database connection of the ChatSvr (OnMail.c)
extern PGconn* MailConnection;

// Character id and exact name of a character looked up by name (case-insensitive); 0 when it does not exist
static Int32 WhisperCharacterByName(const char* Name, Char* Exact, Int32 Size) {
    if (!MailConnectionReady()) return 0;
    const char* Params[1] = { Name };
    PGresult* Result = PQexecParams(MailConnection, "SELECT id, name FROM characters WHERE lower(name) = lower($1) LIMIT 1", 1, NULL, Params, NULL, NULL, 0);
    Int32 ID = 0;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
        ID = atoi(PQgetvalue(Result, 0, 0));
        strncpy(Exact, PQgetvalue(Result, 0, 1), Size - 1);
        Exact[Size - 1] = 0;
    }
    PQclear(Result);
    return ID;
}

static Bool WhisperNameByID(Int32 ID, Char* Name, Int32 Size) {
    if (!MailConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", ID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(MailConnection, "SELECT name FROM characters WHERE id = $1::int", 1, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Ok) { strncpy(Name, PQgetvalue(Result, 0, 0), Size - 1); Name[Size - 1] = 0; }
    PQclear(Result);
    return Ok;
}
#else
static Int32 WhisperCharacterByName(const char* Name, Char* Exact, Int32 Size) { (void)Name; (void)Exact; (void)Size; return 0; }
static Bool WhisperNameByID(Int32 ID, Char* Name, Int32 Size) { (void)ID; (void)Name; (void)Size; return false; }
#endif

// Whisper (menu "Sussuro" or /w name text). Request layout (captured, 1/11/2026): UInt32 0, UInt16 type (2 = whisper), UInt16 payload length,
// then UInt16 length + recipient name, UInt16 length + text ("000000" + text: two 3 digit codes), 9 trailing bytes.
// The client receiver 0x14087a73c shows the message when the packet has the same shape: UInt32 sender id, UInt32 flags, UInt8 0,
// UInt8 kind (12 = whisper; 3 shows as guild chat), UInt16 payload length, UInt16 length + sender name, UInt16 length + text and the trailing bytes.
CLIENT_PROCEDURE_BINDING(OnWhisper, C2S_WHISPER, C2S_DATA_WHISPER) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 Total = Packet->Signature.Length;
    if (Total < sizeof(C2S_DATA_WHISPER) + 4 || Total > 1200) return;
    if (Packet->Type != 2 && Packet->Type != 3) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Chat message type %u is not handled yet (%u bytes)", (UInt32)Packet->Type, Total);
        return;
    }
    UInt32 Payload = Total - sizeof(C2S_DATA_WHISPER);
    if (Packet->PayloadLength != Payload) return;

    const UInt8* Cursor = Packet->Data;
    const UInt8* End = Packet->Data + Payload;
    UInt16 NameLength = 0, TextLength = 0;
    if (End - Cursor < 2) return;
    memcpy(&NameLength, Cursor, 2); Cursor += 2;
    if (NameLength > 20 || End - Cursor < NameLength + 2) return;
    Char Target[24] = { 0 };
    if (NameLength > 0) memcpy(Target, Cursor, NameLength);
    Cursor += NameLength;
    memcpy(&TextLength, Cursor, 2); Cursor += 2;
    if (TextLength == 0 || TextLength > 400 || End - Cursor < TextLength) return;
    const UInt8* Text = Cursor;
    Cursor += TextLength;
    UInt32 TailLength = (UInt32)(End - Cursor);
    if (TailLength > 32) return;

    // Sender: the character of this messenger connection (CharacterIndex = id * 16 + slot)
    if (!Client->CharacterID) {
        Client->CharacterID = (Int32)(Client->CharacterIndex / MAX_CHARACTER_COUNT);
        if (!WhisperNameByID(Client->CharacterID, Client->CharacterName, sizeof(Client->CharacterName))) { Client->CharacterID = 0; return; }
    }

    if (Packet->Type == 3) {
        if (Client->GuildID == 0) return;
        UInt16 SenderLength = (UInt16)strlen(Client->CharacterName);
        UInt16 PayloadOut = (UInt16)(2 + SenderLength + 2 + TextLength + TailLength);
        S2C_DATA_WHISPER* Message = PacketInit(S2C_DATA_WHISPER);
        Message->Command = S2C_WHISPER;
        Message->SenderIndex = Client->CharacterIndex;
        Message->Flags = 0;
        Message->Unknown1 = 3;
        Message->Kind = 3;
        Message->PayloadLength = PayloadOut;
        PacketAppendMemoryCopy(&SenderLength, 2);
        PacketAppendMemoryCopy(Client->CharacterName, SenderLength);
        PacketAppendMemoryCopy(&TextLength, 2);
        PacketAppendMemoryCopy(Text, TextLength);
        if (TailLength) PacketAppendMemoryCopy(Cursor, TailLength);

        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Other = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef OtherClient = Other ? (ClientContextRef)Other->Userdata : NULL;
            if (OtherClient && (OtherClient->Flags & CLIENT_FLAGS_AUTHENTICATED) && OtherClient->GuildID == Client->GuildID) {
                SocketSend(Socket, Other, Message);
            }
        }
        return;
    }

    Char Exact[24] = { 0 };
    Int32 TargetID = WhisperCharacterByName(Target, Exact, sizeof(Exact));
    ClientContextRef Recipient = NULL;
    if (TargetID) {
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Other = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef OtherClient = Other ? (ClientContextRef)Other->Userdata : NULL;
            if (OtherClient && (OtherClient->Flags & CLIENT_FLAGS_AUTHENTICATED) && (Int32)(OtherClient->CharacterIndex / MAX_CHARACTER_COUNT) == TargetID) { Recipient = OtherClient; break; }
        }
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Whisper %s -> %s (%u chars): %s", Client->CharacterName, Target, (UInt32)TextLength, Recipient ? "delivered" : TargetID ? "recipient offline" : "no such character");
    if (!Recipient) {
        // Server notice (message type 13, text only) with the client's own texts: 730 "no such character or offline", 643 "target is offline"
        const char* Notice = TargetID ? "000000O personagem alvo est\xE1 offline." : "000000N\xE3o existe tal personagem, ou o personagem est\xE1 offline.";
        UInt16 NoticeLength = (UInt16)strlen(Notice), OwnNameLength = (UInt16)strlen(Client->CharacterName);
        S2C_DATA_WHISPER* Answer = PacketInit(S2C_DATA_WHISPER);
        Answer->Command = S2C_WHISPER;
        Answer->SenderIndex = Client->CharacterIndex;
        Answer->Flags = 0;
        Answer->Unknown1 = 0;
        Answer->Kind = 13;
        Answer->PayloadLength = (UInt16)(2 + OwnNameLength + 2 + NoticeLength + 9);
        PacketAppendMemoryCopy(&OwnNameLength, 2);
        PacketAppendMemoryCopy(Client->CharacterName, OwnNameLength);
        PacketAppendMemoryCopy(&NoticeLength, 2);
        PacketAppendMemoryCopy(Notice, NoticeLength);
        static const UInt8 NoticeTail[9] = { 0 };
        PacketAppendMemoryCopy(NoticeTail, sizeof(NoticeTail));
        SocketSend(Socket, Connection, Answer);
        return;
    }

    UInt16 SenderLength = (UInt16)strlen(Client->CharacterName);
    UInt16 PayloadOut = (UInt16)(2 + SenderLength + 2 + TextLength + TailLength);
    S2C_DATA_WHISPER* Message = PacketInit(S2C_DATA_WHISPER);
    Message->Command = S2C_WHISPER;
    Message->SenderIndex = Client->CharacterIndex;
    Message->Flags = 0;
    // The request carries 2 in this byte (the client's chat target type) and chat mode 0 in the next one; Chat.WhisperType overrides it
    Message->Unknown1 = (UInt8)ServerOptionsGet()->WhisperType;
    // Confirmed in the client: a whisper is chat mode 0 with type byte 2 (modes 3 = guilda, 12 = canal, 13 = aviso do servidor); Chat.WhisperKind overrides the mode
    Message->Kind = (UInt8)ServerOptionsGet()->WhisperKind;
    Message->PayloadLength = PayloadOut;
    PacketAppendMemoryCopy(&SenderLength, 2);
    PacketAppendMemoryCopy(Client->CharacterName, SenderLength);
    PacketAppendMemoryCopy(&TextLength, 2);
    PacketAppendMemoryCopy(Text, TextLength);
    if (TailLength) PacketAppendMemoryCopy(Cursor, TailLength);
    SocketSend(Socket, Recipient->Connection, Message);
}
