#include "Achievement.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Notification.h"
#include "Server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(C2S_DATA_TITLE_EQUIP) == 16, "C2S 2218");
_Static_assert(sizeof(C2S_DATA_TITLE_UNEQUIP) == 14, "C2S 2219");
_Static_assert(sizeof(C2S_DATA_ACHIEVEMENT_LINK) == 12, "C2S 2220");
_Static_assert(sizeof(S2C_DATA_NFY_CHARACTER_TITLES) == 18, "S2C 2222");
_Static_assert(sizeof(S2C_DATA_NFY_ACHIEVEMENT_PROGRESS) == 30, "S2C 2224");

#define ACHIEVEMENT_CATEGORY_COUNT 14
#define ACHIEVEMENT_CATEGORY_SHARED 10
#define ACHIEVEMENT_CATEGORY_SHARED_MEMOIR 13
#define ACHIEVEMENT_MAX_STEPS 64
#define ACHIEVEMENT_TICK_MS 1000
#define ACHIEVEMENT_FLUSH_MS 10000
#define ACHIEVEMENT_NOTIFY_PER_TICK 5 /* o primeiro login completa varias de uma vez */

enum { ACHIEVEMENT_FLAG_DIRTY = 1, ACHIEVEMENT_FLAG_NOTIFY = 2 };
enum { ACHIEVEMENT_REWARD_SCORE = 1, ACHIEVEMENT_REWARD_TITLE = 2 };

typedef struct {
    Int32 ID;
    Int32 Category;
    Int32 Previous; /* posicao em kDefs; -1 = aberta desde o inicio */
    Int32 EndCount;
    const struct _RTDataAchievementReward* Reward;
} AchievementDef;

typedef struct {
    Int32 Def;
    UInt64 Bit;
    UInt64 GroupMask;
    Int32 Action;
    Int32 TargetType;
    Int32 SubType;
    Int64 Value;
    Int32 WhoType;
    Int32 WhoValue;
    Int32 SituationType; /* 0 = nenhuma */
    Int32 SituationSubType;
    Int32 SituationValue;
} AchievementStep;

typedef struct {
    const struct _RTDataTitle* Data;
    Int32 Def; /* -1 = nao vem de conquista: so pela tabela character_titles */
    Int32 Count; /* progresso em que o titulo e ganho */
    Int32 SlotType;
} AchievementTitle;

static AchievementDef kDefs[ACHIEVEMENT_MAX_COUNT];
static Int32 kDefCount;
static AchievementStep* kSteps;
static Int32 kStepCount;
static AchievementTitle kTitles[ACHIEVEMENT_MAX_COUNT];
static Int32 kTitleCount;

static Int32 AchievementFind(Int32 ID) {
    for (Int32 Index = 0; Index < kDefCount; Index++) {
        if (kDefs[Index].ID == ID) return Index;
    }
    return -1;
}

static Bool AchievementIsShared(Int32 Def) {
    return kDefs[Def].Category == ACHIEVEMENT_CATEGORY_SHARED || kDefs[Def].Category == ACHIEVEMENT_CATEGORY_SHARED_MEMOIR;
}

static Bool AchievementIsFinished(ClientContextRef Client, Int32 Def) {
    return Client->Achievements.Progress[Def] >= kDefs[Def].EndCount;
}

static Bool AchievementIsOpen(ClientContextRef Client, Int32 Def) {
    return kDefs[Def].Previous < 0 || AchievementIsFinished(Client, kDefs[Def].Previous);
}

static Bool AchievementCompileStep(RTRuntimeDataContextRef Data, const struct _RTDataAchievementConditionDetail* Detail, AchievementStep* Step) {
    const struct _RTDataAchievementTarget* Target = NULL;
    for (Int32 Index = 0; Index < Data->AchievementTargetCount && !Target; Index++) {
        if (Data->AchievementTargetList[Index].TargetID == Detail->TargetID) Target = &Data->AchievementTargetList[Index];
    }
    if (!Target) return false;
    Step->Action = Detail->ActionID;
    Step->TargetType = Target->Type;
    Step->SubType = Target->SubType;
    Step->Value = Target->Value1;

    Bool WhoFound = false;
    for (Int32 Index = 0; Index < Data->AchievementWhoCount; Index++) {
        if (Data->AchievementWhoList[Index].WhoID != Detail->WhoID) continue;
        Step->WhoType = Data->AchievementWhoList[Index].Type;
        Step->WhoValue = Data->AchievementWhoList[Index].Value;
        WhoFound = true;
    }
    Bool SituationFound = Detail->SituationID < 0;
    for (Int32 Index = 0; Index < Data->AchievementSituationCount; Index++) {
        if (Data->AchievementSituationList[Index].SituationID != Detail->SituationID) continue;
        Step->SituationType = Data->AchievementSituationList[Index].Type;
        Step->SituationSubType = Data->AchievementSituationList[Index].SubType;
        Step->SituationValue = Data->AchievementSituationList[Index].Value;
        SituationFound = true;
    }
    return WhoFound && SituationFound;
}

