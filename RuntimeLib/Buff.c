#include "Buff.h"
#include "BattleSystem.h"
#include "Mob.h"
#include <string.h>

/* Two-hand weapons list the same effects under their own codes (the 2H option table mirrors the 1H one) */
Int32 RTCanonicalForceCode(Int32 Code) {
    switch (Code) {
    case 23: return 3;   case 24: return 4;   case 26: return 6;   case 28: return 8;   case 29: return 9;
    case 31: return 30;  case 33: return 32;  case 11: return 10;  case 40: return 39;  case 42: return 41;
    case 44: return 43;  case 50: return 49;  case 52: return 51;  case 115: return 113; case 116: return 114;
    default: return Code;
    }
}

Void RTApplyForceEffect(Int32* V, Int32 Code, Int64 Value) {
    Int32 Amount = (Int32)MAX(INT32_MIN, MIN(INT32_MAX, Value));
    /* In the EP42 character window "Precisão" is the attack rate (effect 6), "Evasão" the defense rate (7) and "Acerto" the
     * accuracy (79); the numbers of a real character confirm 79 as accuracy exactly. */
    switch (RTCanonicalForceCode(Code)) {
    case 3: V[RUNTIME_ATTRIBUTE_ATTACK] += Amount; break;
    case 4: V[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] += Amount; break;
    case 5: V[RUNTIME_ATTRIBUTE_DEFENSE] += Amount; break;
    case 6: V[RUNTIME_ATTRIBUTE_ATTACK_RATE] += Amount; break;
    case 7: V[RUNTIME_ATTRIBUTE_DEFENSE_RATE] += Amount; break;
    case 8: V[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] += Amount; break;
    case 9: V[RUNTIME_ATTRIBUTE_CRITICAL_RATE] += Amount; break;
    case 10: V[RUNTIME_ATTRIBUTE_MIN_DAMAGE] += Amount; break;
    case 25: V[RUNTIME_ATTRIBUTE_CRITICAL_RATE_MAX] += Amount; break;
    case 30: V[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP] += Amount; break;
    case 32: V[RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP] += Amount; break;
    case 39: V[RUNTIME_ATTRIBUTE_ADD_DAMAGE] += Amount; break;
    case 72: V[RUNTIME_ATTRIBUTE_IGNORE_ACCURACY] += Amount; break;
    case 74: V[RUNTIME_ATTRIBUTE_IGNORE_PENETRATION] += Amount; break;
    case 78: V[RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION] += Amount; break;
    case 79: V[RUNTIME_ATTRIBUTE_ACCURACY] += Amount; break;
    /* BM/Aura/Sinergia: Recuperar HP (por 2 s), resistencias a Queda/Investida/Atordoamento e os bonus PVE (tooltips) */
    case 37: V[RUNTIME_ATTRIBUTE_AUTO_HEAL_HP] += Amount; break;
    case 101: V[RUNTIME_ATTRIBUTE_RESIST_DOWN] += Amount; break;
    case 102: V[RUNTIME_ATTRIBUTE_RESIST_KNOCK_BACK] += Amount; break;
    case 103: V[RUNTIME_ATTRIBUTE_RESIST_STUN] += Amount; break;
    /* Cliente EP42 (overloadmastery_msg/meritsystem_msg): 125 = Ign Res Taxa Critica (maestria Overlord 8), 150 = Resistencia a
     * Tecnica Amp (Overlord 26), 229 = Resistencia ao Dano Critico (Overlord 20); 36/71/73/75/81 = Evasao, Ignorar Evasao,
     * Ignorar Reducao de Dano, Desfazer Ign. Evasao e Desfazer Ign. Reducao de Dano (Merito Ouro 16, 3, 35, 22, 54) */
    case 125: V[RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_RATE] += Amount; break;
    case 150: V[RUNTIME_ATTRIBUTE_RESIST_SKILL_AMP] += Amount; break;
    case 227: V[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_RATE] += Amount; break;
    case 229: V[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_DAMAGE] += Amount; break;
    case 36: V[RUNTIME_ATTRIBUTE_EVASION] += Amount; break;
    case 71: V[RUNTIME_ATTRIBUTE_IGNORE_EVASION] += Amount; break;
    case 73: V[RUNTIME_ATTRIBUTE_IGNORE_DAMAGE_REDUCTION] += Amount; break;
    case 75: V[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_EVASION] += Amount; break;
    case 81: V[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_DAMAGE_REDUCTION] += Amount; break;
    /* Treino da Asa (ForceWing.enc Training_Ability; nomes conferidos na janela "Efeito de Treinamento"): resistencias e ignorar
     * resistencias de controle, e os bonus PVE so contra monstros (RTBattlePveAttacker/RTBattlePveDefender). Os PVP (182, 184,
     * 186, 188-190, 192, 194-196, 198, 200, 202, 204, 206, 208, 210, 212, 214, 216) ainda nao tem combate PvP para entrar e
     * 226 nao tem efeito aqui. */
    /* Buffs de skill/pocao (skill.enc skill_value, nomes do breaklee Force.h conferidos nos tooltips): roubo/limite de HP e MP, regeneracao de
     * MP, dano final, resistencias e ignorar resistencias, dano de ataque normal e ataque PVE */
    case 12: V[RUNTIME_ATTRIBUTE_ABSORB_LIMIT_HP] += Amount; break;
    case 13: V[RUNTIME_ATTRIBUTE_ABSORB_LIMIT_MP] += Amount; break;
    case 34: V[RUNTIME_ATTRIBUTE_ABSORB_RATE_HP] += Amount; break;
    case 35: V[RUNTIME_ATTRIBUTE_ABSORB_RATE_MP] += Amount; break;
    case 38: V[RUNTIME_ATTRIBUTE_AUTO_HEAL_MP] += Amount; break;
    /* Client 0x1406D9FA0: 172 -> word 2229, 173 -> word 2232. */
    case 172: V[RUNTIME_ATTRIBUTE_PVP_SKILL_AMP] += Amount; break;
    case 173: V[RUNTIME_ATTRIBUTE_PVP_CRITICAL_DAMAGE] += Amount; break;
    case 56: V[RUNTIME_ATTRIBUTE_FINAL_DAMAGE_INCREASED] += Amount; break;
    case 57: V[RUNTIME_ATTRIBUTE_FINAL_DAMAGE_DECREASED] += Amount; break;
    case 112: V[RUNTIME_ATTRIBUTE_RESIST_SKILL_AMP] += Amount; break;
    case 127: V[RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_DAMAGE] += Amount; break;
    case 128: V[RUNTIME_ATTRIBUTE_IGNORE_RESIST_SKILL_AMP] += Amount; break;
    case 132: V[RUNTIME_ATTRIBUTE_NORMAL_ATTACK_DAMAGE_UP] += Amount; break;
    // EP42 forcecore_option.enc, CHARM option 1 (Minesta), in seconds.
    case 70: V[RUNTIME_ATTRIBUTE_INCREASE_BATTLE_MODE_DURATION] += Amount; break;
    case 138: V[RUNTIME_ATTRIBUTE_INCREASE_AURA_MODE_DURATION] += Amount; break;
    case 139: V[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_PENETRATION] += Amount; break;
    case 177: V[RUNTIME_ATTRIBUTE_PVE_ATTACK] += Amount; break;
    case 179: V[RUNTIME_ATTRIBUTE_PVE_ATTACK] += Amount; break;
    case 99: V[RUNTIME_ATTRIBUTE_RESIST_UNMOVABLE] += Amount; break;
    case 129: V[RUNTIME_ATTRIBUTE_IGNORE_RESIST_DOWN] += Amount; break;
    case 130: V[RUNTIME_ATTRIBUTE_IGNORE_RESIST_KNOCK_BACK] += Amount; break;
    case 131: V[RUNTIME_ATTRIBUTE_IGNORE_RESIST_STUN] += Amount; break;
    case 153: V[RUNTIME_ATTRIBUTE_PVE_SKILL_AMP] += Amount; break;
    case 157: V[RUNTIME_ATTRIBUTE_PVE_IGNORE_PENETRATION] += Amount; break;
    case 158: V[RUNTIME_ATTRIBUTE_PVE_CRITICAL_DAMAGE] += Amount; break;
    case 163: V[RUNTIME_ATTRIBUTE_PVE_PENETRATION] += Amount; break;
    case 181: V[RUNTIME_ATTRIBUTE_PVE_ATTACK] += Amount; break;
    case 199: V[RUNTIME_ATTRIBUTE_PVE_NORMAL_ATTACK_DAMAGE_UP] += Amount; break;
    case 203: V[RUNTIME_ATTRIBUTE_PVE_ADD_DAMAGE] += Amount; break;
    /* 180-217: nomes do cliente EP42 (msg.enc word = codigo + 2091). 205 e "PVE Canc. Ig. Red Dano" (defensor); o
       "PVE Ignorar Reducao de Dano" (atacante) e o 217 */
    case 180: V[RUNTIME_ATTRIBUTE_PVE_PHYSICAL_ATTACK] += Amount; break;
    case 183: V[RUNTIME_ATTRIBUTE_PVE_ATTACK_RATE] += Amount; break;
    case 185: V[RUNTIME_ATTRIBUTE_PVE_CRITICAL_RATE] += Amount; break;
    case 187: V[RUNTIME_ATTRIBUTE_PVE_ACCURACY] += Amount; break;
    case 193: V[RUNTIME_ATTRIBUTE_PVE_BLOCK] += Amount; break;
    case 197: V[RUNTIME_ATTRIBUTE_PVE_FINAL_DAMAGE_DECREASED] += Amount; break;
    case 201: V[RUNTIME_ATTRIBUTE_PVE_FINAL_DAMAGE_INCREASED] += Amount; break;
    case 205: V[RUNTIME_ATTRIBUTE_PVE_CANCEL_IGNORE_DAMAGE_REDUCTION] += Amount; break;
    case 207: V[RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_CRITICAL_DAMAGE] += Amount; break;
    case 209: V[RUNTIME_ATTRIBUTE_PVE_CANCEL_IGNORE_PENETRATION] += Amount; break;
    case 211: V[RUNTIME_ATTRIBUTE_PVE_IGNORE_ACCURACY] += Amount; break;
    case 213: V[RUNTIME_ATTRIBUTE_PVE_IGNORE_BLOCK] += Amount; break;
    case 215: V[RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_SKILL_AMP] += Amount; break;
    case 217: V[RUNTIME_ATTRIBUTE_PVE_IGNORE_DAMAGE_REDUCTION] += Amount; break;
    case 219: V[RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_CRITICAL_RATE] += Amount; break;
    case 228: V[RUNTIME_ATTRIBUTE_PVE_RESIST_CRITICAL_RATE] += Amount; break;
    case 230: V[RUNTIME_ATTRIBUTE_PVE_RESIST_CRITICAL_DAMAGE] += Amount; break;
    case 234: V[RUNTIME_ATTRIBUTE_ELITE_ADD_DAMAGE] += Amount; break;
    case 235: V[RUNTIME_ATTRIBUTE_BOSS_ADD_DAMAGE] += Amount; break;
    /* Runas, buffs, itens e colecao: ServerMonsterExpBonus (WorldSvr/PartyExp.h) soma os dois ao EXP de monstro */
    case 106: V[RUNTIME_ATTRIBUTE_PARTY_EXP_PERCENT] += Amount; break;
    case 107: V[RUNTIME_ATTRIBUTE_EXP_PERCENT] += Amount; break;
    case 155: V[RUNTIME_ATTRIBUTE_PVE_DEFENSE] += Amount; break;
    case 156: V[RUNTIME_ATTRIBUTE_PVE_DAMAGE_REDUCTION] += Amount; break;
    case 191: V[RUNTIME_ATTRIBUTE_PVE_EVASION] += Amount; break;
    case 80: V[RUNTIME_ATTRIBUTE_PENETRATION] += Amount; break;
    case 97: V[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_RATE] += Amount; break;
    case 98: V[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_DAMAGE] += Amount; break;
    case 113: V[RUNTIME_ATTRIBUTE_ATTACK] += Amount; V[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] += Amount; break;
    case 114: V[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP] += Amount; V[RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP] += Amount; break;
    default: break; /* HP/MP are handled by the resource bonus, other effects are not modelled yet */
    }
}

