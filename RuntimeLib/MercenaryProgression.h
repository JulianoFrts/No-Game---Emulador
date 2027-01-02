#pragma once
#include "Mercenary.h"

struct _RTMercenaryProgressRequest {
    UInt16 Command;
    UInt32 ID;
    UInt16 Destination;
    UInt16 Count;
    UInt16 Slots[RUNTIME_INVENTORY_TOTAL_SIZE];
};
typedef Bool (*RTMercenaryDraw)(Void* Context,UInt32 Bound,UInt32* Ticket);
/* Native results: 0 success, 9 consumed but random upgrade failed,
 * 8 invalid/no consumption, 30001 limit. Output remains unchanged on refusal. */
UInt16 RTMercenaryPrepareProgress(RTRuntimeRef Runtime,const struct _RTMercenaryInfo* State,
    RTCharacterInventoryInfoRef Inventory,const struct _RTMercenaryProgressRequest* Request,Int64 Now,
    RTMercenaryDraw Draw,Void* Context,struct _RTMercenaryChange* Change);
/* C2S 2777 "desligar" (receptor 0x14089945C... 0x140899644): so Transcendencia (categoria 4, Mr. Wormy "can be sealed for
   trading"), nao invocado; tira do elenco e cria a carta com opcoes grau<<8|nivel (tooltip 0x1406E76C4) no slot livre enviado.
   0 ok; 1 recusa (o cliente mostra 1944). */
#define RUNTIME_MERCENARY_CATEGORY_TRANSCENDENCE 4
UInt32 RTMercenaryPrepareUnbind(RTRuntimeRef Runtime,const struct _RTMercenaryInfo* State,const struct _RTMercenaryActiveInfo* Active,
    RTCharacterInventoryInfoRef Inventory,UInt32 ID,UInt16 Destination,struct _RTMercenaryChange* Change,struct _RTItemSlot* Result);
/* Selo da carta = bit 28 do serial (cliente 0x140A0A29C: serial & 0x10000000; com ele o uso da carta abre "Romper o Selo",
   0x140943980). C2S 2778 {u32 slot da carta, u32 slot do kit ou 0}: sem kit rompe (limpa o bit); com o kit tipo 166 sela
   (liga o bit, gasta um kit; so Transcendencia). 0 ok (NewSerial = serial novo), 1 recusa. */
#define RUNTIME_ITEM_MASK_MERCENARY_SEALED 0x10000000ULL
UInt32 RTMercenaryPrepareSeal(RTRuntimeRef Runtime,RTCharacterInventoryInfoRef Inventory,UInt16 CardSlot,UInt16 KitSlot,Int64 Now,
    RTCharacterInventoryInfoRef Output,UInt64* NewSerial);
UInt16 RTMercenaryPrepareCraft(RTRuntimeRef Runtime,const struct _RTMercenaryInfo* State,
    RTCharacterInventoryInfoRef Inventory,const struct _RTMercenaryProgressRequest* Request,Int64 Now,
    struct _RTMercenaryChange* Change,struct _RTItemSlot* Result);
