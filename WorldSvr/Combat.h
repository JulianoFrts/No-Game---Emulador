#pragma once
#include "ClientProtocol.h"

/* Dano enviado ao cliente deve refletir somente o HP efetivamente removido,
 * incluindo bônus de asa e dano de um golpe em alvo já enfraquecido. */
static inline Int32 CombatDamageActuallyApplied(Int32 Damage, Int32 MobHPBefore) {
    if (Damage <= 0 || MobHPBefore <= 0) return 0;
    return MIN(Damage, MobHPBefore);
}

static inline Bool CombatMobKilledByAppliedDamage(Int32 MobHPBefore, Int32 AppliedDamage) {
    return MobHPBefore > 0 && AppliedDamage >= MobHPBefore;
}

/* C2S174 from the EP42 client (681) has three bytes between PositionTarget and the target list.
 * Observed request: length 45 for one target; read 3 bytes later the target is 87 00 03 02 =
 * mob 135, world 3 (the character's world), entity type mob. Returns NULL when the request is
 * shorter than its target list. */
static inline C2S_DATA_SKILL_TO_MOB_TARGET *Ep42SkillToMobTargets(C2S_DATA_SKILL_TO_MOB *Packet,
                                                                 UInt32 ClientVersion) {
    _Static_assert(sizeof(C2S_DATA_SKILL_TO_MOB)==35,"C2S174 prefix");
    _Static_assert(sizeof(C2S_DATA_SKILL_TO_MOB_TARGET)==7,"C2S174 target");
    UInt32 Offset=ClientVersion==681 ? 3U : 0U;
    UInt32 Required=35U+Offset+7U*Packet->TargetCount;
    if (Packet->Signature.Length<Required) return NULL;
    return (C2S_DATA_SKILL_TO_MOB_TARGET *)((UInt8 *)Packet->Data+Offset);
}

/* Skill group 1 receiver 0x140979a70: count +0x66, targets +0x67,
 * target stride 0x27. See ep42-combat-skill-174-parser.asm. */
static inline UInt32 Ep42TranslateSkillToMob(const S2C_DATA_SKILL_TO_MOB *Source,
                                            UInt32 Length, UInt8 *Destination,
                                            UInt32 Capacity) {
    _Static_assert(sizeof(S2C_DATA_SKILL_TO_MOB)==98,"legacy skill prefix");
    _Static_assert(sizeof(S2C_DATA_SKILL_TO_MOB_TARGET)==39,"skill target stride");
    if (Length<98 || Source->Command!=174 || Source->Signature.Length!=Length ||
        (Length-98U)%39U) return 0;
    /* OnSkillToMob appends a MISS record for a target it cannot find without counting it.
     * The EP35 receiver ignores the extra records; EP42 gets every record that was built. */
    UInt32 RecordCount=(Length-98U)/39U;
    if (RecordCount<Source->TargetCount || RecordCount>255U) return 0;
    UInt32 ResultLength=103U+39U*RecordCount;
    if (Capacity<ResultLength) return 0;
    memset(Destination,0,ResultLength);
    memcpy(Destination,Source,60);
    ((PacketRef)Destination)->Length=(UInt16)ResultLength;
    memcpy(Destination+60,Source->Unknown2,8);
    /* BM3: ids das sinergias soltas pelo Fatal em +72/+76/+80 (receptor 0x140979A70 -> sub_1404BB560: mensagem azul e
     * atributos no cliente). Oficial 20261107-103531, Fatal 488: 6, 6, 0. +68 fica zerado como no oficial. */
    memcpy(Destination+72,Source->Bm3Synergy,8);
    memcpy(Destination+80,&Source->Bm3SynergyThird,4);
    memcpy(Destination+84,&Source->Unknown4,4);
    /* +0x58..+0x64 is one packed {UInt8, UInt64 HP, UInt32} block that the receiver copies
     * whole (0x140979da5), the same block as +17..+29 of the official S2C220 (HP at +18).
     * The legacy order is kept; writing the HP at +88 made the bar over the name read HP>>8. */
    Destination[88]=Source->Unknown5;
    memcpy(Destination+89,&Source->CharacterMaxHP,8);
    memcpy(Destination+97,&Source->Unknown6,4);
    Destination[102]=(UInt8)RecordCount;
    memcpy(Destination+103,Source->Data,39U*RecordCount);
    return ResultLength;
}

/* EP42 S2C 938 carries the smob.enc attack ID. The 21 observed frames
 * (2026-11-08 and 2026-11-17) have a 49-byte header, a 46-byte target,
 * and one additional zeroed target record beyond TargetCount. */
static inline UInt32 Ep42EncodeMobPatternAttack(const S2C_DATA_NFY_MOB_ATTACK_AOE* Source,
    UInt32 AttackID, Int32 X, Int32 Y, UInt8* Destination, UInt32 Capacity) {
    _Static_assert(sizeof(S2C_DATA_NFY_MOB_PATTERN_ATTACK) == 49, "EP42 pattern attack header");
    _Static_assert(sizeof(S2C_DATA_MOB_PATTERN_ATTACK_TARGET) == 46, "EP42 pattern attack target");
    UInt32 Count = Source->TargetCount;
    if (Source->Command != S2C_NFY_MOB_ATTACK_AOE || !AttackID || !Count ||
        Count > RUNTIME_MOB_MAX_ATTACK_RESULT_COUNT ||
        Source->Signature.Length != sizeof(*Source) + Count * sizeof(*Source->Data)) return 0;
    UInt32 Length = sizeof(S2C_DATA_NFY_MOB_PATTERN_ATTACK) + (Count + 1) * sizeof(S2C_DATA_MOB_PATTERN_ATTACK_TARGET);
    if (Capacity < Length) return 0;

    memset(Destination, 0, Length);
    S2C_DATA_NFY_MOB_PATTERN_ATTACK* Packet = (Void*)Destination;
    Packet->Signature = Source->Signature;
    Packet->Signature.Length = (UInt16)Length;
    Packet->Command = S2C_NFY_MOB_PATTERN_ATTACK;
    Packet->Entity = Source->Entity;
    Packet->AttackID = AttackID;
    Packet->X = X;
    Packet->Y = Y;
    Packet->MobHP = Source->MobHP;
    Packet->Reserved1 = 1; // Observed with all captured hits and misses.
    Packet->TargetCount = (UInt16)Count;
    for (UInt32 Index = 0; Index < Count; Index++) {
        const S2C_DATA_MOB_ATTACK_TARGET* Hit = &Source->Data[Index];
        S2C_DATA_MOB_PATTERN_ATTACK_TARGET* Target = &Packet->Data[Index];
        Target->EntityType = RUNTIME_ENTITY_TYPE_CHARACTER;
        Target->CharacterIndex = Hit->CharacterIndex;
        Target->IsDead = Hit->IsDead;
        Target->Result = Hit->Result;
        Target->AppliedDamage = Hit->AppliedDamage;
        Target->TargetHP = Hit->TargetHP;
    }
    return Length;
}
