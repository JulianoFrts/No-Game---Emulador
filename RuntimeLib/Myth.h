#pragma once

#include "Base.h"

EXTERN_C_BEGIN

#define RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT 78
#define RUNTIME_CHARACTER_MAX_MYTH_LEVEL 100
#define RUNTIME_CHARACTER_MIN_MYTH_RESET_LEVEL 95
#define RUNTIME_CHARACTER_MYTH_QUEST_INDEX 3663
#define RUNTIME_CHARACTER_MYTH_LEGACY_SIZE 960
#define RUNTIME_ITEM_ID_MEMORY_FRAGMENT 33557993U /* Fragmento de Memoria (item.enc tipo 187); nao e Force Gem */
#define RUNTIME_CHARACTER_MYTH_RESTORE_ITEM_DEFAULT RUNTIME_ITEM_ID_MEMORY_FRAGMENT
#define RUNTIME_ITEM_ID_MYTH_AMPLIFIER_FIRST 33557367 /* Amplificador Mitico (Abaixo de Nv 11) */
#define RUNTIME_ITEM_ID_MYTH_AMPLIFIER_LAST 33557377  /* Amplificador Mitico (Altissimo) */
#define RUNTIME_ITEM_MYTH_AMPLIFIER_DEFAULT_PERCENT 2 /* % da barra do MNv atual; sem fonte oficial (item.enc e WorldSvr EP36 nao trazem) */
#define RUNTIME_ITEM_ID_MYTH_ELIXIR_FIRST 33557407    /* Elixir Mitico (item.enc tipo 175 subtipo 16) */
#define RUNTIME_ITEM_ID_MYTH_ELIXIR_LAST 33557409
#define RUNTIME_ITEM_ID_ALLIANCE_MYTH_ELIXIR 33557411 /* Elixir da Alianca (MXP) */
#define RUNTIME_CHARACTER_MYTH_REBIRTH_SERVICE 32     /* Servico 2569 tipo 32 (preco no pool 32 da tabela 2571) */
#define RUNTIME_CHARACTER_MYTH_INIT_POINT 3 /* Myth.scp [Myth_main] Init_point (o Myth.enc EP42 nao traz) */

#pragma pack(push, 1)

struct _RTMythSlot {
    UInt8 SlotIndex;
    UInt8 PageIndex;
    UInt8 Tier;
    UInt8 Grade;
    UInt32 ForceID;
    Int32 Value;
};

struct _RTCharacterMythInfo {
    UInt8 Level;
    UInt64 Exp;
    Int32 Points;
    Int32 HolyPower;
    UInt32 RebirthCount;
    UInt8 StigmaGrade;
    UInt16 SlotCount;
    struct _RTMythSlot Slots[RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT];
    // Campos anexados (os primeiros 960 bytes continuam identicos ao formato antigo gravado no banco)
    UInt8 UnlockedLockGroup;
    Int32 StigmaExp;
    UInt8 HasRestoreSlot;
    struct _RTMythSlot RestoreSlot;
};

#pragma pack(pop)

Void RTCharacterApplyMythAttributes(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Bool RTCharacterCanStartMyth(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

/* Liberacao: ONv 100 + missao 3663 -> MNv 1 e Init_point MPT. Notify = avisar o cliente (falso no login) */
Bool RTCharacterMythActivate(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Bool Notify
);

Void RTCharacterAddMythExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
);

Bool RTCharacterMythLearnSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 PageIndex,
    UInt8 SlotIndex
);

Bool RTCharacterMythReset(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

UInt64 RTCharacterGetMythScaledReqExp(
    RTRuntimeDataContextRef Context,
    Int32 Level,
    UInt32 RebirthCount
);

UInt64 RTCharacterGetMythCumulativeBaseExp(
    RTRuntimeDataContextRef Context,
    Int32 Level,
    UInt32 RebirthCount
);

Int32 RTCharacterGetMythSlotValueType(
    RTRuntimeDataContextRef Context,
    UInt8 SlotIndex,
    UInt32 ForceID
);

Int32 RTCharacterRecalculateMythHolyPower(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Bool RTCharacterNormalizeMythState(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Bool RTCharacterMythRestoreSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 RestoreFlag,
    UInt8 PageIndex,
    UInt8 SlotIndex,
    Int32 ItemSlotCount,
    const UInt16* InventorySlots
);

/* MXP de um abate (WorldSvr oficial EP36 0x8a87d0): Exp x W_EXP / 100 se a dungeon esta no Get_Mxp, senao 0 */
UInt64 RTCharacterMythExpForDungeon(
    RTRuntimeDataContextRef Context,
    Int32 DungeonID,
    Int32 HardMode,
    UInt64 Exp
);

/* Toda dungeon do Get_Mxp do Myth.enc precisa de W_EXP > 0 no myth_mxp_dungeons.xml, sem repeticao */
Bool RTCharacterMythValidateMxpDungeons(
    RTRuntimeDataContextRef Data,
    RTRuntimeDataContextRef Rates
);

/* EXP de abate de monstro: com o Mitico liberado vira MXP so nas dungeons do Get_Mxp (sem OXP);
   antes disso segue o RTCharacterAddExp normal */
Void RTCharacterAddMonsterExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
);

/* Draw devolve um bilhete em [0, Bound): o WorldSvr usa RAND_bytes, os testes um RNG fixo */
typedef Bool (*RTMythDraw)(Void* Context, UInt32 Bound, UInt32* Ticket);

Void RTCharacterMythSetDraw(
    RTMythDraw Draw,
    Void* Context
);

/* Confere o myth_option_pool.xml contra o Myth.enc: todo slot com pool, forca/tipo/valor dentro do
   Value_info do slot, tier/grau presentes no Opt_Tier e soma de pesos valida */
Bool RTCharacterMythValidateRollPool(
    RTRuntimeDataContextRef Data,
    RTRuntimeDataContextRef Rates
);

/* Pool de sorteio do slot (myth_option_pool.xml) ou NULL */
RTDataMythRollPoolRef RTCharacterMythGetRollPool(
    RTRuntimeDataContextRef Context,
    Int32 PageIndex,
    Int32 SlotIndex
);

Bool RTCharacterMythUnlockLockGroup(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 PageIndex,
    UInt8 LockGroup
);

EXTERN_C_END
