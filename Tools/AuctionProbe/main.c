/* AuctionProbe: talks to an AuctionSvr like the EP42 client (C2S 101, 102, 2002, 111, 112, 2005, 2001) and prints the replies.
 * Usage: AuctionProbe <host> <port> <character index> [category2 category3 category4] [item options]
 * Read only: it never registers, buys or changes anything. */
#include "Tools/DungeonBot/BotNet.h"
#include "AuctionSvr/ClientProtocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROBE_TIMEOUT_MS 5000

#define PROBE_C2S(Variable, Type, CommandValue)                   \
    Type Variable;                                                \
    memset(&Variable, 0, sizeof(Variable));                       \
    Variable.Signature.Magic = 0xB7E2;                            \
    Variable.Signature.Length = (UInt16)sizeof(Variable);         \
    Variable.Command = (CommandValue)

static UInt16 ProbeCommand(const UInt8* Packet) {
    UInt16 Magic = 0, Command = 0;
    memcpy(&Magic, Packet, sizeof(Magic));
    memcpy(&Command, Packet + (Magic == 0xC8F3 ? 6 : 4), sizeof(Command));
    return Command;
}

static UInt8* ProbeWait(BotConn* Conn, UInt16 Command, Int32* Length) {
    UInt8* Packet = NULL;
    for (;;) {
        *Length = BotConnPoll(Conn, PROBE_TIMEOUT_MS, &Packet);
        if (*Length <= 0) {
            fprintf(stderr, "no reply %u (%d)\n", Command, *Length);
            return NULL;
        }
        if (ProbeCommand(Packet) == Command) return Packet;
        printf("skip S2C %u length %d\n", ProbeCommand(Packet), *Length);
    }
}

