#pragma once

#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <RuntimeLib/Runtime.h>
#include <RuntimeLib/Item.h>
#include <RuntimeLib/Upgrade.h>
#include <stdlib.h>
#include <string.h>

EXTERN_C_BEGIN

static inline UInt32 UpgradeParseOutcomeMask(const Char* Value) {
    if (!Value || !Value[0]) return 0;
    UInt32 Mask = 0;
    const Char* Ptr = Value;
    while (*Ptr) {
        while (*Ptr == ' ' || *Ptr == '\t' || *Ptr == ',') Ptr++;
        if (!*Ptr) break;
        Char* End = NULL;
        long Slot = strtol(Ptr, &End, 10);
        if (End == Ptr) break;
        if (Slot >= 0 && Slot < 7) {
            Mask |= (1U << (UInt32)Slot);
        }
        Ptr = End;
    }
    return Mask;
}

static inline UInt32 UpgradeParseChaosGroupMask(Int32 BufferKind, const Char* Value) {
    if (BufferKind == 0) return 0xFFFFFFFFU;
    if (!Value || !Value[0]) return 0;
    UInt32 Mask = 0;
    const Char* Ptr = Value;
    while (*Ptr) {
        while (*Ptr == ' ' || *Ptr == '\t' || *Ptr == ',') Ptr++;
        if (!*Ptr) break;
        Char* End = NULL;
        long GroupID = strtol(Ptr, &End, 10);
        if (End == Ptr) break;
        if (GroupID >= -1 && GroupID <= 30) {
            Mask |= (1U << (UInt32)(GroupID + 1));
        }
        Ptr = End;
    }
    return Mask;
}

static inline Int32 UpgradeParseDivineItemType(const Char* TypeStr) {
    if (!TypeStr) return -1;
    if (strcmp(TypeStr, "MG") == 0) return RUNTIME_ITEM_TYPE_FORCE_CONTROLLER;
    if (strcmp(TypeStr, "1H") == 0) return RUNTIME_ITEM_TYPE_WEAPON_ONE_HAND;
    if (strcmp(TypeStr, "2H") == 0) return RUNTIME_ITEM_TYPE_WEAPON_TWO_HAND;
    if (strcmp(TypeStr, "SUIT") == 0) return RUNTIME_ITEM_TYPE_SUIT;
    if (strcmp(TypeStr, "GLOVE") == 0) return RUNTIME_ITEM_TYPE_GLOVES;
    if (strcmp(TypeStr, "BOOT") == 0) return RUNTIME_ITEM_TYPE_BOOTS;
    if (strcmp(TypeStr, "HELM") == 0) return RUNTIME_ITEM_TYPE_HELMED1;
    if (strcmp(TypeStr, "BIKE") == 0) return RUNTIME_ITEM_TYPE_VEHICLE_BIKE;
    if (strcmp(TypeStr, "CHAKRAM") == 0) return RUNTIME_ITEM_TYPE_CHAKRAM;
    if (strcmp(TypeStr, "DivineToken") == 0) return RUNTIME_ITEM_TYPE_DIVINE_UPGRADE_TOKEN;
    return -1;
}

static inline struct _RTUpgradeChaosGroupEntry* UpgradeFindOrCreateChaosGroup(
    struct _RTUpgradeChaosTable* Table,
    Int32 GroupID
) {
    for (Int32 i = 0; i < Table->GroupCount; i++) {
        if (Table->Groups[i].GroupID == GroupID) return &Table->Groups[i];
    }
    if (Table->GroupCount >= RUNTIME_UPGRADE_MAX_CHAOS_GROUPS) return NULL;
    struct _RTUpgradeChaosGroupEntry* Entry = &Table->Groups[Table->GroupCount++];
    memset(Entry, 0, sizeof(*Entry));
    Entry->GroupID = GroupID;
    return Entry;
}