Int32 RTBuffCalculateDuration(RTCharacterSkillDataRef Skill, Int32 SkillLevel) {
    for (Int32 Index = 0; Index < Skill->ValueCount; Index++) {
        const struct _RTSkillValueData* Value = &Skill->Values[Index];
        Int64 Duration = (Int64)Value->Duration[0] * SkillLevel + Value->Duration[1];
        if (Duration > 0) return (Int32)MIN(Duration, (Int64)RUNTIME_BUFF_MAX_DURATION_MS);
    }
    return RUNTIME_BUFF_DEFAULT_DURATION_MS;
}

struct _RTBuff* RTBuffListFind(RTBuffListRef List, Int32 SkillID) {
    for (Int32 Index = 0; Index < List->Count; Index++) if (List->Buffs[Index].SkillID == SkillID) return &List->Buffs[Index];
    return NULL;
}

Bool RTBuffListHas(RTBuffListRef List, Int32 SkillID) {
    for (Int32 Index = 0; Index < List->Count; Index++) if (List->Buffs[Index].SkillID == SkillID) return true;
    return false;
}

static Bool BuffListAdd(RTBuffListRef List, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now, Bool AllowEmpty);

Bool RTBuffListAdd(RTBuffListRef List, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now) {
    return BuffListAdd(List, Skill, SkillLevel, Now, false);
}

