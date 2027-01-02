#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "ComboMode.h"
#include "BattleMode.h"

/* Tamanhos da captura oficial 20261107-160100 e do envio do cliente (0x1408EC888) */
_Static_assert(sizeof(C2S_DATA_COMBO_START) == 11, "C2S 274");
_Static_assert(sizeof(S2C_DATA_COMBO_RESULT) == 11, "S2C 273");
_Static_assert(sizeof(S2C_DATA_NFY_COMBO_STATE) == 11, "S2C 275");

CLIENT_PROCEDURE_BINDING(COMBO_START) {
    if (!Character || Packet->Signature.Length < sizeof(*Packet)) return;

    RTSkillSlotRef SkillSlot = RTCharacterGetSkillSlotByIndex(Runtime, Character, Packet->SlotIndex);
    RTCharacterSkillDataRef Skill = SkillSlot ? RTRuntimeGetCharacterSkillDataByID(Runtime, SkillSlot->ID) : NULL;
    Int32 Result = COMBO_MODE_NO_RESOURCE;
    if (Skill && Skill->SkillGroup == COMBO_MODE_SKILL_GROUP && RTCharacterIsAlive(Runtime, Character)) {
        Int32 RequiredMP = RTCharacterCalculateRequiredMP(Runtime, Character, Skill->Mp[0], Skill->Mp[1], SkillSlot->Level);
        Result = ComboModeRequest(Runtime, Character, Skill->Sp, MAX(0, RequiredMP), GetMonotonicMilliseconds());
    }
    LogMessageFormat(LOG_LEVEL_ERROR, "COMBO request: character=%d slot=%u skill=%d result=%d sp=%d mp=%d", Character->CharacterIndex,
        (UInt32)Packet->SlotIndex, SkillSlot ? (Int32)SkillSlot->ID : -1, Result,
        (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT], (Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]);

    S2C_DATA_COMBO_RESULT* Response = PacketInit(S2C_DATA_COMBO_RESULT);
    Response->Command = S2C_COMBO_RESULT;
    /* 0 = ligado ou encerrado a pedido; 1 = recusado (o cliente mostra a mensagem e desliga o bit 0x80) */
    Response->Result = (Result == COMBO_MODE_OK || Result == COMBO_MODE_ENDED) ? 0 : 1;
    Response->CurrentMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    SocketSend(Socket, Connection, Response);
    if (Result == COMBO_MODE_OK || Result == COMBO_MODE_ENDED) ServerBroadcastComboState(Server, Client, Character);
}
