#include "NationWar.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "CharacterTimers.h"
#include "Combat.h"
#include "ComboMode.h"
#include "Notification.h"
#include "CoreLib/Util.h"
#include <stddef.h>
#include <string.h>

/* Combate entre personagens no campo da Tierra Gloriosa: jogador contra bot, bot contra jogador e jogador contra jogador. So entre nacoes
 * diferentes, com a guerra aberta. Nos outros mapas os pedidos continuam ignorados. Formato dos pacotes: ClientProtocolDefinition.h. */

#define WAR_COMBAT_MAX_TARGETS 30
#define WAR_COMBAT_TARGET_SIZE 2 /* folga do alcance: o alvo anda, e o cliente o ve um passo adiante ou atras do servidor */

_Static_assert(sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_ATTACK) == 32, "C2S 175 attack prefix");
_Static_assert(sizeof(C2S_DATA_SKILL_GROUP_ATTACK_TARGET) == 5, "C2S 175 attack target");
_Static_assert(sizeof(S2C_DATA_SKILL_TO_CHARACTER) + sizeof(S2C_DATA_SKILL_GROUP_ATTACK) == 65, "S2C 175 attack prefix");
_Static_assert(sizeof(S2C_DATA_SKILL_GROUP_ATTACK_TARGET) == 42, "S2C 175 attack target");
_Static_assert(sizeof(S2C_DATA_NFY_SKILL_TO_CHARACTER) + sizeof(S2C_DATA_NFY_SKILL_GROUP_ATTACK) == 30, "S2C 221 attack prefix");
_Static_assert(sizeof(S2C_DATA_NFY_SKILL_GROUP_ATTACK_TARGET) == 30, "S2C 221 attack target");
_Static_assert(sizeof(C2S_DATA_ATTACK_TO_CHARACTER) == 18, "C2S 177");
_Static_assert(sizeof(S2C_DATA_ATTACK_TO_CHARACTER) == 66, "S2C 177");
_Static_assert(offsetof(S2C_DATA_ATTACK_TO_CHARACTER, TargetHP) == 37, "S2C 177 HP");
_Static_assert(sizeof(S2C_DATA_NFY_ATTACK_TO_CHARACTER) == 44, "S2C 226");
_Static_assert(offsetof(S2C_DATA_NFY_ATTACK_TO_CHARACTER, TargetHP) == 15, "S2C 226 HP");
_Static_assert(sizeof(S2C_DATA_NFY_ATTACK_RECEIVED) == 10, "S2C 227");

static UInt64 CombatHP(RTCharacterRef Character) {
    return (UInt64)MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
}

static Void CombatFillBlock(RTCharacterRef Character, S2C_DATA_CHARACTER_HP_BLOCK* Block) {
    memset(Block, 0, sizeof(*Block));
    Block->HP = CombatHP(Character);
}

/* Campo da guerra aberto onde o personagem esta; NULL = aqui nao ha combate entre personagens */
static RTWorldRef CombatWorld(ServerContextRef Server, RTCharacterRef Character) {
    if (!NationWarFieldIsActive() || Character->Info.Position.WorldID != Server->Config->NationWar.EntryWorldID ||
        (Character->Nation != 1 && Character->Nation != 2)) return NULL;
    return RTRuntimeGetWorldByID(Server->Runtime, Server->Config->NationWar.EntryWorldID);
}

Bool NationWarIsEnemy(RTCharacterRef Character, RTCharacterRef Target) {
    return Target != Character && (Target->Nation == 1 || Target->Nation == 2) && Target->Nation != Character->Nation &&
        !RTCharacterIsGMInvisible(Target);
}