static inline struct _RTUpgradeDivineGroupEntry* UpgradeFindOrCreateDivineGroup(
    struct _RTUpgradeDivineTable* Table,
    Int32 GroupID
) {
    for (Int32 i = 0; i < Table->GroupCount; i++) {
        if (Table->Groups[i].GroupID == GroupID) return &Table->Groups[i];
    }
    if (Table->GroupCount >= RUNTIME_UPGRADE_MAX_DIVINE_GROUPS) return NULL;
    struct _RTUpgradeDivineGroupEntry* Entry = &Table->Groups[Table->GroupCount++];
    memset(Entry, 0, sizeof(*Entry));
    Entry->GroupID = GroupID;
    return Entry;
}

static inline Bool UpgradeLoadEnchantArchive(
    Archive* Arch,
    struct _RTUpgradeEnchantTable* Out
) {
    if (!Arch || !Out) return false;
    memset(Out, 0, sizeof(*Out));

    Int32 Root = ArchiveNodeGetChildByPath(Arch, -1, "enchant");
    if (Root < 0) return false;

    Int32 LimitNode = ArchiveNodeGetChildByPath(Arch, Root, "enchant_limit");
    if (LimitNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, LimitNode, "limit_value");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Grade = 0, LimitLv = 0;
            if (ParseAttributeInt32(Arch, It->Index, "item_grade", &Grade) &&
                ParseAttributeInt32(Arch, It->Index, "limit_lv", &LimitLv) &&
                Grade >= 0 && Grade < RUNTIME_UPGRADE_MAX_ITEM_GRADE_LIMIT) {
                Out->LimitLevelByGrade[Grade] = LimitLv;
            }
        }
    }

    Int32 NeedsNode = ArchiveNodeGetChildByPath(Arch, Root, "enchant_coreneeds");
    if (NeedsNode < 0) return false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, NeedsNode, "coreneeds");
         It;
         It = ArchiveQueryNodeIteratorNext(Arch, It)) {
        Int32 Lv = -1;
        if (!ParseAttributeInt32(Arch, It->Index, "lv", &Lv)) continue;
        if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;

        struct _RTUpgradeEnchantLevelEntry* Entry = &Out->Levels[Lv];
        ParseAttributeInt32(Arch, It->Index, "perfect", &Entry->PerfectCoreNeed);
        ParseAttributeInt32(Arch, It->Index, "upgrade", &Entry->UpgradeCoreNeed);
        ParseAttributeInt32(Arch, It->Index, "enhanced", &Entry->EnhancedCoreNeed);
        ParseAttributeInt32(Arch, It->Index, "superior", &Entry->SuperiorCoreNeed);
        ParseAttributeInt32(Arch, It->Index, "enchant_point", &Entry->EnchantPoint);
        Entry->Valid = true;
    }

    Int32 ResultNode = ArchiveNodeGetChildByPath(Arch, Root, "enchant_result");
    if (ResultNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, ResultNode, "result");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "lv", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;
            Char Buf[64] = { 0 };
            if (ParseAttributeString(Arch, It->Index, "upgrade", Buf, sizeof(Buf)))
                Out->Levels[Lv].UpgradeResultMask = UpgradeParseOutcomeMask(Buf);
            memset(Buf, 0, sizeof(Buf));
            if (ParseAttributeString(Arch, It->Index, "enhanced", Buf, sizeof(Buf)))
                Out->Levels[Lv].EnhancedResultMask = UpgradeParseOutcomeMask(Buf);
            memset(Buf, 0, sizeof(Buf));
            if (ParseAttributeString(Arch, It->Index, "superior", Buf, sizeof(Buf)))
                Out->Levels[Lv].SuperiorResultMask = UpgradeParseOutcomeMask(Buf);
        }
    }

    Int32 BufferNode = ArchiveNodeGetChildByPath(Arch, Root, "enchant_buffer");
    if (BufferNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, BufferNode, "result");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "lv", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;
            ParseAttributeInt32(Arch, It->Index, "upgrade", &Out->Levels[Lv].UpgradeBufferNeed);
            ParseAttributeInt32(Arch, It->Index, "enhanced", &Out->Levels[Lv].EnhancedBufferNeed);
            ParseAttributeInt32(Arch, It->Index, "superior", &Out->Levels[Lv].SuperiorBufferNeed);
        }
    }

    Int32 RateNode = ArchiveNodeGetChildByPath(Arch, Root, "enchant_rate");
    if (RateNode < 0) return false;
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, RateNode, "result");
         It;
         It = ArchiveQueryNodeIteratorNext(Arch, It)) {
        Int32 Lv = -1;
        if (!ParseAttributeInt32(Arch, It->Index, "lv", &Lv)) continue;
        if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;
        ParseAttributeInt32(Arch, It->Index, "level1uprate", &Out->Levels[Lv].Level1UpRate);
        ParseAttributeInt32(Arch, It->Index, "level2uprate", &Out->Levels[Lv].Level2UpRate);
        ParseAttributeInt32(Arch, It->Index, "enhancedlevel1uprate", &Out->Levels[Lv].EnhancedLevel1UpRate);
        ParseAttributeInt32(Arch, It->Index, "enhancedlevel2uprate", &Out->Levels[Lv].EnhancedLevel2UpRate);
        ParseAttributeInt32(Arch, It->Index, "superiorlevel1uprate", &Out->Levels[Lv].SuperiorLevel1UpRate);
        ParseAttributeInt32(Arch, It->Index, "superiorlevel2uprate", &Out->Levels[Lv].SuperiorLevel2UpRate);
    }

    Int32 TokenNeedsNode = ArchiveNodeGetChildByPath(Arch, Root, "enchant_token_coreneeds");
    if (TokenNeedsNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, TokenNeedsNode, "coreneeds");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "lv", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;
            ParseAttributeInt32(Arch, It->Index, "upgrade", &Out->Levels[Lv].TokenUpgradeNeed);
            ParseAttributeInt32(Arch, It->Index, "enhanced", &Out->Levels[Lv].TokenEnhancedNeed);
            ParseAttributeInt32(Arch, It->Index, "superior", &Out->Levels[Lv].TokenSuperiorNeed);
            Out->Levels[Lv].TokenValid = true;
        }
    }

    Int32 TokenRateNode = ArchiveNodeGetChildByPath(Arch, Root, "enchant_token_rate");
    if (TokenRateNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, TokenRateNode, "result");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "lv", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;
            ParseAttributeInt32(Arch, It->Index, "level1uprate", &Out->Levels[Lv].TokenLevel1UpRate);
            ParseAttributeInt32(Arch, It->Index, "level2uprate", &Out->Levels[Lv].TokenLevel2UpRate);
            ParseAttributeInt32(Arch, It->Index, "enhancedlevel1uprate", &Out->Levels[Lv].TokenEnhancedLevel1UpRate);
            ParseAttributeInt32(Arch, It->Index, "enhancedlevel2uprate", &Out->Levels[Lv].TokenEnhancedLevel2UpRate);
            ParseAttributeInt32(Arch, It->Index, "superiorlevel1uprate", &Out->Levels[Lv].TokenSuperiorLevel1UpRate);
            ParseAttributeInt32(Arch, It->Index, "superiorlevel2uprate", &Out->Levels[Lv].TokenSuperiorLevel2UpRate);
        }
    }

    Out->Loaded = true;
    return true;
}

