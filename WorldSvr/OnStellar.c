#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "StellarState.h"
#include "StellarProtocol.h"
#include "EventPass.h"
#include "StellarAuto.h"
#include <openssl/rand.h>

#define Draw StellarRandomDraw

Bool StellarRandomDraw(Void* context, UInt32 bound, UInt32* ticket) {
    (void)context;
    if (!bound) return false;
    /* Rejection sampling avoids bias when the weight sum does not divide 2^32. */
    UInt32 word,threshold=(UInt32)(0u-bound)%bound;
    do { if (RAND_bytes((unsigned char*)&word,sizeof word)!=1) return false; } while (word<threshold);
    *ticket=word%bound;return true;
}

static Void Handle(ServerContextRef server, SocketRef socket, ClientContextRef client, SocketConnectionRef connection,
    RTRuntimeRef runtime, RTCharacterRef character, const Void* packet, UInt16 length, UInt16 command) {
    struct _RTStellarLinkRequest request={0};
    struct _RTStellarLinkSlot result={0};
    UInt32 error=RUNTIME_STELLAR_INVALID_REQUEST;
    Bool parsed=StellarParseRequest(packet,length,&request);
    if (parsed) { result.Group=request.Group;result.Line=request.Line;result.Slot=request.Slot; }
    if (!parsed || request.Transform!=(command==2937) || !client || !character || client->ClientVersion!=681 ||
        !(client->Flags&CLIENT_FLAGS_VERIFIED) || !RTCharacterIsAlive(runtime,character)) goto reply;
    if (!character->StellarLinkInfo.Loaded) { error=RUNTIME_STELLAR_TRY_AGAIN;goto reply; }
    if (!RTCharacterQuestFlagIsSet(character,3662)) { error=RUNTIME_STELLAR_QUEST_REQUIRED;goto reply; }
    /* Modo Auto (StellarAuto.c): clicar em Impressao de novo durante o sorteio para; o pedido do inicio recebe a unica resposta */
    if (client->StellarAuto.Running) {
        if (command==2936) { client->StellarAuto.StopRequested=true;return; }
        error=RUNTIME_STELLAR_TRY_AGAIN;goto reply;
    }
    if (command==2936 && client->StellarAuto.Armed && server && server->OnStellarAutoStart) {
        if (server->OnStellarAutoStart(server,client,character,&request,&error)) return;
        goto reply;
    }
    /* No old inventory write may still be in flight when the SQL function
     * commits a new result. Unflushed inventory is saved before a later retry. */
    if ((character->SyncState.PendingMask& RUNTIME_CHARACTER_SYNC_INVENTORY) ||
        (character->SyncMask&RUNTIME_CHARACTER_SYNC_INVENTORY)) {
        character->SyncPriority|=RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
        error=RUNTIME_STELLAR_TRY_AGAIN;
        goto reply;
    }
    struct _RTCharacterInventoryInfo inventory;
    struct _RTStellarLinkChange change={.Inventory=&inventory};
    if (!RTStellarLinkPrepareDetailed(runtime,&character->StellarLinkInfo,&character->InventoryInfo,&request,
            (Int64)time(NULL),Draw,NULL,&change,&error)) goto reply;
    Int32 committed=StellarStateCommit(client->Account.AccountID,client->CharacterDatabaseID,
        &character->StellarLinkInfo,&character->InventoryInfo,&change);
    if (committed!=1) {
        /* No inventory dirty flag was set and none was pending on entry.
         * End this session so a possibly committed result is loaded from DB;
         * never flush the old inventory after an ambiguous COMMIT response. */
        character->StellarLinkInfo.Loaded=false;
        LogMessageFormat(LOG_LEVEL_ERROR,"Stellar Link commit rejected/uncertain: character=%d status=%d; reconnect required",
            client->CharacterDatabaseID,committed);
        SocketDisconnect(socket,connection);return;
    }
    character->InventoryInfo=inventory;character->StellarLinkInfo=change.State;result=change.Result;error=0;
    RTCharacterInitializeAttributes(runtime,character);
    if (command==2936) EventPassCount(server,client,EVENT_PASS_MISSION_STELLAR_LINK,0,1);
    else AchievementCount(server,client,ACHIEVEMENT_ACTION_REACH,ACHIEVEMENT_TARGET_CHARACTER,10,1,1);
    LogMessageFormat(LOG_LEVEL_INFO,"Stellar Link committed: character=%d command=%u line=%u slot=%u revision=%llu",
        client->CharacterDatabaseID,command,request.Line,request.Slot,(unsigned long long)change.State.Revision);
reply:
    {
        UInt8* response=(UInt8*)_PacketInit(26,true);
        if (StellarBuildResponse(response,26,command,&result,error)) SocketSend(socket,connection,response);
    }
}