int main(int argc, char** argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: %s <host> <port> <character index> [category2 category3 category4] [item options]\n", argv[0]);
        return 2;
    }
    static BotConn Conn;
    if (!BotConnOpen(&Conn, argv[1], atoi(argv[2]))) { fprintf(stderr, "connect failed\n"); return 1; }

    Int32 Length = 0;
    PROBE_C2S(Connect, C2S_DATA_CONNECT, C2S_CONNECT);
    if (!BotConnSend(&Conn, &Connect)) return 1;
    S2C_DATA_CONNECT* Connected = (S2C_DATA_CONNECT*)ProbeWait(&Conn, S2C_CONNECT, &Length);
    if (!Connected) return 1;
    printf("101 length=%d connection=%u\n", Length, (UInt32)Connected->ConnectionID);
    BotConnSeed(&Conn, Connected->XorKey, Connected->XorKeyIndex);

    PROBE_C2S(Authenticate, C2S_DATA_AUTHENTICATE, C2S_AUTHENTICATE);
    Authenticate.CharacterIndex = (UInt32)strtoul(argv[3], NULL, 0);
    Authenticate.WorldServerIndex = 1;
    if (!BotConnSend(&Conn, &Authenticate)) return 1;
    S2C_DATA_AUTHENTICATE* Authenticated = (S2C_DATA_AUTHENTICATE*)ProbeWait(&Conn, S2C_AUTHENTICATE, &Length);
    if (!Authenticated) return 1;
    printf("102 length=%d status=%u categories=%u+%u\n", Length, (UInt32)Authenticated->Status,
        (UInt32)Authenticated->CategoryCount1, (UInt32)Authenticated->CategoryCount2);
    if (Authenticated->Status != 0) return 1;

    S2C_DATA_ENVIRONMENT* Environment = (S2C_DATA_ENVIRONMENT*)ProbeWait(&Conn, S2C_ENVIRONMENT, &Length);
    if (!Environment) return 1;
    printf("103 length=%d search=%d commission=%d slots=%d duration=%d max=%d\n", Length, Environment->MaxSearchResultCount,
        Environment->CommissionRateForSell, Environment->EntrySlotCount, Environment->EntrySlotDurationInMinutes, Environment->EntrySlotMaxQuantity);

    PROBE_C2S(Bookmarks, C2S_DATA_BOOKMARK_LIST, C2S_BOOKMARK_LIST);
    if (!BotConnSend(&Conn, &Bookmarks)) return 1;
    S2C_DATA_BOOKMARK_LIST* BookmarkList = (S2C_DATA_BOOKMARK_LIST*)ProbeWait(&Conn, S2C_BOOKMARK_LIST, &Length);
    if (!BookmarkList) return 1;
    printf("2002 length=%d result=%u count=%u\n", Length, (UInt32)BookmarkList->Result, (UInt32)BookmarkList->Count);

    if (argc >= 7) {
        PROBE_C2S(Search, C2S_DATA_SEARCH, C2S_SEARCH);
        Search.Category2 = (UInt8)atoi(argv[4]);
        Search.Category3 = (UInt16)atoi(argv[5]);
        Search.Category4 = (UInt8)atoi(argv[6]);
        Search.Category5 = 1;
        Search.SortOrder = 1;
        if (!BotConnSend(&Conn, &Search)) return 1;
        S2C_DATA_SEARCH* Found = (S2C_DATA_SEARCH*)ProbeWait(&Conn, S2C_SEARCH, &Length);
        if (!Found) return 1;
        printf("111 length=%d result=%u sort=%u count=%u\n", Length, (UInt32)Found->Result, Found->SortOrder, (UInt32)Found->ResultCount);
        const UInt8* Cursor = (const UInt8*)(Found + 1);
        for (Int32 Index = 0; Index < Found->ResultCount; Index += 1) {
            const S2C_DATA_SEARCH_RESULT* Record = (const S2C_DATA_SEARCH_RESULT*)Cursor;
            printf("  slot=%u item=%llu options=%llu lots=%u price=%llu account=%u name=%.*s\n", (UInt32)Record->SlotIndex,
                (unsigned long long)Record->ItemID, (unsigned long long)Record->ItemOptions, (UInt32)Record->Quantity,
                (unsigned long long)Record->Price, Record->AccountID, (int)Record->NameLength, (const char*)(Record + 1));
            Cursor += sizeof(*Record) + Record->NameLength + 1;
        }
        if (Cursor != (const UInt8*)Found + Length) printf("  LENGTH MISMATCH\n");
    }

    PROBE_C2S(Items, C2S_DATA_ITEM_LIST, C2S_ITEM_LIST);
    if (!BotConnSend(&Conn, &Items)) return 1;
    S2C_DATA_ITEM_LIST* ItemList = (S2C_DATA_ITEM_LIST*)ProbeWait(&Conn, S2C_ITEM_LIST, &Length);
    if (!ItemList) return 1;
    printf("112 length=%d result=%u count=%u\n", Length, (UInt32)ItemList->Result, (UInt32)ItemList->Count);
    const S2C_DATA_ITEM_LIST_SLOT* Slots = (const S2C_DATA_ITEM_LIST_SLOT*)(ItemList + 1);
    for (Int32 Index = 0; Index < ItemList->Count; Index += 1) {
        printf("  slot=%u item=%llu options=%llu lots=%u price=%llu sold=%u expires=%llu registered=%llu\n", (UInt32)Slots[Index].SlotIndex,
            (unsigned long long)Slots[Index].ItemID, (unsigned long long)Slots[Index].ItemOptions, (UInt32)Slots[Index].Quantity,
            (unsigned long long)Slots[Index].Price, (UInt32)Slots[Index].SoldCount, (unsigned long long)Slots[Index].ExpirationDate,
            (unsigned long long)Slots[Index].RegistrationDate);
    }

    if (argc >= 9) {
        PROBE_C2S(Minimum, C2S_DATA_MINIMUM_PRICE, C2S_MINIMUM_PRICE);
        Minimum.ItemID = strtoull(argv[7], NULL, 0);
        Minimum.ItemOptions = strtoull(argv[8], NULL, 0);
        if (!BotConnSend(&Conn, &Minimum)) return 1;
        S2C_DATA_MINIMUM_PRICE* MinimumPrice = (S2C_DATA_MINIMUM_PRICE*)ProbeWait(&Conn, S2C_MINIMUM_PRICE, &Length);
        if (!MinimumPrice) return 1;
        printf("2005 length=%d result=%u price=%llu\n", Length, (UInt32)MinimumPrice->Result, (unsigned long long)MinimumPrice->Price);

        PROBE_C2S(Average, C2S_DATA_AVERAGE_PRICE, C2S_AVERAGE_PRICE);
        Average.ItemID = Minimum.ItemID;
        Average.ItemOptions = Minimum.ItemOptions;
        if (!BotConnSend(&Conn, &Average)) return 1;
        S2C_DATA_AVERAGE_PRICE* AveragePrice = (S2C_DATA_AVERAGE_PRICE*)ProbeWait(&Conn, S2C_AVERAGE_PRICE, &Length);
        if (!AveragePrice) return 1;
        printf("2001 length=%d price=%llu\n", Length, (unsigned long long)AveragePrice->Price);
    }

    PROBE_C2S(Disconnect, C2S_DATA_DISCONNECT, C2S_DISCONNECT);
    BotConnSend(&Conn, &Disconnect);
    BotConnClose(&Conn);
    return 0;
}
