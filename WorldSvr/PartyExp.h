#pragma once

#include "Base.h"
#include "Context.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "GuildProgression.h"
#include "PartyOath.h"
#include <RuntimeLib/RuntimeLib.h>
#include <RuntimeLib/PremiumBonus.h>

#define PARTY_EXP_VALID_DISTANCE 28 // MAX_MINIMAP_DIST (official Chebyshev distance in tiles)

static inline Void ServerAddAbilityExpAndGuildContribution(
    RTRuntimeRef Runtime,
    ClientContextRef Client,
    RTCharacterRef Character,
    UInt64 Axp
) {
    if (!Axp) return;
    UInt16 PreviousAP = Character->Info.Ability.Point;
    RTCharacterAddAbilityExp(Runtime, Character, (UInt32)MIN(Axp, (UInt64)UINT32_MAX));
    UInt16 CurrentAP = Character->Info.Ability.Point;
    if (CurrentAP > PreviousAP && Client && Client->CharacterDatabaseID > 0) {
        GuildCreditMonsterAPContribution(Client->CharacterDatabaseID, (UInt32)(CurrentAP - PreviousAP));
    }
}

/* EXP que o juramento passa a Receiver. A penalidade de nivel e a dele: um nivel 200 ganha 0 dos monstros ate o 184 e nao tinha o que
   passar (30/12, arena 4389 com monstros 160 a 180). Nunca menos do que Character ganharia. */
static inline UInt64 ServerOathExp(RTCharacterRef Receiver, UInt64 Exp, UInt64 BaseExp, Int32 MobLevel) {
    const Int32 Scale = RTBattleExpScale(Receiver->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, MobLevel);
    const UInt64 Scaled = MIN(BaseExp * (UInt64)Scale / 100, (UInt64)INT32_MAX);
    return MAX(Exp, Scaled);
}

/* Entrega o EXP e o AXP de monstro que cabem a Character; com o Juramento do Sacrificio ou da Alma, vao para o outro membro.
   BaseExp = o mesmo EXP sem a penalidade de nivel (0 = nao ha) */
static inline Void ServerGiveMonsterExp(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt64 Exp,
    UInt64 BaseExp, Int32 MobLevel) {
    RTRuntimeRef Runtime = Server->Runtime;
    ClientContextRef ExpClient = PartyOathReceiver(Server, Client, PARTY_OATH_SACRIFICE);
    ClientContextRef SoulClient = PartyOathReceiver(Server, Client, PARTY_OATH_SOUL);
    if (ExpClient) {
        RTCharacterRef Receiver = RTRuntimeGetCharacter(Runtime, ExpClient->CharacterEntity);
        PartyOathGiveExp(Server, ExpClient, Receiver, ServerOathExp(Receiver, Exp, BaseExp, MobLevel));
    } else {
        RTCharacterAddMonsterExp(Runtime, Character, Exp);
    }
    /* A taxa do AXP e a do nivel de quem ganhou, nao a de quem recebe */
    if (SoulClient) {
        RTCharacterRef Receiver = RTRuntimeGetCharacter(Runtime, SoulClient->CharacterEntity);
        UInt64 Axp = RTCharacterMobAbilityExp(Runtime, Character, ServerOathExp(Receiver, Exp, BaseExp, MobLevel));
        if (!Axp) return;
        ServerAddAbilityExpAndGuildContribution(Runtime, SoulClient, Receiver, Axp);
        PartyOathSendAbilityExp(Server, SoulClient, Receiver);
    } else {
        ServerAddAbilityExpAndGuildContribution(Runtime, Client, Character, RTCharacterMobAbilityExp(Runtime, Character, Exp));
    }
}

/* Diagnostico do EXP em grupo: valor do golpe com e sem a penalidade de nivel, membros por perto e juramento de quem atacou */
static inline Void ServerLogPartyExp(ServerContextRef Server, ClientContextRef Attacker, RTCharacterRef Character,
    Int64 RawExp, Int64 BaseExp, Int32 MobLevel, Int32 EligibleCount) {
    static Timestamp Last;
    const Timestamp Now = GetMonotonicMilliseconds();
    if (Now - Last < 1000) return;
    Last = Now;
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "PARTY_EXP: attacker=%d level=%d mob_level=%d exp=%lld base=%lld members=%d sacrifice=%s soul=%s",
        Attacker->CharacterDatabaseID, (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, MobLevel,
        (long long)RawExp, (long long)BaseExp, EligibleCount,
        PartyOathReceiverState(Server, Attacker, PARTY_OATH_SACRIFICE), PartyOathReceiverState(Server, Attacker, PARTY_OATH_SOUL));
}