Bool RTBuffListAddTimed(RTBuffListRef List, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now) {
    return BuffListAdd(List, Skill, SkillLevel, Now, true);
}

static Bool BuffListAdd(RTBuffListRef List, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now, Bool AllowEmpty) {
    if (Skill->ValueCount < 1 && !AllowEmpty) return false;

    Int32 Slot = -1;
    for (Int32 Index = 0; Index < List->Count; Index++) {
        if (List->Buffs[Index].SkillID == Skill->SkillID) { Slot = Index; break; }
    }
    if (Slot < 0) {
        if (List->Count >= RUNTIME_BUFF_MAX_COUNT) return false;
        Slot = List->Count;
        List->Count += 1;
    }

    struct _RTBuff* Buff = &List->Buffs[Slot];
    memset(Buff, 0, sizeof(*Buff));
    Buff->SkillID = Skill->SkillID;
    Buff->SkillLevel = SkillLevel;
    Buff->SkillGroup = Skill->SkillGroup;
    Buff->ExpireTimestamp = Now + RTBuffCalculateDuration(Skill, SkillLevel);
    for (Int32 Index = 0; Index < Skill->ValueCount && Buff->EffectCount < RUNTIME_SKILL_MAX_VALUE_COUNT; Index++) {
        const struct _RTSkillValueData* Value = &Skill->Values[Index];
        // The same slope formula as the skill power: (a * level + b) / 10
        Int64 Amount = ((Int64)Value->Value[0] * SkillLevel + Value->Value[1]) / 10;
        Buff->Effects[Buff->EffectCount].Code = Value->ForceID;
        Buff->Effects[Buff->EffectCount].Value = (Int32)MAX(INT32_MIN, MIN(INT32_MAX, Amount));
        Buff->Effects[Buff->EffectCount].ValueType = Value->ValueType;
        Buff->EffectCount += 1;
    }
    return true;
}

