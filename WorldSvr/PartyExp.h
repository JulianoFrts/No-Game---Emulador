#pragma once

#include "Base.h"
#include "Context.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "GuildProgression.h"
#include <RuntimeLib/RuntimeLib.h>
#include <RuntimeLib/PremiumBonus.h>

#define PARTY_EXP_VALID_DISTANCE 28 // MAX_MINIMAP_DIST (official Chebyshev distance in tiles)

static inline Void ServerAddMobAbilityExpAndGuildContribution(
    RTRuntimeRef Runtime,
    ClientContextRef Client,
    RTCharacterRef Character,
    UInt64 Exp
) {
    UInt16 PreviousAP = Character->Info.Ability.Point;
    RTCharacterAddMobAbilityExp(Runtime, Character, Exp);
    UInt16 CurrentAP = Character->Info.Ability.Point;
    if (CurrentAP > PreviousAP && Client && Client->CharacterDatabaseID > 0) {
        GuildCreditMonsterAPContribution(Client->CharacterDatabaseID, (UInt32)(CurrentAP - PreviousAP));
    }
}

static const Int32 kPartyExpBonusRatio[8] = { 0, 40, 50, 60, 60, 60, 60, 60 };

static inline Void ServerDistributeMonsterExp(
    ServerContextRef Server,
    ClientContextRef AttackerClient,
    RTCharacterRef AttackerCharacter,
    Int64 RawMonsterExp
) {
    if (RawMonsterExp <= 0) return;

    RTRuntimeRef Runtime = Server->Runtime;
    Timestamp Now = GetTimestamp();

    // Case 1: Solo (no party)
    if (!AttackerClient || AttackerClient->PartyID == 0) {
        UInt32 PersonalBonus = (AttackerCharacter->PremiumExpiredAt > Now ? AttackerCharacter->PremiumExpPercent : 0) +
                               RTCharacterGetBlessingBeadBonus(AttackerCharacter, BLESSING_BEAD_EFFECT_EXP, Now) +
                               RTCharacterSoulAbilityPercent(Runtime, AttackerCharacter, RUNTIME_SOUL_ABILITY_FORCE_EXP) +
                               (UInt32)MAX(0, Runtime->Config.EventExpPercent);
        Int32 FinalExp = (Int32)PremiumBonusApply((UInt64)RawMonsterExp, PersonalBonus, Now, Now, INT32_MAX);
        RTCharacterAddMonsterExp(Runtime, AttackerCharacter, (UInt64)MAX(0, FinalExp));
        ServerAddMobAbilityExpAndGuildContribution(Runtime, AttackerClient, AttackerCharacter,
            (UInt64)MAX(0, FinalExp));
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

    // If no other party members are in range, treat as solo
    if (EligibleCount <= 1) {
        UInt32 PersonalBonus = (AttackerCharacter->PremiumExpiredAt > Now ? AttackerCharacter->PremiumExpPercent : 0) +
                               RTCharacterGetBlessingBeadBonus(AttackerCharacter, BLESSING_BEAD_EFFECT_EXP, Now) +
                               RTCharacterSoulAbilityPercent(Runtime, AttackerCharacter, RUNTIME_SOUL_ABILITY_FORCE_EXP) +
                               (UInt32)MAX(0, Runtime->Config.EventExpPercent);
        Int32 FinalExp = (Int32)PremiumBonusApply((UInt64)RawMonsterExp, PersonalBonus, Now, Now, INT32_MAX);
        RTCharacterAddMonsterExp(Runtime, AttackerCharacter, (UInt64)MAX(0, FinalExp));
        ServerAddMobAbilityExpAndGuildContribution(Runtime, AttackerClient, AttackerCharacter,
            (UInt64)MAX(0, FinalExp));
        return;
    }

    // Party Bonus: 2 members = +40%, 3 members = +50%, 4..7 members = +60%
    Int32 PartyBonusPercent = (EligibleCount <= 7) ? kPartyExpBonusRatio[EligibleCount - 1] : 60;
    Int64 TotalPartyExp = (RawMonsterExp * (100 + PartyBonusPercent)) / 100;
    Int64 BaseShareExp = TotalPartyExp / EligibleCount;

    // Distribute EXP to each eligible member
    for (Int32 I = 0; I < EligibleCount; I++) {
        ClientContextRef MemberClient = EligibleClients[I];
        RTCharacterRef MemberChar = EligibleCharacters[I];

        UInt32 MemberBonus = (MemberChar->PremiumExpiredAt > Now ? MemberChar->PremiumExpPercent : 0) +
                             RTCharacterGetBlessingBeadBonus(MemberChar, BLESSING_BEAD_EFFECT_EXP, Now) +
                             RTCharacterSoulAbilityPercent(Runtime, MemberChar, RUNTIME_SOUL_ABILITY_FORCE_EXP) +
                             RTCharacterSoulAbilityPercent(Runtime, MemberChar, RUNTIME_SOUL_ABILITY_FORCE_PARTY_EXP) +
                             (UInt32)MAX(0, Runtime->Config.EventExpPercent);
        Int32 MemberFinalExp = (Int32)PremiumBonusApply((UInt64)MAX(0, BaseShareExp), MemberBonus, Now, Now, INT32_MAX);

        RTCharacterAddMonsterExp(Runtime, MemberChar, (UInt64)MAX(0, MemberFinalExp));
        ServerAddMobAbilityExpAndGuildContribution(Runtime, MemberClient, MemberChar,
            (UInt64)MAX(0, MemberFinalExp));

        // For non-attacker members, notify via S2C 287 (Type 8: EXP update)
        if (MemberClient != AttackerClient && MemberClient->Connection) {
            S2C_DATA_NFY_CHARACTER_DATA* Notification = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
            Notification->Command = S2C_NFY_CHARACTER_DATA;
            Notification->Type = S2C_DATA_CHARACTER_UPDATE_TYPE_EXP;
            Notification->Exp = MemberChar->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
            SocketSend(Server->ClientSocket, MemberClient->Connection, Notification);
        }
    }
}