static const Int32 kPartyExpBonusRatio[8] = { 0, 40, 50, 60, 60, 60, 60, 60 };

/* Bonus pessoal (%) do EXP de monstro. Os atributos 107 e 106 ja somam runas, buffs, itens, colecao e as outras fontes que passam
   por RTApplyForceEffect; o 106 (EXP em Grupo) so vale com outro membro por perto, como no cliente (0x140942898). */
static inline UInt32 ServerMonsterExpBonus(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now, Bool InParty) {
    return (Character->PremiumExpiredAt > Now ? Character->PremiumExpPercent : 0) +
        RTCharacterGetBlessingBeadBonus(Character, BLESSING_BEAD_EFFECT_EXP, Now) +
        (UInt32)MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_EXP_PERCENT]) +
        (InParty ? (UInt32)MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_PARTY_EXP_PERCENT]) : 0) +
        Character->NationRewardPercent +
        (UInt32)MAX(0, Runtime->Config.EventExpPercent);
}

/* ServerGiveMonsterExp sem o aviso comum. Quem bateu ve o ganho na resposta do golpe, com "+ X% Bonus de Grupo"; um aviso antes dela
   trazia o total ja somado e o cliente calculava ganho 0. Os outros membros recebem o S2C 287 tipo 8. */
static inline Void ServerGivePartyShare(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt64 Exp,
    UInt64 BaseExp, Int32 MobLevel, Bool IsAttacker) {
    const UInt64 ExpBefore = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    const UInt64 OxpBefore = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp;
    const UInt64 AxpBefore = Character->Info.Ability.Exp;
    const UInt16 PointBefore = Character->Info.Ability.Point;
    Server->MonsterExpReceiver = Character->ID;
    ServerGiveMonsterExp(Server, Client, Character, Exp, BaseExp, MobLevel);
    memset(&Server->MonsterExpReceiver, 0, sizeof(Server->MonsterExpReceiver));
    if (IsAttacker) return;
    if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp != ExpBefore ||
        Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Exp != OxpBefore) {
        ServerSendPartyExp(Server, Client, Character);
    } else if (Character->Info.Ability.Exp != AxpBefore || Character->Info.Ability.Point != PointBefore) {
        PartyOathSendAbilityExp(Server, Client, Character);
    }
}

