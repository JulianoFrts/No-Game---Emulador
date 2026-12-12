#include "Shared/BurnEvent.h"
#include "WorldSvr/FieldBossRaid.h"
#include <assert.h>
#include <stdio.h>

/* Evento Queima: as datas do oficial (captura 20261121-115808) em Brasilia viram exatamente os unix do S2C 2012.
 * Raid dos Chefes Governantes: agenda do FieldBossRaid.enc (21:30, 120 s de espera, 1200 s de luta). */
int main(void) {
    assert(BurnEventParseTime("2026-11-20 00:00", -180) == 0x6AFFB7B0ULL);
    assert(BurnEventParseTime("2026-11-22 23:59", -180) + 59 == 0x6B03AC2FULL);
    assert(BurnEventParseTime("", -180) == 0 && BurnEventParseTime("2026-13-01 00:00", -180) == 0);
    assert(BurnEventIsActive(10, 20, 15) && !BurnEventIsActive(10, 20, 21) && !BurnEventIsActive(0, 20, 5));

    FieldBossRaidTime Night = { 21, 30, 120, 1200 };
    Int32 Start = 21 * 3600 + 30 * 60;
    assert(FieldBossRaidPhaseAt(&Night, Start) == FIELD_BOSS_RAID_ANNOUNCE);
    assert(FieldBossRaidPhaseAt(&Night, Start + 120) == FIELD_BOSS_RAID_SPAWN);
    assert(FieldBossRaidPhaseAt(&Night, Start + 120 + 1200) == FIELD_BOSS_RAID_END);
    assert(FieldBossRaidPhaseAt(&Night, Start + 1) == FIELD_BOSS_RAID_NONE);
    FieldBossRaidTime Late = { 23, 50, 120, 1200 }; /* termina depois da meia-noite */
    assert(FieldBossRaidPhaseAt(&Late, (23 * 3600 + 50 * 60 + 1320) % 86400) == FIELD_BOSS_RAID_END);
    puts("burn_event ok");
    return 0;
}
