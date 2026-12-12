#include "WorldSvr/BattleMode.h"
#include "WorldSvr/VehicleMode.h"
#include "WorldSvr/ClientProtocol.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* Moto Astral (420) e Prancha Astral (452), captura oficial 20261121-115808: 175 de 18 bytes, 221 de 27 bytes com o bit 0x04,
 * somado aos outros bits (montado em BM1: 0x24 enquanto o BM dura). Asa 698: 175 de 16 bytes, buff so de tempo (30 s). */
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef r, RTCharacterRef c) { (void)r; (void)c; }
Void __wrap_RTCharacterNotifyData(RTRuntimeRef r, RTCharacterRef c, Int32 t) { (void)r; (void)c; (void)t; }

int main(void) {
    assert(sizeof(S2C_DATA_SKILL_TO_CHARACTER) + sizeof(S2C_DATA_SKILL_GROUP_ASTRAL) == 18);
    assert(sizeof(S2C_DATA_NFY_SKILL_TO_CHARACTER) + sizeof(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON) == 27);
    assert(sizeof(S2C_DATA_SKILL_TO_CHARACTER) + sizeof(S2C_DATA_SKILL_GROUP_WING) == 16);
    assert(sizeof(S2C_DATA_NFY_SKILL_TO_TARGET_BUFF) + sizeof(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET) + 100 == 175);

    assert(VehicleModeIsSkill(420) && VehicleModeIsSkill(452) && !VehicleModeIsSkill(331) && !VehicleModeIsSkill(421));

    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Character);
    assert(VehicleModeRequest(Character, 420, true, false, false) == VEHICLE_MODE_NO_VEHICLE && !Character->ActiveVehicleSkill);
    /* Em dungeon o cliente decide: recusar congelava o jogo (21/11) */
    assert(VehicleModeRequest(Character, 420, true, true, true) == VEHICLE_MODE_MOUNTED && Character->ActiveVehicleSkill == 420);
    assert(CharacterExtendedStyle(Character) == RUNTIME_CHARACTER_EXTENDED_STYLE_VEHICLE);
    Character->IsAstralWeaponActive = true;
    assert(CharacterExtendedStyle(Character) == (RUNTIME_CHARACTER_EXTENDED_STYLE_VEHICLE | RUNTIME_CHARACTER_EXTENDED_STYLE_ASTRAL_WEAPON));
    Character->IsAstralWeaponActive = false;
    /* Trocar para a prancha montado so troca a skill */
    assert(VehicleModeRequest(Character, 452, true, true, false) == VEHICLE_MODE_MOUNTED && Character->ActiveVehicleSkill == 452);
    assert(!VehicleModeMustEnd(Character, true, false));
    assert(VehicleModeMustEnd(Character, false, false));
    assert(!VehicleModeMustEnd(Character, true, true));
    assert(VehicleModeRequest(Character, 452, false, true, false) == VEHICLE_MODE_DISMOUNTED && !Character->ActiveVehicleSkill);
    assert(CharacterExtendedStyle(Character) == 0);
    assert(!VehicleModeMustEnd(Character, false, true));

    /* Asa 698 sem skill_value: RTBuffListAdd recusa, RTBuffListAddTimed guarda 30 s sem efeito */
    struct _RTCharacterSkillData Descent = { .SkillID = WING_INSTANT_SKILL_DESCENT, .SkillGroup = 33 };
    assert(!RTBuffListAdd(&Character->BuffList, &Descent, 1, 1000));
    assert(RTBuffListAddTimed(&Character->BuffList, &Descent, 1, 1000));
    struct _RTBuff* Buff = RTBuffListFind(&Character->BuffList, WING_INSTANT_SKILL_DESCENT);
    assert(Buff && Buff->ExpireTimestamp == 31000 && Buff->EffectCount == 0);
    free(Character);
    puts("vehicle_mode ok");
    return 0;
}