static inline Bool UpgradeLoadChaosArchive(
    Archive* Arch,
    struct _RTUpgradeChaosTable* Out
) {
    if (!Arch || !Out) return false;
    memset(Out, 0, sizeof(*Out));

    Int32 Root = ArchiveNodeGetChildByPath(Arch, -1, "cabal_chaos_upgrade");
    if (Root < 0) return false;

    Int32 ListNode = ArchiveNodeGetChildByPath(Arch, Root, "chaosupgrade_itemlist");
    if (ListNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, ListNode, "item");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            if (Out->ItemCount >= RUNTIME_UPGRADE_MAX_CHAOS_ITEMS) break;
            struct _RTUpgradeChaosItemEntry* Entry = &Out->Items[Out->ItemCount];
            if (!ParseAttributeInt32(Arch, It->Index, "index", &Entry->ItemID)) continue;
            ParseAttributeInt32(Arch, It->Index, "group", &Entry->GroupID);
            ParseAttributeInt32(Arch, It->Index, "color_type", &Entry->ColorType);
            ParseAttributeInt32(Arch, It->Index, "max_grade", &Entry->MaxGrade);
            ParseAttributeInt32(Arch, It->Index, "level_check", &Entry->LevelCheck);
            Out->ItemCount++;
        }
    }

    Int32 BufListNode = ArchiveNodeGetChildByPath(Arch, Root, "chaosupgrade_bufferItemList");
    if (BufListNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, BufListNode, "item");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            if (Out->BufferItemCount >= RUNTIME_UPGRADE_MAX_CHAOS_BUFFER_ITEMS) break;
            struct _RTUpgradeChaosBufferItemEntry* Entry = &Out->BufferItems[Out->BufferItemCount];
            Char GroupStr[64] = { 0 };
            if (!ParseAttributeInt32(Arch, It->Index, "index", &Entry->ItemID)) continue;
            ParseAttributeInt32(Arch, It->Index, "Buffer_kind", &Entry->BufferKind);
            ParseAttributeString(Arch, It->Index, "Chaos_group", GroupStr, sizeof(GroupStr));
            Entry->GroupMask = UpgradeParseChaosGroupMask(Entry->BufferKind, GroupStr);
            Out->BufferItemCount++;
        }
    }

    for (ArchiveIterator* GrpIt = ArchiveQueryNodeIteratorFirst(Arch, Root, "chaosneedscore");
         GrpIt;
         GrpIt = ArchiveQueryNodeIteratorNext(Arch, GrpIt)) {
        Int32 GroupID = 0;
        if (!ParseAttributeInt32(Arch, GrpIt->Index, "group", &GroupID)) continue;
        struct _RTUpgradeChaosGroupEntry* Group = UpgradeFindOrCreateChaosGroup(Out, GroupID);
        if (!Group) continue;

        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, GrpIt->Index, "core");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "level", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;
            Char ResBuf[64] = { 0 };
            ParseAttributeInt32(Arch, It->Index, "needs_core", &Group->Levels[Lv].NeedsCore);
            ParseAttributeInt32(Arch, It->Index, "needs_buffer", &Group->Levels[Lv].NeedsBuffer);
            if (ParseAttributeString(Arch, It->Index, "result", ResBuf, sizeof(ResBuf)))
                Group->Levels[Lv].ResultMask = UpgradeParseOutcomeMask(ResBuf);
            Group->Levels[Lv].Valid = true;
        }
    }

    for (ArchiveIterator* GrpIt = ArchiveQueryNodeIteratorFirst(Arch, Root, "chaosupgrade_rate");
         GrpIt;
         GrpIt = ArchiveQueryNodeIteratorNext(Arch, GrpIt)) {
        Int32 GroupID = 0;
        if (!ParseAttributeInt32(Arch, GrpIt->Index, "group", &GroupID)) continue;
        struct _RTUpgradeChaosGroupEntry* Group = UpgradeFindOrCreateChaosGroup(Out, GroupID);
        if (!Group) continue;

        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, GrpIt->Index, "chaositem");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "level", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) continue;
            ParseAttributeInt32(Arch, It->Index, "rate", &Group->Levels[Lv].Rate);
            ParseAttributeInt32(Arch, It->Index, "enchant_point", &Group->Levels[Lv].EnchantPoint);
        }
    }

    Out->Loaded = Out->ItemCount > 0 && Out->GroupCount > 0;
    return Out->Loaded;
}

