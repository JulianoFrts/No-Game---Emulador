#include "WorldSvr/BattleMode.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Modos de Batalha (grupo 32). skill.enc: intensity 1/2/3 = BM1/BM2/BM3, uma por classe, cost sp="111". Receptor do S2C 221
 * (0x1409786F4): bit 0x10/0x20/0x40 do estilo estendido. Captura oficial 20261107-103531: BM1 (342) ligado 10:37:12 e
 * desligado pelo proprio cliente 10:38:18 (~66 s, nenhum 287 de SP); com a Aura em BM2 o 221 leva 0x28. Cada BM custa uma
 * barra (5000 de SP), como a Aura (informado pelo usuario). */
static unsigned refreshes, notifies;
static Int32 lastType = -1;
/* Ligar/desligar mantem o HP atual (RTCharacterRefreshEquipmentAttributes), sem ganhar nem perder o bonus de HP de uma vez */
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef r, RTCharacterRef c) { (void)r; (void)c; refreshes++; }
Void __wrap_RTCharacterNotifyData(RTRuntimeRef r, RTCharacterRef c, Int32 t) { (void)r; (void)c; notifies++; lastType = t; }

static struct _RTCharacterSkillData Bm1, Bm2, Bm3;
static void Value(struct _RTCharacterSkillData* s, Int32 force, Int32 a, Int32 b, Int32 type) {
    struct _RTSkillValueData* v = &s->Values[s->ValueCount++];
    v->ForceID = force; v->Value[0] = a; v->Value[1] = b; v->ValueType = type;
}
static Int32 SP(RTCharacterRef c) { return (Int32)c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]; }

static void TestEquippedCharmDuration(RTRuntimeRef Runtime) {
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Character);
    Runtime->ItemDataCount = 1;
    Runtime->ItemData[0] = (struct _RTItemData){ .ItemID = 33554720, .ItemType = RUNTIME_ITEM_TYPE_CHARM, .Grade = 1 };
    Character->ClientVersion = 681;
    Character->Info.Style.BattleRank = 20;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 10000;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 1;
    Character->EquipmentInfo.Count = 1;
    Character->EquipmentInfo.Slots[0].Item.ID = 33554720 | RUNTIME_ITEM_MASK_ACCOUNT_BINDING;
    Character->EquipmentInfo.Slots[0].ItemOptions = 12776369; // Ametista +7, receita EP42
    RTEquipmentApplyCombatAttributes(Runtime, Character);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_BATTLE_MODE_DURATION] == 10);
    assert(Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_AURA_MODE_DURATION] == 0);
    assert(BattleModeActivate(Runtime, Character, &Bm3, 1, 1000) == BATTLE_MODE_OK);
    Timestamp end = 1000 + BATTLE_MODE_DURATION_MS + 10000;
    assert(RTBuffListFind(&Character->BuffList, Bm3.SkillID)->ExpireTimestamp == end);
    assert(!BattleModeExpire(Runtime, Character, end - 1).BattleSkill);
    assert(BattleModeExpire(Runtime, Character, end).BattleSkill == Bm3.SkillID);
    Runtime->ItemDataCount = 0;
    free(Character);
}

