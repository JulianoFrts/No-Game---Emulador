#include "WorldSvr/CharacterTimers.h"
#include "WorldSvr/Server.h"
#include "WorldSvr/ClientProtocol.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Capturas oficiais 20261121-194604/201804: restante guardado na saida e devolvido no login (nao corre deslogado), resfriamento
   pelo server_skill_cooltime_data, S2C 2110 com BM em +30, Aura em +33 e registros de 96 bytes a partir de +53. */
static UInt8 Sent[4096];
static Int32 SentLength;

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    (void)Socket; (void)Connection;
    UInt16 Length;
    memcpy(&Length, (UInt8*)Packet + 2, 2);
    assert(Length <= sizeof(Sent));
    memcpy(Sent, Packet, Length);
    SentLength = Length;
}

static Void AddBuff(RTCharacterRef Character, Int32 SkillID, Int32 Level, Int32 Group, Int32 Type, Timestamp Expire) {
    struct _RTBuff* Buff = &Character->BuffList.Buffs[Character->BuffList.Count++];
    memset(Buff, 0, sizeof(*Buff));
    Buff->SkillID = SkillID;
    Buff->SkillLevel = Level;
    Buff->SkillGroup = Group;
    Buff->BuffType = Type;
    Buff->ExpireTimestamp = Expire;
    Buff->CasterIndex = 77;
    Buff->EffectCount = 2;
    Buff->Effects[0] = (struct _RTBuffEffect){ 107, 25, 2 };
    Buff->Effects[1] = (struct _RTBuffEffect){ 49, 10, 1 };
}