/* Ataque de Asa (skill 589, grupo 33): 133 = Dano de Asa em % ((150 * nivel - 50) / 10: Nv1 10%), 134 = ativacoes (1). Enquanto houver
   ativacao, o golpe soma esse % do dano ("Asas Arcanas atacam juntos"). Consume tira uma ativacao; sem nenhuma o buff sai e o SkillID
   vai para OutEndedSkillID (o chamador avisa o cliente com o 289). */
Int32 RTBuffListWingDamage(RTBuffListRef List, Bool Consume, Int32* OutEndedSkillID) {
    if (OutEndedSkillID) *OutEndedSkillID = 0;
    for (Int32 Index = 0; Index < List->Count; Index++) {
        struct _RTBuff* Buff = &List->Buffs[Index];
        Int32 Percent = 0, Charges = -1;
        for (Int32 Effect = 0; Effect < Buff->EffectCount; Effect++) {
            if (Buff->Effects[Effect].Code == 133) Percent = Buff->Effects[Effect].Value;
            if (Buff->Effects[Effect].Code == 134) Charges = Effect;
        }
        if (Charges < 0 || Percent <= 0 || Buff->Effects[Charges].Value <= 0) continue;
        if (Consume) {
            Buff->Effects[Charges].Value -= 1;
            if (Buff->Effects[Charges].Value <= 0) {
                if (OutEndedSkillID) *OutEndedSkillID = Buff->SkillID;
                RTBuffListRemove(List, Buff->SkillID);
            }
        }
        return Percent;
    }
    return 0;
}

