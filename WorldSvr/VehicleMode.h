#pragma once

#include "Base.h"
#include "RuntimeLib/Runtime.h"

EXTERN_C_BEGIN

/* Moto Astral (420 "Evocar Moto Astral") e Prancha Astral (452): skills do grupo astral 31 (skill.enc type 3), mesmo pedido
 * C2S 175 da arma astral. Captura oficial 20261121-115808: S2C 175 de 18 bytes (CurrentMP, IsActivation, Unknown2) e S2C 221
 * de 27 bytes para a area com o bit 0x04 no estilo estendido (montar: ext 0x04 act 1; desmontar: ext 0x00 act 0). A Moto
 * custou 20 de MP so ao montar. Montado em BM1 o 221 do BM leva 0x20 e ao sair volta 0x04: os bits se somam. */
#define VEHICLE_SKILL_BIKE 420
#define VEHICLE_SKILL_BOARD 452

enum {
    VEHICLE_MODE_MOUNTED = 0,
    VEHICLE_MODE_DISMOUNTED = 1,
    VEHICLE_MODE_NO_VEHICLE = 2,
    VEHICLE_MODE_IN_DUNGEON = 3,
};

static inline Bool VehicleModeIsSkill(Int32 SkillID) {
    return SkillID == VEHICLE_SKILL_BIKE || SkillID == VEHICLE_SKILL_BOARD;
}

/* Pedido de montar (Activate) ou desmontar. Montar exige o cartao do veiculo no espaco de equipamento 10; trocar de veiculo
 * montado so troca a skill ativa. Onde pode montar quem decide e o cliente (dados do mapa): recusar em dungeon (21/11, 4375)
 * deixava o cliente esperando a montaria e congelava o jogo. InDungeon fica so para o log. */
static inline Int32 VehicleModeRequest(RTCharacterRef Character, Int32 SkillID, Bool Activate, Bool HasVehicle, Bool InDungeon) {
    (void)InDungeon;
    if (!Activate) {
        Character->ActiveVehicleSkill = 0;
        return VEHICLE_MODE_DISMOUNTED;
    }
    if (!HasVehicle) return VEHICLE_MODE_NO_VEHICLE;
    Character->ActiveVehicleSkill = SkillID;
    return VEHICLE_MODE_MOUNTED;
}

/* O servidor desmonta sozinho so na morte. Desmontar ao entrar em dungeon (com o mapa ainda carregando) congelava o cliente. */
static inline Bool VehicleModeMustEnd(RTCharacterRef Character, Bool IsAlive, Bool InDungeon) {
    (void)InDungeon;
    return Character && Character->ActiveVehicleSkill && !IsAlive;
}

EXTERN_C_END