static Void AchievementLoadTitles(RTRuntimeDataContextRef Data) {
    for (Int32 Index = 0; Index < Data->TitleCount && kTitleCount < ACHIEVEMENT_MAX_COUNT; Index++) {
        const struct _RTDataTitle* Title = &Data->TitleList[Index];
        AchievementTitle Entry = { .Data = Title, .Def = AchievementFind(Title->AchievementID) };
        if (Title->TitleID < 1 || Title->TitleID > UINT16_MAX) continue;
        const struct _RTDataAchievementReward* Reward = Entry.Def < 0 ? NULL : kDefs[Entry.Def].Reward;
        for (Int32 Step = 0; Reward && Step < Reward->AchievementRewardDetailCount; Step++) {
            const struct _RTDataAchievementRewardDetail* Detail = &Reward->AchievementRewardDetailList[Step];
            if (Detail->Type == ACHIEVEMENT_REWARD_TITLE && Detail->Value == Title->TitleID) Entry.Count = Detail->Count;
        }
        if (Entry.Count < 1) Entry.Def = -1; /* titulos de evento, guilda e guerra */
        for (Int32 Sort = 0; Sort < Data->TitleSortCount; Sort++) {
            if (Data->TitleSortList[Sort].TitleID == Title->TitleID) Entry.SlotType = Data->TitleSortList[Sort].SlotType;
        }
        kTitles[kTitleCount++] = Entry;
    }
}

Void AchievementLoadData(ServerContextRef Server) {
    RTRuntimeDataContextRef Data = Server->Runtime->Context;
    kDefCount = kStepCount = kTitleCount = 0;
    free(kSteps);
    kSteps = NULL;
    if (!Data) return;

    Int32 Capacity = 0;
    for (Int32 Index = 0; Index < Data->AchievementConditionCount; Index++) {
        Capacity += Data->AchievementConditionList[Index].AchievementConditionDetailCount;
    }
    kSteps = calloc(MAX(Capacity, 1), sizeof(*kSteps));
    if (!kSteps) return;

    for (Int32 Index = 0; Index < Data->AchievementConditionCount && kDefCount < ACHIEVEMENT_MAX_COUNT; Index++) {
        const struct _RTDataAchievementCondition* Condition = &Data->AchievementConditionList[Index];
        AchievementDef* Def = &kDefs[kDefCount];
        memset(Def, 0, sizeof(*Def));
        Def->ID = Condition->AchievementID;
        for (Int32 Row = 0; Row < Data->AchievementRewardCount; Row++) {
            if (Data->AchievementRewardList[Row].AchievementID == Def->ID) Def->Reward = &Data->AchievementRewardList[Row];
        }
        if (!Def->Reward) continue;
        for (Int32 Step = 0; Step < Def->Reward->AchievementRewardDetailCount; Step++) {
            Def->EndCount = MAX(Def->EndCount, Def->Reward->AchievementRewardDetailList[Step].Count);
        }
        if (Def->ID < 1 || Def->ID > UINT16_MAX || Def->EndCount < 1) continue;
        for (Int32 Row = 0; Row < Data->AchievementSortCount; Row++) {
            if (Data->AchievementSortList[Row].AchievementID == Def->ID) Def->Category = Data->AchievementSortList[Row].Category;
        }
        if (Def->Category < 0 || Def->Category >= ACHIEVEMENT_CATEGORY_COUNT) Def->Category = 0;

        const Int32 DetailCount = MIN(Condition->AchievementConditionDetailCount, ACHIEVEMENT_MAX_STEPS);
        for (Int32 Detail = 0; Detail < DetailCount; Detail++) {
            AchievementStep Step = { .Def = kDefCount, .Bit = 1ULL << Detail };
            for (Int32 Other = 0; Other < DetailCount; Other++) {
                if (Condition->AchievementConditionDetailList[Other].Group == Condition->AchievementConditionDetailList[Detail].Group) {
                    Step.GroupMask |= 1ULL << Other;
                }
            }
            if (AchievementCompileStep(Data, &Condition->AchievementConditionDetailList[Detail], &Step)) kSteps[kStepCount++] = Step;
        }
        kDefCount++;
    }
    for (Int32 Def = 0; Def < kDefCount; Def++) {
        kDefs[Def].Previous = -1;
        for (Int32 Index = 0; Index < Data->AchievementConditionCount; Index++) {
            const struct _RTDataAchievementCondition* Condition = &Data->AchievementConditionList[Index];
            if (Condition->AchievementID == kDefs[Def].ID && Condition->PreviousID > 0) kDefs[Def].Previous = AchievementFind(Condition->PreviousID);
        }
    }
    AchievementLoadTitles(Data);
    LogMessageFormat(kDefCount ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "Achievement data ready: achievements=%d steps=%d titles=%d",
        kDefCount, kStepCount, kTitleCount);
}