static inline Void ServerDistributeMonsterExp(
    ServerContextRef Server,
    ClientContextRef AttackerClient,
    RTCharacterRef AttackerCharacter,
    Int64 RawMonsterExp,
    Int64 BaseMonsterExp, /* sem a penalidade de nivel; so conta para o juramento de quem atacou */
    Int32 MobLevel,
    Bool HasAttackReply /* a resposta do golpe leva os totais a quem atacou; o golpe do mercenario nao leva */
) {
    if (RawMonsterExp <= 0) {
        if (BaseMonsterExp <= 0 || !AttackerClient || (!PartyOathReceiver(Server, AttackerClient, PARTY_OATH_SACRIFICE) &&
            !PartyOathReceiver(Server, AttackerClient, PARTY_OATH_SOUL))) {
            if (BaseMonsterExp > 0 && AttackerClient && AttackerClient->PartyID)
                ServerLogPartyExp(Server, AttackerClient, AttackerCharacter, RawMonsterExp, BaseMonsterExp, MobLevel, 0);
            return;
        }
        RawMonsterExp = 0;
    }
    BaseMonsterExp = MAX(0, MIN(BaseMonsterExp, (Int64)INT32_MAX));

    RTRuntimeRef Runtime = Server->Runtime;
    Timestamp Now = GetTimestamp();

    // Case 1: Solo (no party)
    if (!AttackerClient || AttackerClient->PartyID == 0) {
        UInt32 PersonalBonus = ServerMonsterExpBonus(Runtime, AttackerCharacter, Now, false);
        Int32 FinalExp = (Int32)PremiumBonusApply((UInt64)RawMonsterExp, PersonalBonus, Now, Now, INT32_MAX);
        if (HasAttackReply) Server->MonsterExpReceiver = AttackerCharacter->ID;
        RTCharacterAddMonsterExp(Runtime, AttackerCharacter, (UInt64)MAX(0, FinalExp));
        memset(&Server->MonsterExpReceiver, 0, sizeof(Server->MonsterExpReceiver));
        ServerAddAbilityExpAndGuildContribution(Runtime, AttackerClient, AttackerCharacter,
            RTCharacterMobAbilityExp(Runtime, AttackerCharacter, (UInt64)MAX(0, FinalExp)));
        return;
    }

    // Case 2: In a Party - find eligible living party members within 28 tiles in the same world
    ClientContextRef EligibleClients[8];
    RTCharacterRef EligibleCharacters[8];
    Int32 EligibleCount = 0;

    Int32 AttackerX = (Int32)AttackerCharacter->Movement.PositionCurrent.X;
    Int32 AttackerY = (Int32)AttackerCharacter->Movement.PositionCurrent.Y;
    UInt16 AttackerWorldID = AttackerCharacter->Info.Position.WorldID;

    // Attacker is always the first member
    EligibleClients[EligibleCount] = AttackerClient;
    EligibleCharacters[EligibleCount] = AttackerCharacter;
    EligibleCount++;

    for (Int32 I = 0; I < Server->ClientSocket->Connections.Count; I++) {
        SocketConnectionRef Conn = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, I);
        ClientContextRef TargetClient = Conn ? Conn->Userdata : NULL;
        if (!TargetClient || TargetClient == AttackerClient ||
            (Conn->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) ||
            !TargetClient->CharacterEntity.Serial) continue;

        if (TargetClient->PartyID == AttackerClient->PartyID) {
            RTCharacterRef TargetChar = RTRuntimeGetCharacter(Runtime, TargetClient->CharacterEntity);
            if (!TargetChar || !RTCharacterIsAlive(Runtime, TargetChar)) continue;
            if (TargetChar->Info.Position.WorldID != AttackerWorldID) continue;

            Int32 DiffX = abs((Int32)TargetChar->Movement.PositionCurrent.X - AttackerX);
            Int32 DiffY = abs((Int32)TargetChar->Movement.PositionCurrent.Y - AttackerY);
            if (DiffX <= PARTY_EXP_VALID_DISTANCE && DiffY <= PARTY_EXP_VALID_DISTANCE) {
                if (EligibleCount < 8) {
                    EligibleClients[EligibleCount] = TargetClient;
                    EligibleCharacters[EligibleCount] = TargetChar;
                    EligibleCount++;
                }
            }
        }
    }

    ServerLogPartyExp(Server, AttackerClient, AttackerCharacter, RawMonsterExp, BaseMonsterExp, MobLevel, EligibleCount);

    // If no other party members are in range, treat as solo
    if (EligibleCount <= 1) {
        UInt32 PersonalBonus = ServerMonsterExpBonus(Runtime, AttackerCharacter, Now, false);
        Int32 FinalExp = (Int32)PremiumBonusApply((UInt64)RawMonsterExp, PersonalBonus, Now, Now, INT32_MAX);
        ServerGivePartyShare(Server, AttackerClient, AttackerCharacter, (UInt64)MAX(0, FinalExp),
            PremiumBonusApply((UInt64)BaseMonsterExp, PersonalBonus, Now, Now, INT32_MAX), MobLevel, HasAttackReply);
        return;
    }

    // Party Bonus: 2 members = +40%, 3 members = +50%, 4..7 members = +60%
    Int32 PartyBonusPercent = (EligibleCount <= 7) ? kPartyExpBonusRatio[EligibleCount - 1] : 60;
    Int64 TotalPartyExp = (RawMonsterExp * (100 + PartyBonusPercent)) / 100;
    Int64 BaseShareExp = TotalPartyExp / EligibleCount;

    // Distribute EXP to each eligible member. O atacante (0) fica por ultimo: um 2113 que ele receba nao inclui a parte dele
    for (Int32 I = EligibleCount - 1; I >= 0; I--) {
        ClientContextRef MemberClient = EligibleClients[I];
        RTCharacterRef MemberChar = EligibleCharacters[I];

        UInt32 MemberBonus = ServerMonsterExpBonus(Runtime, MemberChar, Now, true);
        Int32 MemberFinalExp = (Int32)PremiumBonusApply((UInt64)MAX(0, BaseShareExp), MemberBonus, Now, Now, INT32_MAX);

        UInt64 MemberBaseExp = MemberClient == AttackerClient
            ? (UInt64)(BaseMonsterExp * (100 + PartyBonusPercent) / 100 / EligibleCount) : 0;
        ServerGivePartyShare(Server, MemberClient, MemberChar, (UInt64)MAX(0, MemberFinalExp),
            PremiumBonusApply(MemberBaseExp, MemberBonus, Now, Now, INT32_MAX), MobLevel, HasAttackReply && MemberClient == AttackerClient);
    }
}