Bool RTBuffListRemove(RTBuffListRef List, Int32 SkillID) {
    for (Int32 Index = 0; Index < List->Count; Index++) {
        if (List->Buffs[Index].SkillID != SkillID) continue;
        List->Count -= 1;
        if (Index < List->Count) memmove(&List->Buffs[Index], &List->Buffs[Index + 1], sizeof(struct _RTBuff) * (List->Count - Index));
        return true;
    }
    return false;
}

Bool RTBuffListExpire(RTBuffListRef List, Timestamp Now) {
    Bool Changed = false;
    for (Int32 Index = List->Count - 1; Index >= 0; Index--) {
        if (List->Buffs[Index].ExpireTimestamp > Now) continue;
        List->Count -= 1;
        if (Index < List->Count) memmove(&List->Buffs[Index], &List->Buffs[Index + 1], sizeof(struct _RTBuff) * (List->Count - Index));
        Changed = true;
    }
    return Changed;
}

Void RTBuffListClear(RTBuffListRef List) {
    List->Count = 0;
}

#define RUNTIME_MOB_DEBUFF_POOL_SIZE 512

struct _RTMobDebuffEntry {
    Bool InUse;
    RTMobRef Mob;
    UInt32 MobSerial;
    Int32 BaseValues[RUNTIME_ATTRIBUTE_COUNT];
    struct _RTBuffList List;
};

static struct _RTMobDebuffEntry kMobDebuffs[RUNTIME_MOB_DEBUFF_POOL_SIZE];

/* Restores the attributes from before the debuffs but keeps the current HP/MP: the monster used to heal back to the HP it
   had when the first debuff landed every time one ended */
static Void MobDebuffRestoreBase(struct _RTMobDebuffEntry* Entry) {
    Int64 HP = Entry->Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    Int64 MP = Entry->Mob->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    memcpy(Entry->Mob->Attributes.Values, Entry->BaseValues, sizeof(Entry->BaseValues));
    Entry->Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = HP;
    Entry->Mob->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = MP;
}

static Void MobDebuffRefresh(struct _RTMobDebuffEntry* Entry) {
    MobDebuffRestoreBase(Entry);
    RTBuffListApply(&Entry->List, Entry->Mob->Attributes.Values);
}

static Void MobDebuffRelease(struct _RTMobDebuffEntry* Entry) {
    // The monster may have been reused for another spawn: only restore when it is still the same one
    if (Entry->Mob->ID.Serial == Entry->MobSerial) MobDebuffRestoreBase(Entry);
    Entry->InUse = false;
}

