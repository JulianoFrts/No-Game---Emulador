#include "Mileage.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "Notification.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
#include "MileageSession.h"

#define MILEAGE_PERIOD_MS 60000ULL
#define MILEAGE_REWARD 1ULL
#define MILEAGE_DAILY_CAP 1440ULL

static PGconn* MileageDB = NULL;
static Timestamp LastGlobalMileageCheck = 0;

Void ServerUpdateMileage(ServerContextRef Server) {
    Timestamp Now = GetMonotonicMilliseconds();
    if (LastGlobalMileageCheck == 0) {
        LastGlobalMileageCheck = Now;
        return;
    }

    Timestamp DeltaMs = Now - LastGlobalMileageCheck;
    if (DeltaMs < 1000) return;
    LastGlobalMileageCheck = Now;

    if (!Server || !Server->ClientSocket) return;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections,
            Index
        );
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client || Client->Account.AccountID <= 0 || Client->CharacterEntity.Serial == 0 || Client->ReturnToSelectionPending) {
            continue;
        }

        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character) continue;
        RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);
        if (!World) continue;

        // Elegibilidade:
        // 1. Personagem conectado e vivo (HP > 0), tanto em cidade quanto em mapa de caça
        Bool IsAlive = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] > 0;
        Bool Eligible = IsAlive;

        if (Eligible) {
            Client->MileageEligibleTotalMs += (UInt64)DeltaMs;
        }

        if (Client->MileageEligibleTotalMs >= Client->MileageLastCheckpointMs + MILEAGE_PERIOD_MS) {
            if (!EnsureMileageSessionId(Client->MileageSessionUUID)) {
                LogMessage(LOG_LEVEL_ERROR, "Mileage checkpoint deferred: failed to generate a session ID");
                continue;
            }
            if (MileageDB && PQstatus(MileageDB) != CONNECTION_OK) {
                PQfinish(MileageDB);
                MileageDB = NULL;
            }
            if (!MileageDB) {
                MileageDB = ServerOptionsConnectDatabase("cabal-mileage");
            }
            if (MileageDB && PQstatus(MileageDB) == CONNECTION_OK) {
                char AccountStr[16], TotalStr[32], IntervalStr[16], AwardStr[16], CapStr[16];
                snprintf(AccountStr, sizeof(AccountStr), "%d", Client->Account.AccountID);
                snprintf(TotalStr, sizeof(TotalStr), "%llu", (unsigned long long)Client->MileageEligibleTotalMs);
                snprintf(IntervalStr, sizeof(IntervalStr), "%llu", (unsigned long long)MILEAGE_PERIOD_MS);
                snprintf(AwardStr, sizeof(AwardStr), "%llu", (unsigned long long)MILEAGE_REWARD);
                snprintf(CapStr, sizeof(CapStr), "%llu", (unsigned long long)MILEAGE_DAILY_CAP);

                const char* Params[] = { AccountStr, Client->MileageSessionUUID, TotalStr, IntervalStr, AwardStr, CapStr };
                PGresult* Res = PQexecParams(
                    MileageDB,
                    "SELECT (res->>'credited')::bigint AS credited, (res->>'balance')::bigint AS balance FROM mileage_checkpoint($1::int, $2::uuid, $3::bigint, clock_timestamp(), $4::bigint, $5::bigint, $6::bigint) AS res",
                    6, NULL, Params, NULL, NULL, 0
                );

                if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK && PQntuples(Res) == 1) {
                    const char* CreditedVal = PQgetvalue(Res, 0, 0);
                    const char* BalanceVal = PQgetvalue(Res, 0, 1);
                    Int64 Credited = CreditedVal ? atoll(CreditedVal) : 0;
                    Int64 Balance = BalanceVal ? atoll(BalanceVal) : 0;

                    Client->MileageLastCheckpointMs = Client->MileageEligibleTotalMs;

                    if (Credited > 0) {
                        /* Sem aviso no chat (pedido do usuario): o ponto e creditado em silencio */
                        LogMessageFormat(LOG_LEVEL_INFO, "[MILEAGE] Account %d earned %lld mileage point (balance: %lld)",
                            Client->Account.AccountID, (long long)Credited, (long long)Balance);
                    }
                }
                if (Res) PQclear(Res);
            }
        }
    }
}
#else
Void ServerUpdateMileage(ServerContextRef Server) {
    (void)Server;
}
#endif
