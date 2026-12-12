#pragma once
#include "Base.h"
#include "Constants.h"
#include "Item.h"
#include "Movement.h"

#define RUNTIME_MERCENARY_MAX_OWNED 64
#define RUNTIME_MERCENARY_MAX_ACTIVE 3
#define RUNTIME_MERCENARY_FAMILIARITY_GROUPS 16
#define RUNTIME_MERCENARY_PARTY_SLOTS 7 /* jogadores + mercenarios num grupo (PARTY_MAX_MEMBERS) */

#pragma pack(push, 1)
struct _RTMercenaryOwnedSlot { UInt32 ID; UInt8 Grade,Level; };
struct _RTMercenaryFamiliaritySlot { UInt8 Grade; UInt32 Exp; };
#pragma pack(pop)

struct _RTMercenaryInfo {
    Bool Loaded;
    UInt64 Revision;
    UInt16 Count;
    struct _RTMercenaryOwnedSlot Slots[RUNTIME_MERCENARY_MAX_OWNED];
    struct _RTMercenaryFamiliaritySlot Familiarity[RUNTIME_MERCENARY_FAMILIARITY_GROUPS];
};

/* Invocation is runtime state, separate from the portable persisted roster. */
struct _RTMercenaryActiveEffect { UInt32 BuffID; Timestamp ExpiresAt; Timestamp NextPulseAt; };
struct _RTMercenaryActiveSlot {
    UInt32 ID;
    UInt8 Grade,Level;
    /* Posicao fixa no registro de grupo (S2C 2028 +55/+139): captura oficial 20261120-203229 mostra o slot dispensado zerado e os
       outros no lugar; a proxima invocacao usa o primeiro livre */
    UInt8 PartySlot;
    Timestamp SummonedAt;
    Timestamp ExpiresAt;
    RTWorldRef World;
    UInt16 X,Y;
    Bool MovementReady;
    struct _RTMovement Movement;
    Timestamp NextAttackAt;
    Timestamp NextThinkAt;
    UInt8 AttackVariant;
    struct _RTMercenaryActiveEffect Effects[4];
};
struct _RTMercenaryActiveInfo {
    UInt8 Count;
    struct _RTMercenaryActiveSlot Slots[RUNTIME_MERCENARY_MAX_ACTIVE];
    Timestamp FamiliarityLastAt; /* fim do ultimo tick de 10 s ja contado na intimidade */
    Timestamp SummonReadyAt;     /* recarga da invocacao (Mercenary.SummonCooldownSec); so em memoria */
};

/* Resultados do S2C 2143 (receptor EP42 0x140898A04, textos do msg.enc; EP7 ASSISTANT_SUMMON_RESULT). 0 = "falhou" (1495). */
enum {
    RUNTIME_MERCENARY_SUMMON_FAILED = 0,
    RUNTIME_MERCENARY_SUMMON_SUCCESS = 1,
    RUNTIME_MERCENARY_SUMMON_COOLDOWN = 2,       /* 1488 */
    RUNTIME_MERCENARY_SUMMON_NOT_REGISTERED = 3, /* 1489 */
    RUNTIME_MERCENARY_SUMMON_WRONG_ITEM = 4,     /* 1222 */
    RUNTIME_MERCENARY_SUMMON_IN_PARTY = 5,       /* 1490 */
    RUNTIME_MERCENARY_SUMMON_PARTY_FULL = 6,     /* 1491 */
    RUNTIME_MERCENARY_SUMMON_LOW_LEVEL = 7,      /* 1492 */
    RUNTIME_MERCENARY_SUMMON_NOT_DUNGEON = 8,    /* 1493 */
    /* Receptor 0x140898A04: subtrai 1 oito vezes e testa ==3, ou seja Result 11 -> 1906; 12 caia no generico 1495 (20/11) */
    RUNTIME_MERCENARY_SUMMON_SAME_CATEGORY = 11, /* 1906 */
};