int main(void) {
    assert(CharacterTimersLoadData(SERVER_DATA_DIR));
    assert(CharacterTimersCooldownMs(215, 20) == 180000);
    assert(CharacterTimersCooldownMs(472, 1) == 180000);
    assert(CharacterTimersCooldownMs(333, 30) == CharacterTimersCooldownMs(333, 20)); /* nivel acima de 20 usa o 20 */
    assert(CharacterTimersCooldownMs(99999, 1) == 0);

    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Character);
    Character->Info.Style.BattleStyle = 2; /* BL: BM1=342, BM2=343, BM3=476 */
    Timestamp Now = 5000000;
    CharacterTimersStartCooldown(Character, 215, 20, Now);
    CharacterTimersStartCooldown(Character, 476, 1, Now);
    assert(RTSkillCooldownRemaining(&Character->SkillCooldowns, 215, Now + 12600) == 167400);
    assert(CharacterTimersIsOnCooldown(Character, 342, Now + 1000));
    assert(CharacterTimersIsOnCooldown(Character, 343, Now + 1000));
    assert(CharacterTimersIsOnCooldown(Character, 476, Now + 1000));

    Timestamp EncodeAt = Now + 15000;
    AddBuff(Character, 472, 20, RUNTIME_SKILL_GROUP_BUFF, 0, EncodeAt + 36861);
    AddBuff(Character, 476, 7, RUNTIME_SKILL_GROUP_BATTLE_MODE, 0, EncodeAt + 71000);
    AddBuff(Character, 333, 19, RUNTIME_SKILL_GROUP_ASTRAL, 0, EncodeAt + 45000);
    AddBuff(Character, 693, 1, RUNTIME_SKILL_GROUP_BUFF, 3, EncodeAt + 600000);
    AddBuff(Character, 698, 1, RUNTIME_SKILL_GROUP_WING, 13, EncodeAt + 9000);
    Character->CombinedModeLimit = EncodeAt + 30000;

    UInt8 Buffer[4096];
    Int32 Length = CharacterTimersEncode(Character, 77, EncodeAt, Buffer, sizeof(Buffer));
    assert(Length > 0);

    /* Login 10 min depois: BM1/BM2/BM3, Auras e Asa encerram e tudo volta com resfriamento cheio */
    RTCharacterRef Restored = calloc(1, sizeof(*Restored));
    assert(Restored);
    Timestamp Later = EncodeAt + 600000;
    Int32 Entries = CharacterTimersDecode(NULL, Restored, 91, Later, Buffer, Length);
    assert(Entries == 2 + 11);
    assert(Restored->BuffList.Count == 2);
    struct _RTBuff* Bless = RTBuffListFind(&Restored->BuffList, 472);
    assert(Bless && Bless->ExpireTimestamp == Later + 36861 && Bless->CasterIndex == 91 && Bless->SkillLevel == 20);
    assert(Bless->EffectCount == 2 && Bless->Effects[0].Code == 107 && Bless->Effects[1].ValueType == 1);
    assert(RTBuffListFind(&Restored->BuffList, 693)->BuffType == 3);
    assert(!RTBuffListHas(&Restored->BuffList, 476));
    assert(!RTBuffListHas(&Restored->BuffList, 333));
    assert(!RTBuffListHas(&Restored->BuffList, 698));
    assert(Restored->BattleModeTimestamp == 0 && Restored->CombinedModeLimit == 0);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 215, Later) == 180000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 342, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 343, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 476, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 472, Later) == CharacterTimersCooldownMs(472, 20));
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 333, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 334, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 336, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 337, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 338, Later) == 30000);
    assert(RTSkillCooldownRemaining(&Restored->SkillCooldowns, 672, Later) == 300000);
    /* INITIALIZE: montado antes do personagem existir, os registros saem direto dos dados do banco */
    S2C_DATA_CHARACTER_EFFECT_LIST* Frame = PacketInit(S2C_DATA_CHARACTER_EFFECT_LIST);
    UInt16 Before = Frame->Signature.Length;
    assert(CharacterTimersAppendCooldowns(Buffer, Length, Later) == 11);
    assert(Frame->Signature.Length == Before + 11 * 6);
    UInt16 FirstSkill;
    UInt32 FirstLeft;
    memcpy(&FirstSkill, (UInt8*)Frame + Before, 2);
    memcpy(&FirstLeft, (UInt8*)Frame + Before + 2, 4);
    assert(FirstSkill == 215 && FirstLeft == 180000);
    assert(CharacterTimersAppendCooldowns(Buffer, 0, Later) == 0);
    assert(CharacterTimersDecode(NULL, Restored, 91, Later, Buffer, Length - 3) < 0); /* truncado */
    Buffer[0] = 9;
    assert(CharacterTimersDecode(NULL, Restored, 91, Later, Buffer, Length) < 0);     /* versao desconhecida */

    /* S2C 2110 */
    struct _ServerContext Server;
    memset(&Server, 0, sizeof(Server));
    struct _SocketConnection Connection;
    memset(&Connection, 0, sizeof(Connection));
    Restored->Info.Style.BattleRank = 21;
    CharacterTimersSendBuffList(&Server, &Connection, Restored, Later);
    UInt16 Command;
    memcpy(&Command, Sent + 4, 2);
    assert(Command == 2110);
    assert(Sent[30] == 0 && Sent[32] == 0);  /* BM encerrado */
    assert(Sent[33] == 0 && Sent[35] == 0);  /* Aura encerrada */
    Int32 Minus;
    memcpy(&Minus, Sent + 40, 4);
    assert(Minus == -1);
    assert(Sent[44] == 1 && Sent[45] == 0 && Sent[46] == 1);
    assert(SentLength == 53 + 2 * 96);
    UInt32 Value;
    memcpy(&Value, Sent + 53, 4); assert(Value == 472);
    memcpy(&Value, Sent + 57, 4); assert(Value == 20);
    memcpy(&Value, Sent + 61, 4); assert(Value == 36861);
    memcpy(&Value, Sent + 53 + 96, 4); assert(Value == 693);
    assert(*(UInt32*)(Sent + 26) == 0);

    /* Reentrada em dungeon: encerra BM/Aura/Asa e reinicia cooldown cheio dentro da instancia */
    RTCharacterRef Reentry = calloc(1, sizeof(*Reentry));
    assert(Reentry);
    Reentry->Info.Style.BattleStyle = 2;
    Timestamp ReenterAt = Later + 25000;
    CharacterTimersStartCooldown(Reentry, 215, 20, ReenterAt - 170000);
    CharacterTimersStartCooldown(Reentry, 476, 1, ReenterAt - 25000);
    AddBuff(Reentry, 472, 20, RUNTIME_SKILL_GROUP_BUFF, 0, ReenterAt + 30000);
    AddBuff(Reentry, 476, 7, RUNTIME_SKILL_GROUP_BATTLE_MODE, 0, ReenterAt + 30000);
    AddBuff(Reentry, 333, 19, RUNTIME_SKILL_GROUP_ASTRAL, 0, ReenterAt + 30000);
    AddBuff(Reentry, 698, 1, RUNTIME_SKILL_GROUP_WING, 13, ReenterAt + 10000);
    CharacterTimersApplyDungeonReentryCooldowns(NULL, Reentry, ReenterAt);
    assert(!RTBuffListHas(&Reentry->BuffList, 476) && !RTBuffListHas(&Reentry->BuffList, 333) && !RTBuffListHas(&Reentry->BuffList, 698));
    assert(RTBuffListHas(&Reentry->BuffList, 472));
    assert(RTSkillCooldownRemaining(&Reentry->SkillCooldowns, 215, ReenterAt) == 180000);
    assert(RTSkillCooldownRemaining(&Reentry->SkillCooldowns, 342, ReenterAt) == 30000);
    assert(RTSkillCooldownRemaining(&Reentry->SkillCooldowns, 343, ReenterAt) == 30000);
    assert(RTSkillCooldownRemaining(&Reentry->SkillCooldowns, 476, ReenterAt) == 30000);
    assert(RTSkillCooldownRemaining(&Reentry->SkillCooldowns, 333, ReenterAt) == 30000);
    assert(RTSkillCooldownRemaining(&Reentry->SkillCooldowns, 472, ReenterAt) == 180000);
    assert(RTSkillCooldownRemaining(&Reentry->SkillCooldowns, 672, ReenterAt) == 300000);

    /* FG (style 8 -> Skill 663/664/668 mapeados em 647/648/650) */
    memset(Reentry, 0, sizeof(*Reentry));
    Reentry->Info.Style.ExtendedBattleStyle = 1;
    CharacterTimersApplyDungeonReentryCooldowns(NULL, Reentry, ReenterAt);
    assert(CharacterTimersIsOnCooldown(Reentry, 663, ReenterAt));
    assert(CharacterTimersIsOnCooldown(Reentry, 664, ReenterAt));
    assert(CharacterTimersIsOnCooldown(Reentry, 668, ReenterAt));

    /* Sem efeitos: o oficial manda o 2110 vazio de 53 bytes */
    memset(Restored, 0, sizeof(*Restored));
    CharacterTimersSendBuffList(&Server, &Connection, Restored, Later);
    assert(SentLength == 53 && Sent[30] == 0 && Sent[33] == 0 && Sent[44] == 0);

    free(Reentry);
    free(Character);
    free(Restored);
    printf("character timers ok\n");
    return 0;
}