CLIENT_PROCEDURE_BINDING(STELLAR_LINK_IMPRINT) {
    Handle(Server,Socket,Client,Connection,Runtime,Character,Packet,Packet->Signature.Length,2936);
}
CLIENT_PROCEDURE_BINDING(STELLAR_LINK_TRANSFORM) {
    Handle(Server,Socket,Client,Connection,Runtime,Character,Packet,Packet->Signature.Length,2937);
}

static Void SendStellarForceResponse(
    SocketRef socket, SocketConnectionRef connection, UInt16 command,
    UInt8 result, UInt64 newItemOptions, const struct _RTStellarForceBuffSlot* buff
) {
    if (command == 3064) {
        UInt8* response = (UInt8*)_PacketInit(15, true);
        if (StellarForceBuildCraftResponse(response, 15, result, newItemOptions)) SocketSend(socket, connection, response);
    } else if (command == 3065) {
        UInt8* response = (UInt8*)_PacketInit(10, true);
        if (StellarForceBuildBuffRollResponse(response, 10, result, buff)) SocketSend(socket, connection, response);
    } else {
        UInt8* response = (UInt8*)_PacketInit(7, true);
        if (StellarForceBuildResultResponse(response, 7, command, result)) SocketSend(socket, connection, response);
    }
}