static inline Bool UpgradeLoadDivineArchive(
    Archive* Arch,
    struct _RTUpgradeDivineTable* Out
) {
    if (!Arch || !Out) return false;
    memset(Out, 0, sizeof(*Out));

    Int32 Root = ArchiveNodeGetChildByPath(Arch, -1, "divine_upgrade");
    if (Root < 0) return false;

    Int32 MainNode = ArchiveNodeGetChildByPath(Arch, Root, "divine_upgrade_main");
    if (MainNode >= 0) {
        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, MainNode, "divine");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            if (Out->MapCount >= RUNTIME_UPGRADE_MAX_DIVINE_ITEMS) break;
            struct _RTUpgradeDivineMapEntry* Entry = &Out->Maps[Out->MapCount];
            Char TypeBuf[32] = { 0 };
            if (!ParseAttributeInt32(Arch, It->Index, "group", &Entry->GroupID)) continue;
            if (!ParseAttributeInt32(Arch, It->Index, "grade", &Entry->Grade)) continue;
            if (!ParseAttributeString(Arch, It->Index, "type", TypeBuf, sizeof(TypeBuf))) continue;
            Entry->ItemType = UpgradeParseDivineItemType(TypeBuf);
            if (Entry->ItemType >= 0) {
                Out->MapCount++;
            }
        }
    }

    for (ArchiveIterator* GrpIt = ArchiveQueryNodeIteratorFirst(Arch, Root, "divine_needs_core");
         GrpIt;
         GrpIt = ArchiveQueryNodeIteratorNext(Arch, GrpIt)) {
        Int32 GroupID = 0;
        if (!ParseAttributeInt32(Arch, GrpIt->Index, "group", &GroupID)) continue;
        struct _RTUpgradeDivineGroupEntry* Group = UpgradeFindOrCreateDivineGroup(Out, GroupID);
        if (!Group) continue;

        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, GrpIt->Index, "core");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "level", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_DIVINE_LEVEL_COUNT) continue;
            Char ResBuf[64] = { 0 };
            ParseAttributeInt32(Arch, It->Index, "needs_core", &Group->Levels[Lv].NeedsCore);
            ParseAttributeInt32(Arch, It->Index, "needs_buffer", &Group->Levels[Lv].NeedsBuffer);
            if (ParseAttributeString(Arch, It->Index, "result", ResBuf, sizeof(ResBuf)))
                Group->Levels[Lv].ResultMask = UpgradeParseOutcomeMask(ResBuf);
            Group->Levels[Lv].Valid = true;
        }
    }

    for (ArchiveIterator* GrpIt = ArchiveQueryNodeIteratorFirst(Arch, Root, "divine_upgrade_rate");
         GrpIt;
         GrpIt = ArchiveQueryNodeIteratorNext(Arch, GrpIt)) {
        Int32 GroupID = 0;
        if (!ParseAttributeInt32(Arch, GrpIt->Index, "group", &GroupID)) continue;
        struct _RTUpgradeDivineGroupEntry* Group = UpgradeFindOrCreateDivineGroup(Out, GroupID);
        if (!Group) continue;

        for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Arch, GrpIt->Index, "divine");
             It;
             It = ArchiveQueryNodeIteratorNext(Arch, It)) {
            Int32 Lv = -1;
            if (!ParseAttributeInt32(Arch, It->Index, "level", &Lv)) continue;
            if (Lv < 0 || Lv >= RUNTIME_UPGRADE_MAX_DIVINE_LEVEL_COUNT) continue;
            ParseAttributeInt32(Arch, It->Index, "rate", &Group->Levels[Lv].Rate);
        }
    }

    Out->Loaded = Out->MapCount > 0 && Out->GroupCount > 0;
    return Out->Loaded;
}

EXTERN_C_END