/* O pedido traz a entidade, o indice ou os dois: procura por qualquer um (as faixas dos dois numeros nao se cruzam) */
static RTCharacterRef CombatFindTarget(ServerContextRef Server, RTWorldRef World, UInt32 First, UInt32 Second) {
    for (Int32 Index = 0; Index < World->CharacterCount; Index++) {
        RTCharacterRef Target = RTRuntimeGetCharacter(Server->Runtime, World->Characters[Index]);
        if (!Target) continue;
        const UInt32 Serial = Target->ID.Serial, CharacterIndex = (UInt32)Target->CharacterIndex;
        if (Serial == First || Serial == Second || (CharacterIndex && (CharacterIndex == First || CharacterIndex == Second))) return Target;
    }
    return NULL;
}

/* Um golpe do jogador. Skill NULL = ataque normal. Errou, longe ou fora das regras: fica como MISS, sem dano. */
static Void CombatHit(ServerContextRef Server, RTWorldRef World, RTCharacterRef Character, RTCharacterRef Target, RTCharacterSkillDataRef Skill,
    Int32 SkillLevel, Int32 OriginX, Int32 OriginY, Int32 Reach, struct _RTBattleResult* Result) {
    memset(Result, 0, sizeof(*Result));
    Result->AttackType = RUNTIME_ATTACK_TYPE_MISS;
    if (!RTCharacterIsAlive(Server->Runtime, Target) || !NationWarIsEnemy(Character, Target)) return;
    RTMovementUpdateDeadReckoning(Server->Runtime, &Target->Movement);
    if (RTCalculateDistance(OriginX, OriginY, Target->Movement.PositionCurrent.X, Target->Movement.PositionCurrent.Y) >
        Reach + WAR_COMBAT_TARGET_SIZE) return;

    struct _RTBattleAttributes Attacker = Character->Attributes;
    struct _RTBattleAttributes Defender = Target->Attributes;
    Attacker.Seed = Random(&World->Seed); /* a copia nao avanca a semente do personagem */
    const Int32 Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    const Int32 TargetLevel = Target->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    if (Skill) RTCalculateSkillAttackResult(Server->Runtime, SkillLevel, Skill, Level, &Attacker, TargetLevel, &Defender, Result);
    else RTCalculateNormalAttackResult(Server->Runtime, RUNTIME_BATTLE_SKILL_TYPE_SWORD, Level, &Attacker, TargetLevel, &Defender, Result);

    const Int32 HPBefore = Target->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    Result->AppliedDamage = CombatDamageActuallyApplied(Result->AppliedDamage, HPBefore);
    RTCharacterApplyDamage(Server->Runtime, Target, Character->ID, Result->AppliedDamage);
    Result->IsDead = !RTCharacterIsAlive(Server->Runtime, Target);
    Character->WarCounters.DamageDealt += Result->AppliedDamage;
    if (!Result->IsDead) return;
    Character->WarCounters.Kills++;
    NationWarFieldCountKill(Character->Nation);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR kill: attacker=%u target=%u bot=%d skill=%d damage=%d", (UInt32)Character->CharacterIndex,
        (UInt32)Target->CharacterIndex, (Int32)Target->IsWarBot, Skill ? Skill->SkillID : 0, Result->AppliedDamage);
}