static Int32 AchievementScore(ClientContextRef Client, Int32 Category) {
    Int32 Score = 0;
    for (Int32 Def = 0; Def < kDefCount; Def++) {
        if ((Category && kDefs[Def].Category != Category) || !Client->Achievements.Progress[Def]) continue;
        const struct _RTDataAchievementReward* Reward = kDefs[Def].Reward;
        for (Int32 Step = 0; Step < Reward->AchievementRewardDetailCount; Step++) {
            const struct _RTDataAchievementRewardDetail* Detail = &Reward->AchievementRewardDetailList[Step];
            if (Detail->Type == ACHIEVEMENT_REWARD_SCORE && Detail->Count <= Client->Achievements.Progress[Def]) Score += Detail->Value;
        }
    }
    return Score;
}

static Bool AchievementTitleMatchesNation(const AchievementTitle* Title, RTCharacterRef Character) {
    return Title->Data->Nation < 0 || Title->Data->Nation == Character->Nation;
}

static Bool AchievementHasTitle(ClientContextRef Client, Int32 Index) {
    if (Client->Achievements.TitleGranted[Index]) return true;
    return kTitles[Index].Def >= 0 && Client->Achievements.Progress[kTitles[Index].Def] >= kTitles[Index].Count;
}

/* Titulo ja ganho pelo personagem; NULL = nao tem */
static const AchievementTitle* AchievementOwnedTitle(ClientContextRef Client, Int32 TitleID) {
    for (Int32 Index = 0; TitleID > 0 && Index < kTitleCount; Index++) {
        if (kTitles[Index].Data->TitleID == TitleID) return AchievementHasTitle(Client, Index) ? &kTitles[Index] : NULL;
    }
    return NULL;
}

static Void AchievementAddForces(RTCharacterRef Character, const struct _RTDataTitle* Title) {
    for (Int32 Index = 0; Index < Title->TitleDetailCount; Index++) {
        const struct _RTDataTitleDetail* Detail = &Title->TitleDetailList[Index];
        if (Detail->ForceID <= 0 || !Detail->ForceValue) continue;
        Int32 Slot = 0;
        while (Slot < Character->TitleForceCount && Character->TitleForces[Slot].ForceID != Detail->ForceID) Slot++;
        if (Slot >= RUNTIME_CHARACTER_MAX_TITLE_FORCES) continue;
        if (Slot == Character->TitleForceCount) {
            Character->TitleForces[Slot].ForceID = Detail->ForceID;
            Character->TitleForces[Slot].Value = 0;
            Character->TitleForceCount++;
        }
        Character->TitleForces[Slot].Value += Detail->ForceValue;
    }
}

Void AchievementApplyForces(ClientContextRef Client, RTCharacterRef Character) {
    Character->TitleForceCount = 0;
    if (!Client->Achievements.Loaded) return;
    for (Int32 Index = 0; Index < kTitleCount; Index++) {
        const AchievementTitle* Title = &kTitles[Index];
        if (!AchievementHasTitle(Client, Index) || !AchievementTitleMatchesNation(Title, Character)) continue;
        if (Title->SlotType > 0 && (Title->SlotType >= RUNTIME_CHARACTER_TITLE_SLOT_COUNT ||
            Character->TitleSlots[Title->SlotType] != Title->Data->TitleID)) continue;
        AchievementAddForces(Character, Title->Data);
    }
}

static Void AchievementAdvance(ClientContextRef Client, const AchievementStep* Step, Int32 Amount) {
    Int32* Progress = &Client->Achievements.Progress[Step->Def];
    UInt64* Steps = &Client->Achievements.Steps[Step->Def];
    const Int32 EndCount = kDefs[Step->Def].EndCount;
    if (Step->GroupMask == Step->Bit) {
        *Progress = (Int32)MIN((Int64)*Progress + Amount, EndCount);
        if (*Progress >= EndCount) *Steps |= Step->Bit;
    } else {
        if (*Steps & Step->Bit) return;
        *Steps |= Step->Bit;
        if ((*Steps & Step->GroupMask) == Step->GroupMask) {
            *Progress += 1;
            if (*Progress < EndCount) *Steps &= ~Step->GroupMask;
        }
    }
    Client->Achievements.Flags[Step->Def] |= ACHIEVEMENT_FLAG_DIRTY | ACHIEVEMENT_FLAG_NOTIFY;
}

static Int32 AchievementBattleStyle(RTCharacterRef Character) {
    return Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
}

/* who.type: 0 qualquer um, 2 classe (o Gladiador esta como tipo 1 valor 7), 3 sozinho (1) ou em grupo (2). Os outros o servidor nao confere */
static Bool AchievementMatchesWho(ClientContextRef Client, RTCharacterRef Character, const AchievementStep* Step) {
    switch (Step->WhoType) {
    case 0: return true;
    case 1: return Step->WhoValue == 7 && AchievementBattleStyle(Character) == 7;
    case 2: return AchievementBattleStyle(Character) == Step->WhoValue;
    case 3: return Step->WhoValue == 1 ? Client->PartyMemberCount <= 1 : Step->WhoValue == 2 && Client->PartyMemberCount > 1;
    default: return false;
    }
}