/* Resultado do S2C 2148 (receptor 0x140898CC4; EP7 ASSISTANT_ACTIVE_BUFF_RESULT) */
enum {
    RUNTIME_MERCENARY_ACTIVE_BUFF_SUCCESS = 1,
    RUNTIME_MERCENARY_ACTIVE_BUFF_COOLDOWN = 2,
    RUNTIME_MERCENARY_ACTIVE_BUFF_NOT_SUMMONED = 3,
    RUNTIME_MERCENARY_ACTIVE_BUFF_NONE = 4,
    RUNTIME_MERCENARY_ACTIVE_BUFF_NO_MEMBER = 5,  /* sem membro do grupo por perto */
    RUNTIME_MERCENARY_ACTIVE_BUFF_TWO_SUMMONED = 8, /* 1907: nao pode com dois invocados */
    RUNTIME_MERCENARY_ACTIVE_BUFF_ERROR = 7,
};

/* Tipo do S2C 2146 (receptor 0x140898C4C; EP7 AssistantCancelType) */
enum {
    RUNTIME_MERCENARY_CANCEL_DEAD = 1,
    RUNTIME_MERCENARY_CANCEL_TIME_OVER = 2,    /* 1498 */
    RUNTIME_MERCENARY_CANCEL_DUNGEON_OUT = 3,  /* 1499 */
    RUNTIME_MERCENARY_CANCEL_OTHER = 4,        /* 1500 "dispensado" */
};
/* Buffs de grupo recebidos do mercenario de outro membro (passive_party / active_party); so em memoria.
   Slots do Effects[] do dono: 0 passivo individual, 1 passivo de grupo, 2 gatilho individual, 3 ativo de grupo. */
#define RUNTIME_MERCENARY_MAX_RECEIVED 8
#define RUNTIME_MERCENARY_PARTY_BUFF_RANGE 32 /* tiles; o EP7 so diz "membros proximos" (inferencia: raio de visao) */
struct _RTMercenaryReceivedEffect { UInt32 OwnerIndex; UInt32 MercenaryID; UInt8 Level; UInt32 BuffID; Timestamp ExpiresAt; };
struct _RTMercenaryReceivedInfo { struct _RTMercenaryReceivedEffect Effects[RUNTIME_MERCENARY_MAX_RECEIVED]; };
/* Grava/renova um buff recebido; *Inserted=true se era novo. Falso sem espaco. */
Bool RTMercenaryReceive(struct _RTMercenaryReceivedInfo* Info,UInt32 OwnerIndex,UInt32 MercenaryID,UInt8 Level,UInt32 BuffID,
    Timestamp ExpiresAt,Timestamp Now,Bool* Inserted);
/* Tira os buffs que vieram deste mercenario (MercenaryID 0 = todos do dono); devolve quantos saiu */
UInt32 RTMercenaryRevokeReceived(struct _RTMercenaryReceivedInfo* Info,UInt32 OwnerIndex,UInt32 MercenaryID);

struct _RTMercenaryChange {
    struct _RTMercenaryInfo State;
    struct _RTMercenaryActiveInfo Active;
    struct _RTCharacterInventoryInfo* Inventory;
    struct _RTMercenaryOwnedSlot Result;
};

Bool RTMercenaryValidate(RTRuntimeDataContextRef Data,const struct _RTMercenaryInfo* State);
/* Registration: 0 success, 30002 duplicate, 1 unsupported/invalid. */
UInt32 RTMercenaryPrepareRegistration(RTRuntimeRef Runtime,const struct _RTMercenaryInfo* State,
    RTCharacterInventoryInfoRef Inventory,UInt16 CardSlot,Int64 NowSeconds,struct _RTMercenaryChange* Change);
/* Summoning: RUNTIME_MERCENARY_SUMMON_* (1 success). Change is written only on success. */
UInt32 RTMercenaryPrepareSummon(RTRuntimeRef Runtime,const struct _RTMercenaryInfo* State,
    const struct _RTMercenaryActiveInfo* Active,RTCharacterInventoryInfoRef Inventory,UInt32 ID,UInt16 MaterialSlot,
    RTWorldRef World,Int32 CharacterLevel,Timestamp Now,Int64 NowSeconds,struct _RTMercenaryChange* Change);
Bool RTMercenaryRemoveActive(struct _RTMercenaryActiveInfo* Active,UInt32 ID);