static Void CombatNotifyVictim(ServerContextRef Server, RTCharacterRef Target, Int32 Damage) {
    ClientContextRef Client = ServerGetClientByEntity(Server, Target->ID);
    if (!Client || !Client->Connection || (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return;
    S2C_DATA_NFY_ATTACK_RECEIVED* Packet = PacketInit(S2C_DATA_NFY_ATTACK_RECEIVED);
    Packet->Command = S2C_NFY_ATTACK_RECEIVED;
    Packet->Damage = Damage;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

Void NationWarNotifyHit(ServerContextRef Server, RTWorldRef World, RTCharacterRef Character, RTCharacterRef Target, UInt8 AttackType, Int32 Damage) {
    CombatNotifyVictim(Server, Target, Damage);
    S2C_DATA_NFY_ATTACK_TO_CHARACTER* Packet = PacketInit(S2C_DATA_NFY_ATTACK_TO_CHARACTER);
    Packet->Command = S2C_NFY_ATTACK_TO_CHARACTER;
    Packet->CharacterIndex = (UInt32)Character->CharacterIndex;
    Packet->TargetIndex = (UInt32)Target->CharacterIndex;
    Packet->AttackType = AttackType;
    Packet->TargetHP = CombatHP(Target);
    CombatFillBlock(Character, &Packet->Character);
    BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Target->Movement.PositionCurrent.X, Target->Movement.PositionCurrent.Y, Packet);
    /* O cliente que ainda nao conhece o atacante ignora o 226: a vida vai tambem sozinha */
    if (!Target->IsWarBot && RTCharacterIsAlive(Server->Runtime, Target)) {
        RTCharacterNotifyData(Server->Runtime, Target, RUNTIME_CHARACTER_DATA_TYPE_HP);
    }
}

static Void CombatGainSP(ServerContextRef Server, RTCharacterRef Character, UInt8 AttackType, Int32 Normal, Int32 Critical) {
    if (AttackType == RUNTIME_ATTACK_TYPE_MISS || Character->Info.Style.BattleRank < 2 || Character->BattleModeTimestamp) return;
    RTCharacterAddSP(Server->Runtime, Character, AttackType == RUNTIME_ATTACK_TYPE_CRITICAL ? Critical : Normal);
}

CLIENT_PROCEDURE_BINDING(ATTACK_TO_CHARACTER) {
    if (!Character || Packet->Signature.Length != sizeof(*Packet)) return;
    RTWorldRef World = CombatWorld(Server, Character);
    if (!World || !RTCharacterIsAlive(Runtime, Character)) return;
    RTCharacterRef Target = CombatFindTarget(Server, World, Packet->Target[0], Packet->Target[1]);
    if (!Target) return;
    RTCharacterStopSocialAction(Character);
    RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);

    struct _RTBattleResult Result;
    CombatHit(Server, World, Character, Target, NULL, 0, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, 1, &Result);
    CombatGainSP(Server, Character, Result.AttackType, 35, 60);

    S2C_DATA_ATTACK_TO_CHARACTER* Response = PacketInit(S2C_DATA_ATTACK_TO_CHARACTER);
    Response->Command = S2C_ATTACK_TO_CHARACTER;
    Response->TargetIndex = (UInt32)Target->CharacterIndex;
    Response->CharacterHP = CombatHP(Character);
    Response->CharacterMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    Response->CharacterSP = (UInt16)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
    Response->AttackType = Result.AttackType;
    Response->AppliedDamage = (UInt32)Result.AppliedDamage;
    Response->TotalDamage = (UInt32)Result.AppliedDamage;
    Response->TargetHP = CombatHP(Target);
    CombatFillBlock(Character, &Response->Character);
    SocketSend(Socket, Connection, Response);
    NationWarNotifyHit(Server, World, Character, Target, Result.AttackType, Result.AppliedDamage);
}

Bool NationWarSkillToCharacter(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, RTCharacterSkillDataRef Skill,
    Int32 SkillLevel, const Void* Request, Int32 RequestLength) {
    RTWorldRef World = CombatWorld(Server, Character);
    const Int32 Prefix = sizeof(C2S_DATA_SKILL_TO_CHARACTER) + sizeof(C2S_DATA_SKILL_GROUP_ATTACK);
    if (!World || RequestLength < Prefix) return false;
    RTRuntimeRef Runtime = Server->Runtime;
    const C2S_DATA_SKILL_GROUP_ATTACK* Packet = (const Void*)((const UInt8*)Request + sizeof(C2S_DATA_SKILL_TO_CHARACTER));

    RTCharacterRef Targets[WAR_COMBAT_MAX_TARGETS];
    struct _RTBattleResult Results[WAR_COMBAT_MAX_TARGETS];
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Packet->TargetCount && Count < WAR_COMBAT_MAX_TARGETS; Index++) {
        const Int32 Offset = Prefix + Index * (Int32)sizeof(C2S_DATA_SKILL_GROUP_ATTACK_TARGET);
        UInt32 Entity = 0;
        if (Offset + (Int32)sizeof(Entity) > RequestLength) break;
        memcpy(&Entity, (const UInt8*)Request + Offset, sizeof(Entity));
        RTCharacterRef Target = CombatFindTarget(Server, World, Entity, Entity);
        Bool Repeated = false;
        for (Int32 Known = 0; Known < Count; Known++) if (Targets[Known] == Target) Repeated = true;
        if (Target && !Repeated) Targets[Count++] = Target;
    }
    if (!Count) return false;
    memset(Results, 0, sizeof(Results));
    for (Int32 Index = 0; Index < Count; Index++) Results[Index].AttackType = RUNTIME_ATTACK_TYPE_MISS;

    RTCharacterStopSocialAction(Character);
    const Timestamp Now = GetMonotonicMilliseconds();
    const Int32 RequiredMP = RTCharacterCalculateRequiredMP(Runtime, Character, Skill->Mp[0], Skill->Mp[1], SkillLevel);
    Bool Cast = RequiredMP >= 0 && Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] >= RequiredMP && (Skill->Multi || Count == 1);
    if (Cast && !RTCharacterPrepareCombatPosition(Runtime, Character, Packet->PositionCharacter.X, Packet->PositionCharacter.Y) &&
        !RTCharacterResyncPosition(Runtime, Character, Packet->PositionCharacter.X, Packet->PositionCharacter.Y)) {
        S2C_DATA_MOVEMENT_END* Correction = PacketInit(S2C_DATA_MOVEMENT_END);
        Correction->Command = S2C_MOVEMENT_END;
        Correction->CharacterIndex = Client->CharacterIndex;
        Correction->Position.X = Character->Movement.PositionCurrent.X;
        Correction->Position.Y = Character->Movement.PositionCurrent.Y;
        SocketSend(Server->ClientSocket, Client->Connection, Correction);
        Cast = false;
    }
    if (Cast) {
        RTCharacterAddMP(Runtime, Character, -RequiredMP, false);
        CharacterTimersStartCooldown(Character, Skill->SkillID, SkillLevel, Now);
        ComboModeHit(Character, Now);

        /* As mesmas contas do OnSkillToMob.c: alcance ate o primeiro alvo e, em volta dele, a area da habilidade */
        const Int32 Area = Skill->Multi ? MAX(0, Skill->Range) + RUNTIME_SKILL_REACH_TOLERANCE : 0;
        const Int32 Reach = (Skill->Reach > 0 ? Skill->Reach : MAX(1, Skill->Range)) + RUNTIME_SKILL_REACH_TOLERANCE;
        const Int32 CastX = Character->Movement.PositionCurrent.X, CastY = Character->Movement.PositionCurrent.Y;
        const Bool Around = Area > 0 && Skill->Reach > 0;
        Int32 CenterX = CastX, CenterY = CastY;
        UInt8 BestType = RUNTIME_ATTACK_TYPE_MISS;
        for (Int32 Index = 0; Index < Count; Index++) {
            const Bool Secondary = Index > 0 && Around;
            CombatHit(Server, World, Character, Targets[Index], Skill, SkillLevel, Secondary ? CenterX : CastX, Secondary ? CenterY : CastY,
                Secondary ? Area : Reach, &Results[Index]);
            if (!Index) {
                /* Primeiro alvo longe demais: os outros tambem contam a partir do personagem */
                const RTPosition Position = Targets[0]->Movement.PositionCurrent;
                if (RTCalculateDistance(CastX, CastY, Position.X, Position.Y) <= Reach + WAR_COMBAT_TARGET_SIZE) {
                    CenterX = Position.X;
                    CenterY = Position.Y;
                }
            }
            if (Results[Index].AttackType == RUNTIME_ATTACK_TYPE_CRITICAL) BestType = RUNTIME_ATTACK_TYPE_CRITICAL;
            else if (Results[Index].AttackType != RUNTIME_ATTACK_TYPE_MISS && BestType == RUNTIME_ATTACK_TYPE_MISS) BestType = RUNTIME_ATTACK_TYPE_NORMAL;
        }
        CombatGainSP(Server, Character, BestType, 5, 6);
        /* Investida: o cliente leva o personagem ate o alvo */
        if (Skill->MoveMethod > 0) {
            RTCharacterApplyCombatDash(Runtime, Character, Packet->PositionTarget.X, Packet->PositionTarget.Y, Packet->PositionSet.X,
                Packet->PositionSet.Y, Skill->Reach);
        }
    }

    S2C_DATA_SKILL_TO_CHARACTER* Response = PacketInit(S2C_DATA_SKILL_TO_CHARACTER);
    Response->Command = S2C_SKILL_TO_CHARACTER;
    Response->SkillIndex = (UInt16)Skill->SkillID;
    S2C_DATA_SKILL_GROUP_ATTACK* Header = PacketAppendStruct(S2C_DATA_SKILL_GROUP_ATTACK);
    memset(Header, 0, sizeof(*Header));
    Header->CharacterHP = CombatHP(Character);
    Header->CharacterMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    Header->CharacterSP = (UInt16)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
    Header->Unknown2 = -1;
    CombatFillBlock(Character, &Header->Character);
    Header->TargetCount = (UInt8)Count;
    for (Int32 Index = 0; Index < Count; Index++) {
        S2C_DATA_SKILL_GROUP_ATTACK_TARGET* Record = PacketAppendStruct(S2C_DATA_SKILL_GROUP_ATTACK_TARGET);
        memset(Record, 0, sizeof(*Record));
        Record->CharacterIndex = (UInt32)Targets[Index]->CharacterIndex;
        Record->AttackType = Results[Index].AttackType;
        Record->AppliedDamage = (UInt32)Results[Index].AppliedDamage;
        Record->TotalDamage = (UInt32)Results[Index].AppliedDamage;
        Record->HP = CombatHP(Targets[Index]);
        Record->Unknown2 = 1;
    }
    SocketSend(Server->ClientSocket, Client->Connection, Response);

    S2C_DATA_NFY_SKILL_TO_CHARACTER* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_CHARACTER);
    Notification->Command = S2C_NFY_SKILL_TO_CHARACTER;
    Notification->SkillIndex = (UInt16)Skill->SkillID;
    S2C_DATA_NFY_SKILL_GROUP_ATTACK* Notice = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_ATTACK);
    memset(Notice, 0, sizeof(*Notice));
    Notice->TargetCount = (UInt8)Count;
    Notice->CharacterIndex = (UInt32)Client->CharacterIndex;
    Notice->PositionSet.X = (UInt16)Character->Movement.PositionCurrent.X;
    Notice->PositionSet.Y = (UInt16)Character->Movement.PositionCurrent.Y;
    CombatFillBlock(Character, &Notice->Character);
    for (Int32 Index = 0; Index < Count; Index++) {
        S2C_DATA_NFY_SKILL_GROUP_ATTACK_TARGET* Record = PacketAppendStruct(S2C_DATA_NFY_SKILL_GROUP_ATTACK_TARGET);
        memset(Record, 0, sizeof(*Record));
        Record->CharacterIndex = (UInt32)Targets[Index]->CharacterIndex;
        Record->AttackType = Results[Index].AttackType;
        Record->HP = CombatHP(Targets[Index]);
        Record->Unknown2 = 1;
    }
    BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y,
        Notification);
    for (Int32 Index = 0; Index < Count; Index++) {
        if (Targets[Index]->IsWarBot || !RTCharacterIsAlive(Runtime, Targets[Index])) continue;
        RTCharacterNotifyData(Runtime, Targets[Index], RUNTIME_CHARACTER_DATA_TYPE_HP);
    }
    return true;
}
