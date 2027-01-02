#pragma once

/* Dano de Asa (Ataque de Asa, skill 589): o golpe em monstro soma o % do buff (RTBuffListWingDamage) e gasta uma ativacao por ataque.
   Sem ativacao o buff sai e o cliente recebe o 289 como no fim de qualquer buff (o laco de Notification.c so ve o que expira no tick). */
static inline Int32 WingDamageBonus(RTCharacterRef Character, Int32 Damage, Int32 Percent) {
    if (!Character || Damage <= 0 || Percent <= 0) return 0;
    return (Int32)MIN((Int64)INT32_MAX - Damage, (Int64)Damage * Percent / 100);
}

static inline Void WingDamageConsume(ServerContextRef Server, RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character) {
    Int32 Ended = 0;
    RTBuffListWingDamage(&Character->BuffList, true, &Ended);
    if (!Ended) return;
    RTCharacterInitializeAttributes(Runtime, Character);
    if (!World) return;
    S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
    Removed->Command = S2C_REMOVE_BUFF;
    Removed->Result = 1;
    Removed->CharacterIndex = (UInt32)Character->CharacterIndex;
    Removed->SkillIndex = (UInt32)Ended;
    BroadcastToWorld(Server, World, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Removed);
}
