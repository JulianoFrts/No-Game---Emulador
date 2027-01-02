#pragma once

/* Evento "Queima" (Efeito Queima Aplicado / Bonus Sinistro) do EP42. O AuthSvr manda o periodo e os bonus no S2C 2012 (tooltip do canal na tela de
 * servidores) e o WorldSvr aplica os mesmos bonus enquanto o periodo estiver ativo. Formato e ordem dos 7 bonus em
 * docs/QUEIMA_E_CANAL_DO_CHEFE_EP42.md (captura oficial 20261121-115808: 400 em EXP, AXP, WEXP e Drop, 20/11 00:00 a 22/11 23:59).
 * Datas na ini como "AAAA-MM-DD HH:MM" no fuso UtcOffsetMinutes (Brasilia = -180), ou RecurringWeekend = 1 (Sexta 00:00 ate Domingo 23:59). */

#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define BURN_EVENT_BEAD_ID 57

enum {
    BURN_EVENT_BONUS_EXP = 0,         /* 107 Bonus EXP */
    BURN_EVENT_BONUS_FORCEWING_EXP,   /* 141 Asa Arcana EXP */
    BURN_EVENT_BONUS_SKILL_EXP,       /* 77 Bonus Tecnica EXP */
    BURN_EVENT_BONUS_AXP,             /* 76 AXP Bonus */
    BURN_EVENT_BONUS_WEXP,            /* 140 WEXP */
    BURN_EVENT_BONUS_DROP,            /* 49 Aumento da Taxa de Drop */
    BURN_EVENT_BONUS_BOX_DROP,        /* 142 Taxa de Drop de Caixa */
    BURN_EVENT_BONUS_COUNT
};

#pragma pack(push, 1)
typedef struct {
    uint32_t Channel;  /* 0 no oficial */
    uint64_t Start;    /* unix UTC */
    uint64_t End;
    int32_t Bonus[BURN_EVENT_BONUS_COUNT];
} BurnEventRecord;
#pragma pack(pop)

_Static_assert(sizeof(BurnEventRecord) == 48, "S2C 2012 record");

/* "AAAA-MM-DD HH:MM" no fuso dado -> unix UTC; 0 se invalido */
static inline uint64_t BurnEventParseTime(const char* Text, int32_t UtcOffsetMinutes) {
    int Y, M, D, h = 0, m = 0;
    if (!Text || sscanf(Text, "%d-%d-%d %d:%d", &Y, &M, &D, &h, &m) < 3) return 0;
    if (Y < 1970 || M < 1 || M > 12 || D < 1 || D > 31 || h < 0 || h > 23 || m < 0 || m > 59) return 0;
    /* dias desde 1970-01-01 (algoritmo days_from_civil) */
    int y = Y - (M <= 2);
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153u * (unsigned)(M + (M > 2 ? -3 : 9)) + 2u) / 5u + (unsigned)D - 1u;
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    int64_t Days = (int64_t)era * 146097 + (int64_t)doe - 719468;
    int64_t Local = Days * 86400 + h * 3600 + m * 60;
    int64_t Utc = Local - (int64_t)UtcOffsetMinutes * 60;
    return Utc > 0 ? (uint64_t)Utc : 0;
}

static inline int BurnEventIsActive(uint64_t Start, uint64_t End, uint64_t Now) {
    return Start && End && Now >= Start && Now <= End;
}

/* Calcula o periodo de fim de semana (Sexta 00:00:00 ate Domingo 23:59:59) no fuso horario local */
static inline void BurnEventGetWeekendBounds(uint64_t Now, int32_t UtcOffsetMinutes, uint64_t* OutStart, uint64_t* OutEnd, int* OutActive) {
    int64_t LocalTime = (int64_t)Now + (int64_t)UtcOffsetMinutes * 60;
    time_t local_sec = (time_t)LocalTime;
    struct tm tm_val;
#ifdef _WIN32
    gmtime_s(&tm_val, &local_sec);
#else
    gmtime_r(&local_sec, &tm_val);
#endif
    int wday = tm_val.tm_wday; /* 0 = Domingo, 1 = Segunda, ..., 5 = Sexta, 6 = Sabado */
    int days_from_fri = 0;
    int is_weekend = (wday == 5 || wday == 6 || wday == 0);
    if (wday == 5) days_from_fri = 0;
    else if (wday == 6) days_from_fri = 1;
    else if (wday == 0) days_from_fri = 2;
    else days_from_fri = -(5 - wday);

    int64_t sec_into_day = (int64_t)tm_val.tm_hour * 3600 + tm_val.tm_min * 60 + tm_val.tm_sec;
    int64_t FriStartLocal = LocalTime - ((int64_t)days_from_fri * 86400 + sec_into_day);
    int64_t SunEndLocal = FriStartLocal + 3 * 86400 - 1;

    int64_t StartUtc = FriStartLocal - (int64_t)UtcOffsetMinutes * 60;
    int64_t EndUtc = SunEndLocal - (int64_t)UtcOffsetMinutes * 60;

    if (OutStart) *OutStart = StartUtc > 0 ? (uint64_t)StartUtc : 0;
    if (OutEnd) *OutEnd = EndUtc > 0 ? (uint64_t)EndUtc : 0;
    if (OutActive) *OutActive = is_weekend ? 1 : 0;
}

static inline void BurnEventGetSchedule(int Enabled, int RecurringWeekend, const char* StartText, const char* EndText,
    int32_t UtcOffsetMinutes, uint64_t Now, uint64_t* OutStart, uint64_t* OutEnd, int* OutActive) {
    if (!Enabled) {
        if (OutStart) *OutStart = 0;
        if (OutEnd) *OutEnd = 0;
        if (OutActive) *OutActive = 0;
        return;
    }
    if (RecurringWeekend) {
        int weekend_active = 0;
        uint64_t wStart = 0, wEnd = 0;
        BurnEventGetWeekendBounds(Now, UtcOffsetMinutes, &wStart, &wEnd, &weekend_active);
        if (weekend_active) {
            if (OutStart) *OutStart = wStart;
            if (OutEnd) *OutEnd = wEnd;
            if (OutActive) *OutActive = 1;
            return;
        }
    }
    uint64_t Start = BurnEventParseTime(StartText, UtcOffsetMinutes);
    uint64_t End = BurnEventParseTime(EndText, UtcOffsetMinutes);
    int date_active = BurnEventIsActive(Start, End, Now);
    if (date_active || !RecurringWeekend) {
        if (OutStart) *OutStart = Start;
        if (OutEnd) *OutEnd = End;
        if (OutActive) *OutActive = date_active;
        return;
    }
    if (OutStart) *OutStart = Start;
    if (OutEnd) *OutEnd = End;
    if (OutActive) *OutActive = 0;
}
