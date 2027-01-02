#pragma once

#include "Base.h"
#include "Context.h"
#include "ClientProtocol.h"

EXTERN_C_BEGIN

/* Pedido da Chloe (Basic Craft). Receitas do request.enc do cliente; estado por personagem em character_request_craft (migracao 0043),
   payload = struct _RequestCraftState. Slots: RequestCraftBaseSlots (2) + slots do Premium e das Perolas Abencoadas ativas. */

enum {
    REQUEST_CRAFT_STATUS_FREE = 0,
    REQUEST_CRAFT_STATUS_IN_PROGRESS = 1,
    REQUEST_CRAFT_STATUS_SUCCESS = 2,
    REQUEST_CRAFT_STATUS_FAIL = 3,
    REQUEST_CRAFT_MAX_SLOTS = 20,
    REQUEST_CRAFT_MAX_EXP = 10000,
    REQUEST_CRAFT_SORTING_CODE = 0x2000,
    REQUEST_CRAFT_MAX_MATERIALS = 8,
    REQUEST_CRAFT_BASE_SLOTS = 2,
};

struct _RequestCraftMaterial {
    UInt32 ItemID;
    UInt64 ItemOption;
    Int32 Count;
};

struct _RequestCraftRecipe {
    Int32 Code;
    Int32 Level;
    Int32 RegisterExp;
    Int64 RegisterCost;
    UInt32 RegisterItemID;
    Int32 RegisterItemCount;
    UInt64 ResultItem;
    UInt64 ResultOptions;
    Int32 ResultCount;
    Int32 ResultExp;
    Int32 MaxExp;
    Int32 Time;
    Int32 SuccessRate;
    Int32 MaterialCount;
    struct _RequestCraftMaterial Materials[REQUEST_CRAFT_MAX_MATERIALS];
};

// Le as receitas do request.enc (pasta de dados do cliente); false quando o arquivo nao abre
Bool RequestCraftLoadData(CString RuntimeDataPath);
const struct _RequestCraftRecipe* RequestCraftFindRecipe(UInt32 Code);
Void RequestCraftFinish(ClientContextRef Client, Int32 SlotIndex);

// Estado do personagem (zerado quando nao existe); conclui pedidos que venceram com o personagem fora
Bool RequestCraftLoad(ClientContextRef Client, Int32 CharacterID);
Bool RequestCraftSave(ClientContextRef Client);

/* INITIALIZE EP42 (leitor 0x14088F1BE): bloco fixo em +0x193B {u8 slots, u32 amizade, u8 registradas[1024], u32 ordenacao,
   u8 favoritas[1024]}; registros de 14 bytes {u8 slot, u32 receita, i64 segundos restantes, u8 estado} na area variavel logo antes
   dos registros do Merito. AppendSlots acrescenta os registros no pacote em montagem e devolve quantos foram. */
Int32 RequestCraftAppendSlots(ClientContextRef Client);
Void RequestCraftWriteInitialize(ClientContextRef Client, UInt8 *Frame, Int32 SlotRecords);

Int32 RequestCraftSlotLimit(RTCharacterRef Character);
Void RequestCraftSetFavorite(ClientContextRef Client, UInt32 RequestCode, Bool Enabled);

// Acoes do cliente (WorldSvr/OnRequestCraft.c); Reason explica a recusa no log
Bool RequestCraftRegister(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, UInt32 Code, UInt32 Count,
    const C2S_DATA_REQUEST_CRAFT_MATERIAL* Lines, const char** Reason);
Bool RequestCraftStart(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, UInt32 Code, UInt8 SlotIndex,
    UInt32 Count, const C2S_DATA_REQUEST_CRAFT_MATERIAL* Lines, const char** Reason);
Bool RequestCraftEnd(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, UInt8 SlotIndex,
    UInt32 InventorySlotIndex, const char** Reason);

// A cada segundo: conclui os pedidos vencidos e manda S2C 2252 (WorldSvr/Server.c)
Void RequestCraftUpdateAll(ServerContextRef Server);

EXTERN_C_END