Bool RTMobDebuffApply(RTMobRef Mob, RTCharacterSkillDataRef Skill, Int32 SkillLevel, Timestamp Now) {
    struct _RTMobDebuffEntry* Entry = NULL;
    struct _RTMobDebuffEntry* Free = NULL;
    for (Int32 Index = 0; Index < RUNTIME_MOB_DEBUFF_POOL_SIZE; Index++) {
        if (!kMobDebuffs[Index].InUse) { if (!Free) Free = &kMobDebuffs[Index]; continue; }
        if (kMobDebuffs[Index].Mob == Mob && kMobDebuffs[Index].MobSerial == Mob->ID.Serial) { Entry = &kMobDebuffs[Index]; break; }
    }

    if (!Entry) {
        if (!Free) return false;
        Entry = Free;
        memset(Entry, 0, sizeof(*Entry));
        Entry->InUse = true;
        Entry->Mob = Mob;
        Entry->MobSerial = Mob->ID.Serial;
        memcpy(Entry->BaseValues, Mob->Attributes.Values, sizeof(Entry->BaseValues));
    }

    if (!RTBuffListAdd(&Entry->List, Skill, SkillLevel, Now)) {
        if (Entry->List.Count < 1) Entry->InUse = false;
        return false;
    }
    MobDebuffRefresh(Entry);
    return true;
}

Void RTMobDebuffUpdate(Timestamp Now) {
    for (Int32 Index = 0; Index < RUNTIME_MOB_DEBUFF_POOL_SIZE; Index++) {
        struct _RTMobDebuffEntry* Entry = &kMobDebuffs[Index];
        if (!Entry->InUse) continue;
        if (Entry->Mob->IsDead || Entry->Mob->ID.Serial != Entry->MobSerial) { MobDebuffRelease(Entry); continue; }
        if (RTBuffListExpire(&Entry->List, Now)) {
            if (Entry->List.Count < 1) MobDebuffRelease(Entry);
            else MobDebuffRefresh(Entry);
        }
    }
}

Void RTBuffListApply(RTBuffListRef List, Int32* AttributeValues) {
    /* value_type 4 is a multiplier of the attribute (the tooltip reads "Max. Defense x25%" for -75): the flat
       effects go first, then each attribute gets the sum of its percentages once (several buffs add up). */
    Int64 Percent[RUNTIME_ATTRIBUTE_COUNT] = { 0 };
    Bool HasPercent = false;
    for (Int32 Index = 0; Index < List->Count; Index++) {
        const struct _RTBuff* Buff = &List->Buffs[Index];
        for (Int32 Effect = 0; Effect < Buff->EffectCount; Effect++) {
            Int32 ValueType = Buff->Effects[Effect].ValueType;
            if (ValueType == 3) continue;
            if (ValueType == 4) {
                /* Probe which attributes the code touches: one unit on a zeroed copy */
                Int32 Probe[RUNTIME_ATTRIBUTE_COUNT] = { 0 };
                RTApplyForceEffect(Probe, Buff->Effects[Effect].Code, 1);
                for (Int32 Attribute = 0; Attribute < RUNTIME_ATTRIBUTE_COUNT; Attribute++) {
                    if (Probe[Attribute] == 1) { Percent[Attribute] += Buff->Effects[Effect].Value; HasPercent = true; }
                }
                continue;
            }
            /* Flat maximum HP (codes 1/60) and MP (code 2) of a buff: the client adds them to the bar maximum (the GM blessing
               shows 13005 -> 14005 for code 1 = 1000). RTApplyForceEffect leaves them out because equipment counts its own. */
            Int32 Code = RTCanonicalForceCode(Buff->Effects[Effect].Code);
            if (Code == 1 || Code == 60) { AttributeValues[RUNTIME_ATTRIBUTE_HP_MAX] += Buff->Effects[Effect].Value; continue; }
            if (Code == 2) { AttributeValues[RUNTIME_ATTRIBUTE_MP_MAX] += Buff->Effects[Effect].Value; continue; }
            RTApplyForceEffect(AttributeValues, Buff->Effects[Effect].Code, Buff->Effects[Effect].Value);
        }
    }
    if (!HasPercent) return;
    for (Int32 Attribute = 0; Attribute < RUNTIME_ATTRIBUTE_COUNT; Attribute++) {
        if (!Percent[Attribute]) continue;
        Int64 Factor = MAX((Int64)0, 100 + Percent[Attribute]);
        AttributeValues[Attribute] = (Int32)MAX((Int64)INT32_MIN, MIN((Int64)INT32_MAX, (Int64)AttributeValues[Attribute] * Factor / 100));
    }
}