/* situation.type 6: tempo de conclusao em segundos (1 = no maximo, 2 = no minimo) */
static Bool AchievementMatchesSituation(const AchievementStep* Step, const AchievementEvent* Event) {
    if (!Step->SituationType) return true;
    if (Step->SituationType != 6 || Event->ElapsedSeconds < 0) return false;
    if (Step->SituationSubType == 1) return Event->ElapsedSeconds <= Step->SituationValue;
    return Step->SituationSubType == 2 && Event->ElapsedSeconds >= Step->SituationValue;
}

static Bool AchievementMatchesTarget(const AchievementStep* Step, const AchievementEvent* Event) {
    if (Step->TargetType != Event->TargetType) return false;
    if (Step->SubType == 0) return true; /* qualquer um do tipo */
    if (Step->SubType != Event->SubType) return false;
    /* Compra na loja: o valor pedido e o minimo */
    return Step->Action == ACHIEVEMENT_ACTION_SPEND_ALZ ? Event->Value >= Step->Value : Event->Value == Step->Value;
}

Void AchievementOnEvent(ServerContextRef Server, ClientContextRef Client, const AchievementEvent* Event) {
    if (!Client->Achievements.Loaded || Event->Amount < 1 || Client->CharacterEntity.Serial < 1) return;
    RTCharacterRef Character = NULL;
    for (Int32 Index = 0; Index < kStepCount; Index++) {
        const AchievementStep* Step = &kSteps[Index];
        if (Step->Action != Event->Action || !AchievementMatchesTarget(Step, Event) || !AchievementMatchesSituation(Step, Event)) continue;
        if (AchievementIsFinished(Client, Step->Def) || !AchievementIsOpen(Client, Step->Def)) continue;
        if (!Character) Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character) return;
        if (AchievementMatchesWho(Client, Character, Step)) AchievementAdvance(Client, Step, Event->Amount);
    }
}

static Bool AchievementSlotMatches(RTRuntimeRef Runtime, const struct _RTItemSlot* Slot, const AchievementStep* Step) {
    const Int64 ItemID = (Int64)(Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX);
    if (Step->SubType == 1) return ItemID == Step->Value;
    if (Step->SubType != 2) return false;
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    return Data && Data->ItemType == Step->Value;
}

static Bool AchievementHasItem(RTRuntimeRef Runtime, RTCharacterRef Character, const AchievementStep* Step, Bool OnlyEquipped) {
    for (UInt32 Index = 0; Index < Character->EquipmentInfo.Count; Index++) {
        if (AchievementSlotMatches(Runtime, &Character->EquipmentInfo.Slots[Index], Step)) return true;
    }
    for (UInt32 Index = 0; !OnlyEquipped && Index < Character->InventoryInfo.Count; Index++) {
        if (AchievementSlotMatches(Runtime, &Character->InventoryInfo.Slots[Index], Step)) return true;
    }
    return false;
}

static Int64 AchievementCombinedLevel(ClientContextRef Client, RTCharacterRef Character) {
    Int64 Total = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    for (Int32 Index = 0; Index < MAX_CHARACTER_COUNT; Index++) {
        if (Client->Characters[Index].ID > 0 && Client->Characters[Index].ID != Client->CharacterDatabaseID) Total += Client->Characters[Index].Level;
    }
    return Total;
}

static Bool AchievementReached(ClientContextRef Client, RTCharacterRef Character, const AchievementStep* Step) {
    Int64 Current;
    switch (Step->SubType) {
    case 1: Current = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level; break;
    case 2: Current = Character->Info.Honor.Rank; break;
    case 3: Current = Character->Info.Ability.Point; break;
    case 4: Current = Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT]; break;
    case 5: Current = (Int64)Character->Info.Honor.Exp; break;
    case 6: Current = Character->Info.Skill.Rank; break;
    case 7: Current = AchievementCombinedLevel(Client, Character); break;
    case 8: Current = Character->MythInfo.RebirthCount; break;
    default: return false;
    }
    return Current >= Step->Value;
}