static void TestModeExpiration(RTRuntimeRef Runtime) {
    const Int32 battleSkills[] = { 340, 341, 475 };
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Character);
    Character->Info.Style.BattleRank = 20;
    for (Int32 battle = 0; battle < 3; battle++) {
        for (Int32 aura = AURA_MODE_FIRST_SKILL; aura <= AURA_MODE_LAST_SKILL; aura++) {
            struct _RTCharacterSkillData BM = { .SkillID = battleSkills[battle], .SkillGroup = 32 };
            struct _RTCharacterSkillData Aura = { .SkillID = aura, .SkillGroup = 31 };
            Value(&BM, 3, 10, 0, 1);
            Value(&Aura, 5, 10, 0, 1);
            for (Int32 auraFirst = 0; auraFirst <= 1; auraFirst++) {
                Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
                Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 25000;
                Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_BATTLE_MODE_DURATION] = 0;
                Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_AURA_MODE_DURATION] = 0;
                RTApplyForceEffect(Character->Attributes.Values, 70, 10);
                RTApplyForceEffect(Character->Attributes.Values, 60, 7000); // BForce de HP
                RTApplyForceEffect(Character->Attributes.Values, 138, 7);
                Character->IsAstralWeaponActive = true;
                if (auraFirst) assert(AuraModeActivate(Runtime, Character, &Aura, 1, 1000) == AURA_MODE_OK);
                assert(BattleModeActivate(Runtime, Character, &BM, 1, auraFirst ? 6000 : 1000) == BATTLE_MODE_OK);
                if (!auraFirst) assert(AuraModeActivate(Runtime, Character, &Aura, 1, 6000) == AURA_MODE_OK);

                Timestamp end = 91000;
                assert(AuraModeActiveExpire(Character) == end);
                assert(RTBuffListFind(&Character->BuffList, BM.SkillID)->ExpireTimestamp == end);
                assert(AuraModeActivate(Runtime, Character, &Aura, 1, 7000) == AURA_MODE_ALREADY_ACTIVE);
                assert(BattleModeActivate(Runtime, Character, &BM, 1, 7000) == BATTLE_MODE_ALREADY_ACTIVE);
                assert(AuraModeActiveExpire(Character) == end && SP(Character) == 15000);
                CharacterModeEnds state = BattleModeExpire(Runtime, Character, end - 1);
                assert(!state.AuraSkill && !state.BattleSkill);
                state = BattleModeExpire(Runtime, Character, end);
                assert(state.AuraSkill == aura && state.BattleSkill == BM.SkillID);
                assert(Character->BuffList.Count == 0 && Character->BattleModeTimestamp == 0);
                assert(Character->CombinedModeLimit == 0);
                assert(CharacterExtendedStyle(Character) == RUNTIME_CHARACTER_EXTENDED_STYLE_ASTRAL_WEAPON);
                assert(SP(Character) == 15000);
                state = BattleModeExpire(Runtime, Character, end + 1);
                assert(!state.AuraSkill && !state.BattleSkill);
            }
        }
    }
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_BATTLE_MODE_DURATION] = 0;
    struct _RTCharacterSkillData Aura = { .SkillID = 333, .SkillGroup = 31 };
    Value(&Aura, 5, 10, 0, 1);
    assert(AuraModeActivate(Runtime, Character, &Aura, 1, 500000) == AURA_MODE_OK);
    CharacterModeEnds ended = BattleModeExpire(Runtime, Character, AuraModeActiveExpire(Character));
    assert(ended.AuraSkill == 333 && !ended.BattleSkill && Character->BuffList.Count == 0);
    struct _RTCharacterSkillData BM = { .SkillID = 475, .SkillGroup = 32 };
    Value(&BM, 3, 10, 0, 1);
    assert(BattleModeActivate(Runtime, Character, &BM, 1, 700000) == BATTLE_MODE_OK);
    ended = BattleModeExpire(Runtime, Character, 700000 + BATTLE_MODE_DURATION_MS);
    assert(!ended.AuraSkill && ended.BattleSkill == 475 && Character->BuffList.Count == 0);
    assert(AuraModeActivate(Runtime, Character, &Aura, 1, 900000) == AURA_MODE_OK);
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    ended = BattleModeExpire(Runtime, Character, 900001);
    assert(ended.AuraSkill == 333 && !ended.BattleSkill && Character->BuffList.Count == 0);
    free(Character);
}

