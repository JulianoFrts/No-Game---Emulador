#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "RequestCraft.h"
#include "EventPass.h"

/* Pedido da Chloe: registrar 2249, iniciar 2250, retirar 2251 (regras em RequestCraft.c). Recusa responde Result 0 para a janela nao
   ficar presa em "Esperando resposta do servidor". */

#define REQUEST_CRAFT_LOG_REFUSED(Name, Code, Reason) LogMessageFormat(LOG_LEVEL_ERROR, \
    "REQUEST CRAFT %s refused: character=%d recipe=%u reason=%s", Name, Client ? Client->CharacterDatabaseID : -1, (UInt32)(Code), \
    (Reason) ? (Reason) : "invalid_packet")

CLIENT_PROCEDURE_BINDING(REQUEST_CRAFT_REGISTER) {
    const char* Reason = NULL;
    S2C_DATA_REQUEST_CRAFT_REGISTER* Response = PacketInit(S2C_DATA_REQUEST_CRAFT_REGISTER);
    Response->Command = S2C_REQUEST_CRAFT_REGISTER;
    Response->Result = 0;
    if (Client && Character && Client->RequestCraftLoaded && Packet->Signature.Length >= sizeof(*Packet) && Packet->Count <= 64 &&
        Packet->Signature.Length >= sizeof(*Packet) + Packet->Count * sizeof(C2S_DATA_REQUEST_CRAFT_MATERIAL) &&
        RequestCraftRegister(Runtime, Client, Character, Packet->RequestCode, Packet->Count, Packet->Materials, &Reason)) {
        Response->Result = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "REQUEST CRAFT registered: character=%d recipe=%u tokens=%u",
            Client->CharacterDatabaseID, Packet->RequestCode, Packet->Count);
    } else {
        REQUEST_CRAFT_LOG_REFUSED("register", Packet->RequestCode, Reason);
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(REQUEST_CRAFT_START) {
    const char* Reason = NULL;
    S2C_DATA_REQUEST_CRAFT_START* Response = PacketInit(S2C_DATA_REQUEST_CRAFT_START);
    Response->Command = S2C_REQUEST_CRAFT_START;
    Response->Result = 0;
    if (Client && Character && Client->RequestCraftLoaded && Packet->Signature.Length >= sizeof(*Packet) && Packet->Count <= 64 &&
        Packet->Signature.Length >= sizeof(*Packet) + Packet->Count * sizeof(C2S_DATA_REQUEST_CRAFT_MATERIAL) &&
        RequestCraftStart(Runtime, Client, Character, Packet->RequestCode, Packet->RequestSlotIndex, Packet->Count, Packet->Materials, &Reason)) {
        Response->Result = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "REQUEST CRAFT started: character=%d slot=%u recipe=%u lines=%u inventory=%u length=%u",
            Client->CharacterDatabaseID, (UInt32)Packet->RequestSlotIndex, Packet->RequestCode, Packet->Count, Packet->InventorySlotIndex,
            (UInt32)Packet->Signature.Length);
        /* EventPass "Pedido de Criacao" / "Solicitar Criacao": um por pedido feito, pelo item que a receita produz */
        const struct _RequestCraftRecipe* Recipe = RequestCraftFindRecipe(Packet->RequestCode);
        UInt32 ResultID = Recipe ? (UInt32)(Recipe->ResultItem & RUNTIME_ITEM_MASK_INDEX) : 0;
        EventPassCount(Server, Client, EVENT_PASS_MISSION_REQUEST_CRAFT, ResultID, 1);
        EventPassCount(Server, Client, EVENT_PASS_MISSION_REQUEST_CRAFT_2, ResultID, 1);
    } else {
        REQUEST_CRAFT_LOG_REFUSED("start", Packet->RequestCode, Reason);
        for (UInt32 Index = 0; Index < Packet->Count && Index < 8 && Packet->Signature.Length >=
            sizeof(*Packet) + (Index + 1) * sizeof(C2S_DATA_REQUEST_CRAFT_MATERIAL); Index++) {
            LogMessageFormat(LOG_LEVEL_ERROR, "REQUEST CRAFT start line: slot=%u count=%u",
                Packet->Materials[Index].InventorySlotIndex, Packet->Materials[Index].Count);
        }
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(REQUEST_CRAFT_END) {
    const char* Reason = NULL;
    S2C_DATA_REQUEST_CRAFT_END* Response = PacketInit(S2C_DATA_REQUEST_CRAFT_END);
    Response->Command = S2C_REQUEST_CRAFT_END;
    Response->Result = 0;
    /* Log de 16/11: o destino vem em Slots[0] (slot livre que o cliente escolheu, onde ele mesmo poe o item); InventorySlotIndex vem 0 */
    UInt32 Target = Packet->InventorySlotIndex;
    if (Packet->Signature.Length >= sizeof(*Packet) + sizeof(UInt32) && Packet->Count > 0) Target = Packet->Slots[0];
    if (Packet->Signature.Length >= sizeof(*Packet)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "REQUEST CRAFT end packet: length=%u recipe=%u slot=%u inventory=%u count=%u first=%u",
            (UInt32)Packet->Signature.Length, Packet->RequestCode, (UInt32)Packet->RequestSlotIndex, Packet->InventorySlotIndex, Packet->Count,
            Packet->Count && Packet->Signature.Length >= sizeof(*Packet) + sizeof(UInt32) ? Packet->Slots[0] : 0);
        /* O slot do cliente pode nao bater com o do servidor: usa a lista e, por fim, o primeiro livre */
        if (Character && (Target >= RUNTIME_INVENTORY_TOTAL_SIZE || RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)Target))) {
            Target = UINT32_MAX;
            for (UInt32 Index = 0; Index < Packet->Count && Index < 64 &&
                Packet->Signature.Length >= sizeof(*Packet) + (Index + 1) * sizeof(UInt32); Index++) {
                if (Packet->Slots[Index] < RUNTIME_INVENTORY_TOTAL_SIZE && !RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)Packet->Slots[Index])) {
                    Target = Packet->Slots[Index];
                    break;
                }
            }
            if (Target == UINT32_MAX) {
                Int32 Free = RTInventoryGetNextFreeSlotIndex(Runtime, &Character->InventoryInfo);
                Target = Free >= 0 ? (UInt32)Free : Packet->InventorySlotIndex;
            }
        }
    }
    if (Client && Character && Client->RequestCraftLoaded && Packet->Signature.Length >= sizeof(*Packet) &&
        RequestCraftEnd(Runtime, Client, Character, Packet->RequestSlotIndex, Target, &Reason)) {
        Response->Result = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "REQUEST CRAFT collected: character=%d slot=%u recipe=%u inventory=%u",
            Client->CharacterDatabaseID, (UInt32)Packet->RequestSlotIndex, Packet->RequestCode, Target);
    } else {
        REQUEST_CRAFT_LOG_REFUSED("end", Packet->RequestCode, Reason);
    }
    SocketSend(Socket, Connection, Response);
}