/* Conquistas que dependem do estado do personagem. Vale tambem para o que ele ja tinha antes deste sistema existir */
static Bool AchievementStateHolds(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character, const AchievementStep* Step) {
    if (Step->SituationType) return false;
    const Bool IsItem = Step->TargetType == ACHIEVEMENT_TARGET_ITEM || Step->TargetType == ACHIEVEMENT_TARGET_MATERIAL;
    switch (Step->Action) {
    case ACHIEVEMENT_ACTION_REACH:
        return Step->TargetType == ACHIEVEMENT_TARGET_CHARACTER && AchievementReached(Client, Character, Step);
    case ACHIEVEMENT_ACTION_QUEST:
        return Step->TargetType == ACHIEVEMENT_TARGET_QUEST && Step->SubType == 1 && RTCharacterQuestFlagIsSet(Character, (Int32)Step->Value);
    case ACHIEVEMENT_ACTION_OBTAIN:
    case ACHIEVEMENT_ACTION_COLLECT:
        return IsItem && AchievementHasItem(Runtime, Character, Step, false);
    case ACHIEVEMENT_ACTION_EQUIP:
        return IsItem && AchievementHasItem(Runtime, Character, Step, true);
    case ACHIEVEMENT_ACTION_ALZ:
        if (Step->TargetType != ACHIEVEMENT_TARGET_ALZ) return false;
        if (Step->SubType == 1) return Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] >= (UInt64)Step->Value;
        return Step->SubType == 2 && Client->Account.WarehouseData.Info.Currency >= (UInt64)Step->Value;
    case ACHIEVEMENT_ACTION_ACHIEVE:
        if (Step->TargetType != ACHIEVEMENT_TARGET_ACHIEVEMENT) return false;
        if (Step->SubType == 1) {
            const Int32 Def = AchievementFind((Int32)Step->Value);
            return Def >= 0 && AchievementIsFinished(Client, Def);
        }
        return Step->SubType == 2 && AchievementScore(Client, 0) >= Step->Value;
    default:
        return false;
    }
}

static Void AchievementCheckState(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character) {
    for (Int32 Index = 0; Index < kStepCount; Index++) {
        const AchievementStep* Step = &kSteps[Index];
        /* Com meta maior que 1 quem conta sao os eventos */
        if (kDefs[Step->Def].EndCount != 1 || (Client->Achievements.Steps[Step->Def] & Step->Bit)) continue;
        if (AchievementIsFinished(Client, Step->Def) || !AchievementIsOpen(Client, Step->Def)) continue;
        if (!AchievementMatchesWho(Client, Character, Step) || !AchievementStateHolds(Runtime, Client, Character, Step)) continue;
        AchievementAdvance(Client, Step, 1);
    }
}

/* Avisa o progresso de uma conquista; true = ganhou titulo */
static Bool AchievementNotify(ServerContextRef Server, ClientContextRef Client, Int32 Def) {
    const Int32 Sent = Client->Achievements.Sent[Def], Progress = Client->Achievements.Progress[Def];
    const Bool Finished = Progress >= kDefs[Def].EndCount && Sent < kDefs[Def].EndCount;
    Int32 Gained[8], GainedCount = 0;
    for (Int32 Index = 0; Index < kTitleCount && GainedCount < 8; Index++) {
        if (kTitles[Index].Def == Def && kTitles[Index].Count > Sent && kTitles[Index].Count <= Progress) Gained[GainedCount++] = kTitles[Index].Data->TitleID;
    }
    Client->Achievements.Flags[Def] &= ~ACHIEVEMENT_FLAG_NOTIFY;
    Client->Achievements.Sent[Def] = Progress;

    S2C_DATA_NFY_ACHIEVEMENT_PROGRESS* Packet = PacketInit(S2C_DATA_NFY_ACHIEVEMENT_PROGRESS);
    Packet->Command = S2C_NFY_ACHIEVEMENT_PROGRESS;
    Packet->AchievementID = (UInt16)kDefs[Def].ID;
    Packet->Progress = Progress;
    Packet->Steps = (UInt16)Client->Achievements.Steps[Def];
    Packet->Category = kDefs[Def].Category;
    Packet->CategoryScore = AchievementScore(Client, kDefs[Def].Category);
    Packet->TitleID = GainedCount ? (UInt16)Gained[0] : 0;
    Packet->Finished = Finished;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);

    for (Int32 Index = 1; Index < GainedCount; Index++) {
        S2C_DATA_NFY_TITLE_GAIN* Title = PacketInit(S2C_DATA_NFY_TITLE_GAIN);
        Title->Command = S2C_NFY_TITLE_GAIN;
        Title->TitleID = (UInt16)Gained[Index];
        SocketSend(Server->ClientSocket, Client->Connection, Title);
    }
    for (Int32 Next = 0; Finished && Next < kDefCount; Next++) {
        if (kDefs[Next].Previous != Def) continue;
        S2C_DATA_NFY_ACHIEVEMENT_OPEN* Open = PacketInit(S2C_DATA_NFY_ACHIEVEMENT_OPEN);
        Open->Command = S2C_NFY_ACHIEVEMENT_OPEN;
        Open->AchievementID = (UInt16)kDefs[Next].ID;
        SocketSend(Server->ClientSocket, Client->Connection, Open);
    }
    if (Finished || GainedCount) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "ACHIEVEMENT reached: character=%d achievement=%d progress=%d finished=%d title=%d",
            Client->CharacterDatabaseID, kDefs[Def].ID, Progress, Finished, GainedCount ? Gained[0] : 0);
    }
    return GainedCount > 0;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* AchievementDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-achievements");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}
#endif