static void TestModeActivationLimits(RTRuntimeRef Runtime) {
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Character);
    struct _RTCharacterSkillData Aura = { .SkillID = 333, .SkillGroup = 31 };
    Value(&Aura, 5, 10, 0, 1);
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 20000;

    Character->Info.Style.BattleRank = 4;
    assert(BattleModeActivate(Runtime, Character, &Bm1, 1, 1000) == BATTLE_MODE_OK);
    assert(AuraModeActivate(Runtime, Character, &Aura, 1, 1001) == AURA_MODE_CLASS_RANK_TOO_LOW);
    assert(SP(Character) == 15000 && !AuraModeActiveSkill(Character));
    BattleModeCancelAll(Runtime, Character, 2000);

    Character->Info.Style.BattleRank = 5;
    assert(BattleModeActivate(Runtime, Character, &Bm2, 1, 2001) == BATTLE_MODE_CLASS_RANK_TOO_LOW);
    Character->Info.Style.BattleRank = 6;
    assert(BattleModeActivate(Runtime, Character, &Bm2, 1, 2002) == BATTLE_MODE_OK);
    BattleModeCancelAll(Runtime, Character, 2003);
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 15000;
    assert(AuraModeActivate(Runtime, Character, &Aura, 1, 3000) == AURA_MODE_OK);
    assert(BattleModeActivate(Runtime, Character, &Bm2, 1, 3001) == BATTLE_MODE_CLASS_RANK_TOO_LOW);
    assert(SP(Character) == 10000 && !BattleModeActiveSkill(Character));
    Character->Info.Style.BattleRank = 7;
    assert(BattleModeActivate(Runtime, Character, &Bm2, 1, 3002) == BATTLE_MODE_OK);
    assert(AuraModeActiveExpire(Character) == 93000);
    BattleModeCancelAll(Runtime, Character, 4000);

    Character->Info.Style.BattleRank = 13;
    assert(BattleModeActivate(Runtime, Character, &Bm3, 1, 100000) == BATTLE_MODE_CLASS_RANK_TOO_LOW);
    Character->Info.Style.BattleRank = 14;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 20000;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_BATTLE_MODE_DURATION] = 10;
    assert(BattleModeActivate(Runtime, Character, &Bm3, 1, 100000) == BATTLE_MODE_OK);
    struct _RTBuff* Battle = RTBuffListFind(&Character->BuffList, Bm3.SkillID);
    assert(Battle->ExpireTimestamp == 200000);
    assert(AuraModeActivate(Runtime, Character, &Aura, 1, 190000) == AURA_MODE_COMBINATION_ENDED);
    assert(SP(Character) == 15000 && Battle->ExpireTimestamp == 200000);
    assert(BattleModeExpire(Runtime, Character, 200000).BattleSkill == Bm3.SkillID);

    Character->Attributes.Values[RUNTIME_ATTRIBUTE_INCREASE_AURA_MODE_DURATION] = 10;
    assert(AuraModeActivate(Runtime, Character, &Aura, 1, 300000) == AURA_MODE_OK);
    assert(AuraModeActiveExpire(Character) == 400000);
    assert(BattleModeActivate(Runtime, Character, &Bm3, 1, 390000) == BATTLE_MODE_COMBINATION_ENDED);
    assert(SP(Character) == 10000 && AuraModeActiveExpire(Character) == 400000);
    assert(BattleModeExpire(Runtime, Character, 400000).AuraSkill == Aura.SkillID);
    free(Character);
}

static void TestBattleModeBookRequirements(RTRuntimeRef Runtime) {
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Character);
    Runtime->CharacterSkillDataCount = 1;
    Runtime->CharacterSkillData[0] = Bm3;
    Runtime->CharacterSkillData[0].SkillLevelCount = 1;
    Runtime->CharacterSkillData[0].SkillLevels[0] = (struct _RTSkillLevelData){
        .SkillID = Bm3.SkillID, .StartLevel = 1, .EndLevel = 1, .SkillRank = 10, .BattleStyles = {0, 1},
    };
    struct _RTItemData Book = { .ItemType = RUNTIME_ITEM_TYPE_SKILLBOOK, .Options = {Bm3.SkillID} };
    Character->InventoryInfo.Count = 1;
    Character->InventoryInfo.Slots[0].SlotIndex = 25;
    RTItemSlotRef Slot = &Character->InventoryInfo.Slots[0];
    UInt8 SkillSlot = 73;

    Character->Info.Style.BattleStyle = 2;
    Character->Info.Skill.Rank = 9;
    assert(!RTItemSkillBook(Runtime, Character, Slot, &Book, &SkillSlot));
    assert(Character->InventoryInfo.Count == 1 && !Character->SkillSlotInfo.Count);
    Character->Info.Skill.Rank = 10;
    Character->Info.Style.BattleStyle = 1;
    assert(!RTItemSkillBook(Runtime, Character, Slot, &Book, &SkillSlot));
    assert(Character->InventoryInfo.Count == 1 && !Character->SkillSlotInfo.Count);
    Character->Info.Style.BattleStyle = 2;
    assert(RTItemSkillBook(Runtime, Character, Slot, &Book, &SkillSlot));
    assert(!Character->InventoryInfo.Count && Character->SkillSlotInfo.Count == 1);
    assert(RTCharacterGetSkillSlotByIndex(Runtime, Character, SkillSlot)->ID == Bm3.SkillID);
    Runtime->CharacterSkillDataCount = 0;
    free(Character);
}