static Void HandleStellarForce(
    SocketRef socket, ClientContextRef client, SocketConnectionRef connection,
    RTRuntimeRef runtime, RTCharacterRef character, const Void* packet, UInt16 length, UInt16 command
) {
    UInt8 result = RUNTIME_STELLAR_FORCE_RESULT_FAIL;
    UInt64 newItemOptions = 0;
    struct _RTStellarForceBuffSlot rolledBuff = { 0 };

    if (!client || !character || client->ClientVersion != 681 ||
        !(client->Flags & CLIENT_FLAGS_VERIFIED) || !RTCharacterIsAlive(runtime, character)) {
        SendStellarForceResponse(socket, connection, command, result, newItemOptions, &rolledBuff);
        return;
    }
    if (!character->StellarForceInfo.Loaded) {
        SendStellarForceResponse(socket, connection, command, result, newItemOptions, &rolledBuff);
        return;
    }
    if (!RTCharacterQuestFlagIsSet(character, 3662)) {
        result = RUNTIME_STELLAR_FORCE_RESULT_NOT_CLEAR_QUEST;
        SendStellarForceResponse(socket, connection, command, result, newItemOptions, &rolledBuff);
        return;
    }
    if ((character->SyncState.PendingMask & RUNTIME_CHARACTER_SYNC_INVENTORY) ||
        (character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY)) {
        character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
        SendStellarForceResponse(socket, connection, command, result, newItemOptions, &rolledBuff);
        return;
    }

    struct _RTCharacterInventoryInfo inventory;
    struct _RTStellarForceChange change = { .Inventory = &inventory };
    Bool prepared = false;
    Int64 now = (Int64)time(NULL);

    if (command == 3064) {
        UInt16 crystalSlot = 0, matSlots[RUNTIME_INVENTORY_TOTAL_SIZE];
        UInt32 matCount = 0;
        if (StellarForceParseSlotMaterialRequest(packet, length, 3064, &crystalSlot, &matCount, matSlots)) {
            prepared = RTStellarForcePrepareCraft(runtime, &character->StellarForceInfo, &character->InventoryInfo,
                crystalSlot, matCount, matSlots, now, Draw, NULL, &change, &result);
        }
    } else if (command == 3065) {
        UInt16 buffSlot = 0, matSlots[RUNTIME_INVENTORY_TOTAL_SIZE];
        UInt32 matCount = 0;
        if (StellarForceParseSlotMaterialRequest(packet, length, 3065, &buffSlot, &matCount, matSlots)) {
            rolledBuff.Slot = (UInt8)buffSlot;
            prepared = RTStellarForcePrepareBuffRoll(runtime, &character->StellarForceInfo, &character->InventoryInfo,
                buffSlot, matCount, matSlots, now, Draw, NULL, &change, &result);
        }
    } else if (command == 3066 || command == 3067 || command == 3068) {
        UInt32 preset = 0;
        UInt16 crystalSlot = 0, invSlot = 0;
        if (StellarForceParseEquipRequest(packet, length, command, &preset, &crystalSlot, &invSlot)) {
            prepared = RTStellarForcePrepareEquip(runtime, &character->StellarForceInfo, &character->InventoryInfo,
                command, preset, crystalSlot, invSlot, now, &change, &result);
        }
    } else if (command == 3103) {
        UInt32 preset = 0;
        if (StellarForceParsePresetSwitchRequest(packet, length, &preset)) {
            prepared = RTStellarForcePreparePresetSwitch(runtime, &character->StellarForceInfo, &character->InventoryInfo,
                preset, &change, &result);
        }
    }

    if (!prepared) {
        SendStellarForceResponse(socket, connection, command, result, newItemOptions, &rolledBuff);
        return;
    }

    Int32 committed = StellarForceStateCommit(client->Account.AccountID, client->CharacterDatabaseID,
        &character->StellarForceInfo, &character->InventoryInfo, &change);
    if (committed != 1) {
        character->StellarForceInfo.Loaded = false;
        LogMessageFormat(LOG_LEVEL_ERROR, "Stellar Force commit rejected/uncertain: character=%d command=%u status=%d; reconnect required",
            client->CharacterDatabaseID, command, committed);
        SocketDisconnect(socket, connection);
        return;
    }

    change.State.StarFallUntil = character->StellarForceInfo.StarFallUntil;
    character->InventoryInfo = inventory;
    character->StellarForceInfo = change.State;
    newItemOptions = change.NewItemOptions;
    rolledBuff = change.RolledBuff;
    result = RUNTIME_STELLAR_FORCE_RESULT_SUCCESS;
    RTCharacterInitializeAttributes(runtime, character);
    SendStellarForceResponse(socket, connection, command, result, newItemOptions, &rolledBuff);
}

CLIENT_PROCEDURE_BINDING(STELLAR_FORCE_CRAFT) {
    HandleStellarForce(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, 3064);
}
CLIENT_PROCEDURE_BINDING(STELLAR_FORCE_BUFF_ROLL) {
    HandleStellarForce(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, 3065);
}
CLIENT_PROCEDURE_BINDING(STELLAR_FORCE_EQUIP) {
    HandleStellarForce(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, 3066);
}
CLIENT_PROCEDURE_BINDING(STELLAR_FORCE_UNEQUIP) {
    HandleStellarForce(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, 3067);
}
CLIENT_PROCEDURE_BINDING(STELLAR_FORCE_SWAP) {
    HandleStellarForce(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, 3068);
}
CLIENT_PROCEDURE_BINDING(STELLAR_FORCE_PRESET_SWITCH) {
    HandleStellarForce(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, 3103);
}