/* Grava o que mudou; o que falhar continua marcado para a proxima vez */
static Bool AchievementSave(ClientContextRef Client) {
#ifdef CABAL_DATABASE_POSTGRESQL
    static Char Shared[ACHIEVEMENT_MAX_COUNT * 2 + 3], IDs[ACHIEVEMENT_MAX_COUNT * 7 + 3], Progress[ACHIEVEMENT_MAX_COUNT * 12 + 3],
        Steps[ACHIEVEMENT_MAX_COUNT * 21 + 3];
    size_t SharedLength = 0, IDLength = 0, ProgressLength = 0, StepLength = 0;
    Int32 Count = 0;
    for (Int32 Def = 0; Def < kDefCount; Def++) {
        if (!(Client->Achievements.Flags[Def] & ACHIEVEMENT_FLAG_DIRTY)) continue;
        const Char Separator = Count++ ? ',' : '{';
        SharedLength += snprintf(Shared + SharedLength, sizeof(Shared) - SharedLength, "%c%c", Separator, AchievementIsShared(Def) ? 't' : 'f');
        IDLength += snprintf(IDs + IDLength, sizeof(IDs) - IDLength, "%c%d", Separator, kDefs[Def].ID);
        ProgressLength += snprintf(Progress + ProgressLength, sizeof(Progress) - ProgressLength, "%c%d", Separator, Client->Achievements.Progress[Def]);
        StepLength += snprintf(Steps + StepLength, sizeof(Steps) - StepLength, "%c%lld", Separator, (long long)Client->Achievements.Steps[Def]);
    }
    if (!Count) return true;
    strcpy(Shared + SharedLength, "}");
    strcpy(IDs + IDLength, "}");
    strcpy(Progress + ProgressLength, "}");
    strcpy(Steps + StepLength, "}");

    PGconn* DB = AchievementDatabase();
    Char Character[16], Account[16];
    snprintf(Character, sizeof(Character), "%d", Client->Achievements.CharacterID);
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    const char* Values[] = { Character, Account, Shared, IDs, Progress, Steps };
    PGresult* Result = DB ? PQexecParams(DB,
        "INSERT INTO character_achievements AS a (owner_id, shared, achievement_id, progress, steps) "
        "SELECT CASE WHEN t.s THEN $2::int ELSE $1::int END, t.s, t.id, t.p, t.m "
        "FROM unnest($3::boolean[], $4::int[], $5::int[], $6::bigint[]) AS t(s, id, p, m) "
        "ON CONFLICT (owner_id, shared, achievement_id) DO UPDATE SET progress = GREATEST(a.progress, EXCLUDED.progress), steps = EXCLUDED.steps",
        6, NULL, Values, NULL, NULL, 0) : NULL;
    const Bool Saved = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Saved) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Achievement save failed: character=%d rows=%d %s", Client->Achievements.CharacterID, Count,
            DB ? PQerrorMessage(DB) : "database unavailable");
    }
    PQclear(Result);
    for (Int32 Def = 0; Saved && Def < kDefCount; Def++) Client->Achievements.Flags[Def] &= ~ACHIEVEMENT_FLAG_DIRTY;
    return Saved;
#else
    (void)Client;
    return false;
#endif
}

static Bool AchievementSaveSlots(ClientContextRef Client, const UInt16* Slots) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = AchievementDatabase();
    if (!DB) return false;
    Char Text[1 + RUNTIME_CHARACTER_TITLE_SLOT_COUNT][16];
    const char* Values[1 + RUNTIME_CHARACTER_TITLE_SLOT_COUNT];
    snprintf(Text[0], sizeof(Text[0]), "%d", Client->CharacterDatabaseID);
    Values[0] = Text[0];
    for (Int32 Slot = 0; Slot < RUNTIME_CHARACTER_TITLE_SLOT_COUNT; Slot++) {
        snprintf(Text[Slot + 1], sizeof(Text[0]), "%u", (UInt32)Slots[Slot]);
        Values[Slot + 1] = Text[Slot + 1];
    }
    PGresult* Result = PQexecParams(DB,
        "INSERT INTO character_title_slots (character_id, slot_display, slot_event, slot_war, slot_skill) "
        "VALUES ($1::int, $2::int, $3::int, $4::int, $5::int) ON CONFLICT (character_id) DO UPDATE SET slot_display = EXCLUDED.slot_display, "
        "slot_event = EXCLUDED.slot_event, slot_war = EXCLUDED.slot_war, slot_skill = EXCLUDED.slot_skill",
        1 + RUNTIME_CHARACTER_TITLE_SLOT_COUNT, NULL, Values, NULL, NULL, 0);
    const Bool Saved = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    return Saved;
#else
    (void)Client; (void)Slots;
    return false;
#endif
}

