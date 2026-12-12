#pragma once

#include "Base.h"
#include "Server.h"

EXTERN_C_BEGIN

/* Raid dos Chefes Governantes (Field Boss Raid). So roda no canal com o bit 0x80000 no WorldType (icone de caveira na lista de
 * canais; oficial: canais 5 e 10). Dados do cliente EP42 (Data/FieldBossRaid.enc): horarios (09:30 e 21:30, 120 s de espera e
 * 1200 s de luta), 11 chefes (3420..3430) e a posicao de cada um nos mapas 4..12 e 22.
 * Feito aqui: agenda, aviso no chat, nascimento e saida dos chefes, log de quem matou.
 * Falta (precisa de captura oficial durante um raid): pontos por dano/classe, janela de ranking e recompensa por posicao
 * (tabelas BaseReward/RankReward/ClassPointRate do FieldBossRaid.scp do EP36). */
#define FIELD_BOSS_RAID_MAX_TIMES 16
#define FIELD_BOSS_RAID_MAX_BOSSES 32
#define FIELD_BOSS_RAID_MAX_PARTICIPANTS 64
#define FIELD_BOSS_RAID_DEFAULT_MIN_POINT 100

typedef struct {
    Int32 StartHour;
    Int32 StartMinute;
    Int32 WaitSeconds;
    Int32 DurationSeconds;
} FieldBossRaidTime;

typedef struct {
    Int32 WorldID;
    Int32 Species;
    Int32 X;
    Int32 Y;
    Int32 MobIndex; /* indice na MobTable do mundo (EntityIndex - 1); -1 se nao criado */
    Int64 MinPoint;
} FieldBossRaidBoss;

/* Proximo evento da agenda: 0 nada, 1 aviso (inicio da espera), 2 nascer, 3 sair. SecondsOfDay = hora local em segundos. */
enum { FIELD_BOSS_RAID_NONE = 0, FIELD_BOSS_RAID_ANNOUNCE = 1, FIELD_BOSS_RAID_SPAWN = 2, FIELD_BOSS_RAID_END = 3 };

static inline Int32 FieldBossRaidPhaseAt(const FieldBossRaidTime* Time, Int32 SecondsOfDay) {
    Int32 Start = Time->StartHour * 3600 + Time->StartMinute * 60;
    Int32 Spawn = Start + Time->WaitSeconds;
    Int32 End = Spawn + Time->DurationSeconds;
    if (SecondsOfDay == Start) return FIELD_BOSS_RAID_ANNOUNCE;
    if (SecondsOfDay == Spawn) return FIELD_BOSS_RAID_SPAWN;
    if (SecondsOfDay == End % 86400) return FIELD_BOSS_RAID_END;
    return FIELD_BOSS_RAID_NONE;
}

Int64 FieldBossRaidCalculatePoints(Int32 BattleStyleIndex, Int32 Damage);
Void FieldBossRaidResetState(Void);
Void FieldBossRaidConfigureBossForTest(Int32 WorldID, Int32 Species, Int32 MobIndex, Int64 MinPoint,
                                       UInt64 StartTime, UInt64 SpawnTime, UInt64 EndTime, UInt32 State);
/* Testes: adiciona um horario da agenda e fixa o "agora" (UTC, 0 = relogio real) */
Void FieldBossRaidConfigureTimeForTest(Int32 Hour, Int32 Minute, Int32 Wait, Int32 Duration);
Void FieldBossRaidSetNowForTest(Int64 Now);
Void FieldBossRaidOnCharacterEnterWorld(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character);
Void FieldBossRaidOnMobDamage(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character,
                              RTWorldRef World, RTMobRef Mob, Int32 Damage, Bool WasAlive);

/* Le o FieldBossRaid.enc e cria os chefes (sem nascer) nos mapas, so no canal de chefe. Chamar depois de carregar os mundos. */
Void FieldBossRaidLoad(ServerContextRef Server);
/* Uma vez por segundo: segue a agenda */
Void FieldBossRaidUpdate(ServerContextRef Server);

EXTERN_C_END