int main(void) {
    /* skill_value 342 (O Ilusionista): ataque (3) 30,170 / precisao (6) 1000,1000 */
    Bm1.SkillID = 342; Bm1.SkillGroup = 32; Value(&Bm1, 3, 30, 170, 1); Value(&Bm1, 6, 1000, 1000, 1);
    Bm2.SkillID = 343; Bm2.SkillGroup = 32; Value(&Bm2, 3, 150, 350, 1);
    Bm3.SkillID = 476; Bm3.SkillGroup = 32; Value(&Bm3, 3, 300, 3000, 1);
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef c = calloc(1, sizeof(*c));
    c->Info.Style.BattleRank = 20;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX] = 35000;

    /* 1. Nivel de cada skill (intensity do skill.enc) e bit do estilo estendido */
    assert(BattleModeLevel(340) == 1 && BattleModeLevel(342) == 1 && BattleModeLevel(512) == 1 && BattleModeLevel(663) == 1);
    assert(BattleModeLevel(341) == 2 && BattleModeLevel(343) == 2 && BattleModeLevel(513) == 2 && BattleModeLevel(664) == 2);
    assert(BattleModeLevel(171) == 3 && BattleModeLevel(475) == 3 && BattleModeLevel(480) == 3 && BattleModeLevel(519) == 3);
    assert(BattleModeLevel(668) == 3 && BattleModeLevel(333) == 0 && BattleModeLevel(402) == 0 && BattleModeLevel(354) == 0);
    assert(BattleModeExtendedStyleBit(1) == 0x10 && BattleModeExtendedStyleBit(2) == 0x20 && BattleModeExtendedStyleBit(3) == 0x40);

    /* 2. Ligar BM1 exige e desconta uma barra (5000) na hora, com o 287 de SP; buff com os bonus, estilo 0x10 */
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 4999;
    assert(BattleModeActivate(runtime, c, &Bm1, 10, 500) == BATTLE_MODE_NO_SP && BattleModeActiveSkill(c) == 0 && notifies == 0);
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 12000;
    assert(BattleModeActivate(runtime, c, &Bm1, 10, 1000) == BATTLE_MODE_OK);
    assert(SP(c) == 7000 && notifies == 1 && lastType == RUNTIME_CHARACTER_DATA_TYPE_SP && refreshes == 1);
    assert(c->Info.Resource.DiffSP == 7000);
    assert(BattleModeActiveSkill(c) == 342 && c->BattleModeTimestamp == 1000);
    struct _RTBuff* buff = RTBuffListFind(&c->BuffList, 342);
    /* O cliente trunca a divisão de SP antes de converter os ciclos em milissegundos. */
    assert(BATTLE_MODE_DURATION_MS == 90000);
    assert(buff && buff->ExpireTimestamp == 1000 + BATTLE_MODE_DURATION_MS);
    assert(buff->Effects[0].Code == 3 && buff->Effects[0].Value == 47 && buff->Effects[1].Value == 1100);
    assert(CharacterExtendedStyle(c) == 0x10);

    /* 3. O cliente desliga (fim do tempo ou clique): nada mais de SP nem 287, como no oficial */
    assert(BattleModeEnd(runtime, c, 67000, false) == true);
    assert(SP(c) == 7000 && notifies == 1 && BattleModeActiveSkill(c) == 0 && c->BattleModeTimestamp == 0);
    assert(CharacterExtendedStyle(c) == 0);
    assert(BattleModeEnd(runtime, c, 68000, false) == false);

    /* 4. Trocar de BM cobra so o novo; com Aura ativa o estilo soma 0x08 (0x28 da captura) */
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 20000;
    assert(BattleModeActivate(runtime, c, &Bm2, 1, 100000) == BATTLE_MODE_OK && SP(c) == 15000);
    struct _RTCharacterSkillData aura = { 0 }; aura.SkillID = 333; aura.SkillGroup = 31; Value(&aura, 5, 10, 0, 1);
    assert(AuraModeActivate(runtime, c, &aura, 1, 100000) == AURA_MODE_OK);
    assert(CharacterExtendedStyle(c) == 0x28);
    struct _RTBuff* auraBuff = RTBuffListFind(&c->BuffList, 333);
    Timestamp auraExpire = auraBuff->ExpireTimestamp;
    assert(BattleModeActivate(runtime, c, &Bm3, 1, 110000) == BATTLE_MODE_OK);
    assert(SP(c) == 5000 && !RTBuffListHas(&c->BuffList, 343) && BattleModeActiveSkill(c) == 476);
    assert(CharacterExtendedStyle(c) == 0x48);
    assert(RTBuffListFind(&c->BuffList, 333)->ExpireTimestamp == auraExpire);
    assert(RTBuffListFind(&c->BuffList, 476)->ExpireTimestamp == AuraModeActiveExpire(c));
    RTBuffListRemove(&c->BuffList, 333);

    /* 5. Fim pelo servidor (cliente nao pediu ate o limite de seguranca): nao cobra de novo, avisa com o 287 tipo 11 */
    unsigned before = notifies;
    RTBuffListRemove(&c->BuffList, 476);
    assert(BattleModeEnd(runtime, c, 110000 + BATTLE_MODE_DURATION_MS, true) == true);
    assert(SP(c) == 5000 && notifies == before + 1 && lastType == RUNTIME_CHARACTER_DATA_TYPE_SP_CONSUMED);

    /* 6. Aura e BM ligados: cancelar qualquer um encerra os dois (regra do usuario; o cliente manda os dois pedidos, Aura e
       depois BM, como no oficial 10:38:52), sem cobrar e sem 287 */
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 20000;
    struct _RTCharacterSkillData earth = { 0 }; earth.SkillID = 333; earth.SkillGroup = 31; Value(&earth, 5, 10, 0, 1);
    assert(AuraModeActivate(runtime, c, &earth, 1, 300000) == AURA_MODE_OK);
    assert(BattleModeActivate(runtime, c, &Bm2, 1, 301000) == BATTLE_MODE_OK && SP(c) == 10000);
    before = notifies;
    assert(BattleModeCancelAll(runtime, c, 302000) == true);
    assert(!AuraModeActiveSkill(c) && !BattleModeActiveSkill(c) && SP(c) == 10000 && notifies == before);
    assert(BattleModeCancelAll(runtime, c, 302100) == false && SP(c) == 10000);

    /* 7. Nivel da Aura/BM = Battle Rank - rank em que e aprendida (rank.enc mastery_levelup: Aura 2, BM1 3, BM2 5; BM3 13).
       Tooltips do Guerreiro Rank 20: O Invencivel Nv.17 (HP +1910), O Ceifador Nv.15 (HP +2400), Machado da Devastacao Nv.7
       (HP +2800), com os valores do skill.enc (codigo 60 = HP) pela formula (a * nivel + b) / 10 */
    RTCharacterRef w = calloc(1, sizeof(*w));
    w->Info.Style.BattleRank = 20;
    assert(ModeSkillLevel(w, 340) == 17 && ModeSkillLevel(w, 341) == 15 && ModeSkillLevel(w, 475) == 7 && ModeSkillLevel(w, 333) == 18);
    assert(ModeSkillLevel(w, 402) == 0);
    w->Info.Style.BattleRank = 3;
    assert(ModeSkillLevel(w, 340) == 1 && ModeSkillLevel(w, 475) == 1);
    struct _RTCharacterSkillData invincible = { 0 }; invincible.SkillID = 340; invincible.SkillGroup = 32;
    Value(&invincible, 3, 150, 1100, 1); Value(&invincible, 5, 350, 700, 1); Value(&invincible, 7, 100, 0, 1);
    Value(&invincible, 4, 150, 1100, 1); Value(&invincible, 60, 900, 3800, 1); Value(&invincible, 6, 450, 1900, 1);
    Value(&invincible, 101, 6, 12, 2); Value(&invincible, 102, 6, 12, 2); Value(&invincible, 103, 6, 12, 2);
    Value(&invincible, 37, 20, 140, 1);
    w->Info.Style.BattleRank = 20;
    w->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 35000;
    assert(BattleModeActivate(runtime, w, &invincible, 17, 1000) == BATTLE_MODE_OK);
    struct _RTBuff* inv = RTBuffListFind(&w->BuffList, 340);
    assert(inv->EffectCount == 10 && inv->Effects[0].Value == 365 && inv->Effects[4].Code == 60 && inv->Effects[4].Value == 1910);
    assert(inv->Effects[5].Value == 955 && inv->Effects[9].Code == 37 && inv->Effects[9].Value == 48);

    /* 8. Skill que nao e BM: recusa */
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 30000;
    assert(BattleModeActivate(runtime, c, &aura, 1, 900000) == BATTLE_MODE_NOT_BATTLE_MODE);

    TestModeExpiration(runtime);
    TestEquippedCharmDuration(runtime);
    TestModeActivationLimits(runtime);
    TestBattleModeBookRequirements(runtime);
    printf("PASS battle mode\n");
    return 0;
}