Bool AchievementLoad(ClientContextRef Client, Int32 CharacterID, UInt16 Slots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT]) {
    memset(&Client->Achievements, 0, sizeof(Client->Achievements));
    memset(Slots, 0, sizeof(UInt16) * RUNTIME_CHARACTER_TITLE_SLOT_COUNT);
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = AchievementDatabase();
    if (!DB || !kDefCount) return false;
    Char Character[16], Account[16];
    snprintf(Character, sizeof(Character), "%d", CharacterID);
    snprintf(Account, sizeof(Account), "%d", Client->Account.AccountID);
    const char* Values[] = { Character, Account };
    PGresult* Rows = PQexecParams(DB, "SELECT achievement_id, progress, steps FROM character_achievements "
        "WHERE (owner_id = $1::int AND NOT shared) OR (owner_id = $2::int AND shared)", 2, NULL, Values, NULL, NULL, 0);
    Bool Success = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    for (Int32 Row = 0; Success && Row < PQntuples(Rows); Row++) {
        const Int32 Def = AchievementFind(atoi(PQgetvalue(Rows, Row, 0)));
        if (Def < 0) continue;
        Client->Achievements.Progress[Def] = MIN(atoi(PQgetvalue(Rows, Row, 1)), kDefs[Def].EndCount);
        Client->Achievements.Sent[Def] = Client->Achievements.Progress[Def];
        Client->Achievements.Steps[Def] = (UInt64)strtoll(PQgetvalue(Rows, Row, 2), NULL, 10);
    }
    PQclear(Rows);
    if (!Success) return false;

    Rows = PQexecParams(DB, "SELECT title_id FROM character_titles WHERE character_id = $1::int", 1, NULL, Values, NULL, NULL, 0);
    Success = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    for (Int32 Row = 0; Success && Row < PQntuples(Rows); Row++) {
        const Int32 TitleID = atoi(PQgetvalue(Rows, Row, 0));
        for (Int32 Index = 0; Index < kTitleCount; Index++) {
            if (kTitles[Index].Data->TitleID == TitleID) Client->Achievements.TitleGranted[Index] = true;
        }
    }
    PQclear(Rows);
    if (!Success) return false;

    Rows = PQexecParams(DB, "SELECT slot_display, slot_event, slot_war, slot_skill FROM character_title_slots WHERE character_id = $1::int",
        1, NULL, Values, NULL, NULL, 0);
    Success = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    for (Int32 Slot = 0; Success && PQntuples(Rows) == 1 && Slot < RUNTIME_CHARACTER_TITLE_SLOT_COUNT; Slot++) {
        const Int32 TitleID = atoi(PQgetvalue(Rows, 0, Slot));
        if (AchievementOwnedTitle(Client, TitleID)) Slots[Slot] = (UInt16)TitleID;
    }
    PQclear(Rows);
    Client->Achievements.CharacterID = CharacterID;
    Client->Achievements.Loaded = Success;
    return Success;
#else
    (void)CharacterID;
    return false;
#endif
}

Void AchievementAppendInitialize(ClientContextRef Client, UInt32* AchievementRecords, UInt32* TitleRecords) {
    *AchievementRecords = *TitleRecords = 0;
    if (!Client->Achievements.Loaded) return;
    for (Int32 Def = 0; Def < kDefCount; Def++) {
        if (!AchievementIsOpen(Client, Def)) continue;
        PacketAppendValue(UInt16, (UInt16)kDefs[Def].ID);
        PacketAppendValue(Int32, Client->Achievements.Progress[Def]);
        PacketAppendValue(UInt16, (UInt16)Client->Achievements.Steps[Def]);
        *AchievementRecords += 1;
    }
    for (Int32 Index = 0; Index < kTitleCount; Index++) {
        if (!AchievementHasTitle(Client, Index)) continue;
        PacketAppendValue(UInt16, (UInt16)kTitles[Index].Data->TitleID);
        PacketAppendValue(UInt32, 0); /* sem prazo */
        *TitleRecords += 1;
    }
}

Void AchievementWriteInitialize(ClientContextRef Client, const UInt16 Slots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT], UInt8* Frame,
    UInt32 AchievementRecords, UInt32 TitleRecords) {
    if (!Client->Achievements.Loaded) return;
    for (Int32 Category = 0; Category < ACHIEVEMENT_CATEGORY_COUNT; Category++) {
        const Int32 Score = AchievementScore(Client, Category);
        memcpy(Frame + 6366 + Category * sizeof(Score), &Score, sizeof(Score));
    }
    memcpy(Frame + 6422, Slots, sizeof(UInt16) * RUNTIME_CHARACTER_TITLE_SLOT_COUNT);
    memcpy(Frame + 6430, &AchievementRecords, sizeof(AchievementRecords));
    memcpy(Frame + 6434, &TitleRecords, sizeof(TitleRecords));
}

Void AchievementUpdate(ServerContextRef Server) {
    if (!kDefCount || !Server->ClientSocket) return;
    const Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !Client->Achievements.Loaded ||
            Client->CharacterEntity.Serial < 1 || Now < Client->Achievements.NextTick) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character) continue;
        Client->Achievements.NextTick = Now + ACHIEVEMENT_TICK_MS;
        if (!Client->Achievements.FlushAt) Client->Achievements.FlushAt = Now + ACHIEVEMENT_FLUSH_MS;

        AchievementCheckState(Server->Runtime, Client, Character);
        Bool TitleGained = false;
        Int32 Notified = 0;
        for (Int32 Def = 0; Def < kDefCount && Notified < ACHIEVEMENT_NOTIFY_PER_TICK; Def++) {
            if (!(Client->Achievements.Flags[Def] & ACHIEVEMENT_FLAG_NOTIFY)) continue;
            if (AchievementNotify(Server, Client, Def)) TitleGained = true;
            Notified++;
        }
        if (TitleGained) {
            AchievementApplyForces(Client, Character);
            RTCharacterRefreshEquipmentAttributes(Server->Runtime, Character);
        }
        if (TitleGained || Now >= Client->Achievements.FlushAt) {
            AchievementSave(Client);
            Client->Achievements.FlushAt = Now + ACHIEVEMENT_FLUSH_MS;
        }
    }
}

Void AchievementOnCharacterLeave(ClientContextRef Client) {
    if (!Client->Achievements.Loaded) return;
    AchievementSave(Client);
    Client->Achievements.Loaded = false;
}

static Bool TitleChangeSlot(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 SlotIndex, Int32 TitleID) {
    if (!Client || !Character || !Client->Achievements.Loaded || SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_TITLE_SLOT_COUNT) return false;
    if (TitleID) {
        const AchievementTitle* Title = AchievementOwnedTitle(Client, TitleID);
        if (!Title || !AchievementTitleMatchesNation(Title, Character) || (SlotIndex > 0 && Title->SlotType != SlotIndex)) return false;
    }
    UInt16 Slots[RUNTIME_CHARACTER_TITLE_SLOT_COUNT];
    memcpy(Slots, Character->TitleSlots, sizeof(Slots));
    Slots[SlotIndex] = (UInt16)TitleID;
    if (!AchievementSaveSlots(Client, Slots)) return false;
    memcpy(Character->TitleSlots, Slots, sizeof(Slots));
    if (SlotIndex > 0) {
        AchievementApplyForces(Client, Character);
        RTCharacterRefreshEquipmentAttributes(Server->Runtime, Character);
    }
    return true;
}

static Void TitleBroadcast(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
    if (!World) return;
    S2C_DATA_NFY_CHARACTER_TITLES* Packet = PacketInit(S2C_DATA_NFY_CHARACTER_TITLES);
    Packet->Command = S2C_NFY_CHARACTER_TITLES;
    Packet->CharacterIndex = Client->CharacterIndex;
    memcpy(Packet->TitleSlots, Character->TitleSlots, sizeof(Character->TitleSlots));
    BroadcastVisibleToWorld(Server, World, Character->ID, Character, Character->Movement.PositionCurrent.X,
        Character->Movement.PositionCurrent.Y, Packet);
}

CLIENT_PROCEDURE_BINDING(TITLE_EQUIP) {
    if (Packet->Signature.Length < sizeof(*Packet)) return;
    const Int32 SlotIndex = Packet->SlotIndex, TitleID = Packet->TitleID;
    const Bool Changed = TitleID > 0 && TitleChangeSlot(Server, Client, Character, SlotIndex, TitleID);
    LogMessageFormat(Changed ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "TITLE equip: character=%d slot=%d title=%d result=%d",
        Client ? Client->CharacterDatabaseID : -1, SlotIndex, TitleID, Changed);
    S2C_DATA_TITLE_EQUIP* Response = PacketInit(S2C_DATA_TITLE_EQUIP);
    Response->Command = S2C_TITLE_EQUIP;
    Response->Result = Changed;
    SocketSend(Socket, Connection, Response);
    if (Changed) TitleBroadcast(Server, Client, Character);
}

CLIENT_PROCEDURE_BINDING(TITLE_UNEQUIP) {
    if (Packet->Signature.Length < sizeof(*Packet)) return;
    const Int32 SlotIndex = Packet->SlotIndex;
    const Bool Changed = TitleChangeSlot(Server, Client, Character, SlotIndex, 0);
    S2C_DATA_TITLE_UNEQUIP* Response = PacketInit(S2C_DATA_TITLE_UNEQUIP);
    Response->Command = S2C_TITLE_UNEQUIP;
    Response->Result = Changed;
    SocketSend(Socket, Connection, Response);
    if (Changed) TitleBroadcast(Server, Client, Character);
}

CLIENT_PROCEDURE_BINDING(ACHIEVEMENT_LINK) {
    if (!Client || Packet->Signature.Length < sizeof(*Packet)) return;
    const Int32 Def = AchievementFind(Packet->AchievementID);
    S2C_DATA_ACHIEVEMENT_LINK* Response = PacketInit(S2C_DATA_ACHIEVEMENT_LINK);
    Response->Command = S2C_ACHIEVEMENT_LINK;
    Response->Result = Client->Achievements.Loaded && Def >= 0 && AchievementIsOpen(Client, Def) ? 3 : 0;
    SocketSend(Socket, Connection, Response);
}
