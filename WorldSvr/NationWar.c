#include "NationWar.h"
#include "ClientProtocol.h"
#include "GMCommands.h"
#include "EventPass.h"
#include "NationReward.h"
#include "IPCProtocol.h"
#include "CoreLib/Archive.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Static_assert(sizeof(S2C_DATA_NFY_WAR_TIMER) == 10, "S2C 600 size");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_RETURN_TIMER) == 10, "S2C 599 size");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_ENTRY_NOTICE) == 23, "S2C 680 size");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_RESULT, Nations) == 40, "S2C 603 nations");
_Static_assert(offsetof(S2C_DATA_WAR_RESULT_NATION, Headquarters) == 132, "S2C 603 headquarters");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_RESULT) == 416, "S2C 603 size");

#define NATION_WAR_RESULT_SECONDS 30       /* resultado no campo antes de todos irem para o lobby */
#define NATION_WAR_REPORT_SECONDS 22        /* o cliente abre a janela "Reportar" 20 s depois do S2C 603 (var_msg 314); os premios vao em seguida */
#define NATION_WAR_CLOSING_SECONDS 300     /* lobby final antes de o canal fechar */
#define NATION_WAR_LEAVE_RETRY_SECONDS 15   /* quem nao pediu o lobby ate aqui reconecta a forca */
#define NATION_WAR_CLOSING_TIMER_MARGIN 5   /* com 4 s no contador o cliente toca a animacao de inicio da guerra (0x140940E24) */

#define NATION_WAR_RETURN_SECONDS 10        /* o cliente volta ao canal de origem faltando isto para o canal fechar */
#define NATION_WAR_RETURN_CLIENT_MARGIN 60  /* o cliente desconta isto do S2C 599 (0x141058A68) */

#define NATION_WAR_BASE_AREA 40            /* celulas em volta da entrada que ainda sao a base */
#define NATION_WAR_EXIT_WORLD_ID 30/* Central de Teletransporte */

static Bool NationWarWarpPosition(RTRuntimeRef Runtime, Int32 WorldID, Bool GPSOnly, UInt8 Nation, Int32* OutX, Int32* OutY);

static NationWarTime WarTimes[NATION_WAR_MAX_TIMES];
static Int32 WarTimeCount = 0;
static NationWarChannel WarChannels[NATION_WAR_MAX_CHANNELS];
static Int32 WarChannelCount = 0;
static Int32 WarOwnChannel = -1;    /* indice deste WorldSvr em WarChannels, -1 = canal comum */
static Bool WarLoaded = false;      /* agenda valida e este WorldSvr e um canal de guerra */
static Int32 WarPhase = -1;         /* ultima fase vista pelo Update (-1 = ainda nao calculada) */
static Int64 WarForcedStart = 0;    /* !war start: inicio do lobby forcado (epoch UTC), 0 = so a agenda */
static Int64 WarSuppressedUntil = 0; /* !war stop durante um horario da agenda: fica fechado ate o fim daquela janela */
static Int32 WarEnding = 0;          /* 0, NATION_WAR_PHASE_RESULT ou NATION_WAR_PHASE_CLOSING */
static Int64 WarEndingAt = 0;        /* quando a etapa acima acaba */
static Int32 WarClosingSeen = 0;     /* segundos que faltavam na ultima volta do lobby final */
static Bool WarStopped = false;      /* !war stop: fecha na hora, sem as etapas do fim */
static Int32 WarRewardMinute = -1;   /* [NationWar] RewardTime: guerra extra de domingo, em minutos do dia; -1 = nao ha */
static Bool WarDecidesReward = false; /* a guerra em andamento e a de domingo: o resultado vale a Recompensa da Nacao */
static Int64 WarTestNow = 0;
/* Taxa de entrada por warmap_id (War.enc cabal_war.war.war_map entry_expenses) e quem ja pagou na guerra atual (deste canal) */
#define NATION_WAR_MAX_WARMAPS 64
#define NATION_WAR_MAX_PAID 1024
static Int64 WarMapFees[NATION_WAR_MAX_WARMAPS];
static Int32 WarPaid[NATION_WAR_MAX_PAID];
static Int32 WarPaidCount = 0;
/* Quem ja contou a participacao desta guerra na missao do EventPass */
static Int32 WarCounted[NATION_WAR_MAX_PAID];
static Int32 WarCountedCount = 0;
/* Estado da guerra visto pelos canais comuns (avisos do Master): para o icone de entrada (S2C 680) de quem entra depois */
static Bool WarRemoteOpen = false;
static UInt8 WarRemoteWorldID = 0;
/* Aviso pendente para quem foi mandado para fora (mostrado no NationWarOnCharacterEnterWorld) */
static Int32 WarRefusedCharacterID = 0;
static Char WarRefusedText[192];

Void NationWarSetNowForTest(Int64 Now) {
    WarTestNow = Now;
}

Void NationWarResetState(Void) {
    memset(WarTimes, 0, sizeof(WarTimes));
    WarTimeCount = 0;
    memset(WarChannels, 0, sizeof(WarChannels));
    WarChannelCount = 0;
    WarOwnChannel = -1;
    WarLoaded = false;
    WarPhase = -1;
    WarForcedStart = 0;
    WarSuppressedUntil = 0;
    WarEnding = 0;
    WarEndingAt = 0;
    WarStopped = false;
    WarRewardMinute = -1;
    WarDecidesReward = false;
    memset(WarMapFees, 0, sizeof(WarMapFees));
    WarPaidCount = 0;
    WarCountedCount = 0;
    WarRefusedCharacterID = 0;
    WarRemoteOpen = false;
    WarRemoteWorldID = 0;
}

static Int64 NationWarNow(Void) {
    return WarTestNow ? WarTestNow : (Int64)time(NULL);
}

Int32 NationWarPhaseAt(
    const NationWarTime* Times,
    Int32 TimeCount,
    Int32 LobbySeconds,
    Int32 WarSeconds,
    Int32 SecondsOfDay,
    Int32* OutRemainingSeconds
) {
    Int32 Phase = NATION_WAR_PHASE_IDLE;
    Int32 Remaining = 0;
    Int32 BestSinceStart = 86400;
    Int32 NextStart = 86400;
    for (Int32 Index = 0; Index < TimeCount; Index++) {
        Int32 Start = Times[Index].StartMinuteOfDay * 60;
        Int32 SinceStart = ((SecondsOfDay - Start) % 86400 + 86400) % 86400;
        if (SinceStart < LobbySeconds + WarSeconds) {
            /* Dentro da janela deste horario: vale o inicio mais recente */
            if (SinceStart < BestSinceStart) {
                BestSinceStart = SinceStart;
                if (SinceStart < LobbySeconds) {
                    Phase = NATION_WAR_PHASE_LOBBY;
                    Remaining = LobbySeconds - SinceStart;
                } else {
                    Phase = NATION_WAR_PHASE_WAR;
                    Remaining = LobbySeconds + WarSeconds - SinceStart;
                }
            }
        } else {
            Int32 Until = 86400 - SinceStart;
            if (Until < NextStart) NextStart = Until;
        }
    }
    if (Phase == NATION_WAR_PHASE_IDLE) Remaining = TimeCount > 0 ? NextStart : 0;
    if (OutRemainingSeconds) *OutRemainingSeconds = Remaining;
    return Phase;
}

Int32 NationWarParseTimes(const Char* Text, NationWarTime* Times, Int32 MaxCount) {
    Int32 Count = 0;
    const Char* Cursor = Text;
    while (Cursor && *Cursor && Count < MaxCount) {
        Int32 Hour = -1, Minute = -1, Used = 0;
        while (*Cursor == ' ' || *Cursor == ',' || *Cursor == ';') Cursor++;
        if (!*Cursor) break;
        if (sscanf(Cursor, "%d:%d%n", &Hour, &Minute, &Used) == 2 && Hour >= 0 && Hour <= 23 && Minute >= 0 && Minute <= 59) {
            Int32 Value = Hour * 60 + Minute;
            Int32 Slot = Count;
            Bool Duplicate = false;
            for (Int32 Index = 0; Index < Count; Index++) if (Times[Index].StartMinuteOfDay == Value) Duplicate = true;
            if (!Duplicate) {
                while (Slot > 0 && Times[Slot - 1].StartMinuteOfDay > Value) {
                    Times[Slot] = Times[Slot - 1];
                    Slot--;
                }
                Times[Slot].StartMinuteOfDay = Value;
                Count++;
            }
            Cursor += Used;
        } else {
            /* Entrada invalida: pula ate a proxima virgula */
            while (*Cursor && *Cursor != ',' && *Cursor != ';') Cursor++;
        }
    }
    return Count;
}

Int32 NationWarParseChannels(const Char* Text, NationWarChannel* Channels, Int32 MaxCount) {
    Int32 Count = 0;
    const Char* Cursor = Text;
    while (Cursor && *Cursor && Count < MaxCount) {
        Int32 WorldID = 0, WarMapID = 0, MinLevel = 0, MaxLevel = 0, Used = 0;
        while (*Cursor == ' ' || *Cursor == ',' || *Cursor == ';') Cursor++;
        if (!*Cursor) break;
        if (sscanf(Cursor, "%d:%d:%d:%d%n", &WorldID, &WarMapID, &MinLevel, &MaxLevel, &Used) == 4 &&
            WorldID >= 1 && WorldID <= 255 && WarMapID >= 1 && WarMapID <= 255 &&
            MinLevel >= 1 && MinLevel <= MaxLevel && MaxLevel <= 255) {
            Bool Duplicate = false;
            for (Int32 Index = 0; Index < Count; Index++) if (Channels[Index].WorldID == WorldID) Duplicate = true;
            if (!Duplicate) Channels[Count++] = (NationWarChannel){ WorldID, WarMapID, MinLevel, MaxLevel };
            Cursor += Used;
        } else {
            while (*Cursor && *Cursor != ',' && *Cursor != ';') Cursor++;
        }
    }
    return Count;
}

static Bool NationWarIsSunday(Int64 Local) {
    return ((Local / 86400) % 7 + 4) % 7 == 0; /* 01/01/1970 foi quinta-feira */
}

/* Agenda do dia com a guerra extra de domingo. Local = segundos da hora local. */
static Int32 NationWarScheduleAt(Int64 Local, Int32 Lobby, Int32 War, Int32* OutRemaining) {
    NationWarTime Times[NATION_WAR_MAX_TIMES + 1];
    Int32 Count = WarTimeCount;
    memcpy(Times, WarTimes, sizeof(WarTimes));
    if (WarRewardMinute >= 0 && NationWarIsSunday(Local)) Times[Count++].StartMinuteOfDay = WarRewardMinute;
    return NationWarPhaseAt(Times, Count, Lobby, War, (Int32)(((Local % 86400) + 86400) % 86400), OutRemaining);
}

/* A guerra da agenda em andamento agora e a de domingo? A aberta com !war start nunca e. */
static Bool NationWarIsRewardWar(ServerContextRef Server) {
    if (WarRewardMinute < 0 || WarForcedStart) return false;
    Int64 Local = NationWarNow() + (Int64)Server->Config->NationWar.UtcOffsetMinutes * 60;
    if (!NationWarIsSunday(Local)) return false;
    Int32 Since = (Int32)(Local % 86400) - WarRewardMinute * 60;
    return Since >= 0 && Since < MAX(60, Server->Config->NationWar.LobbySeconds) + MAX(60, Server->Config->NationWar.WarSeconds);
}

static Int32 NationWarCurrentPhase(ServerContextRef Server, Int32* OutRemaining) {
    Int64 Now = NationWarNow();
    if (WarEnding) {
        if (OutRemaining) *OutRemaining = WarEndingAt > Now ? (Int32)(WarEndingAt - Now) : 0;
        return WarEnding;
    }
    Int32 Lobby = MAX(60, Server->Config->NationWar.LobbySeconds);
    Int32 War = MAX(60, Server->Config->NationWar.WarSeconds);
    if (WarForcedStart) {
        Int64 Since = Now - WarForcedStart;
        if (Since >= 0 && Since < Lobby + War) {
            Int32 Phase = Since < Lobby ? NATION_WAR_PHASE_LOBBY : NATION_WAR_PHASE_WAR;
            if (OutRemaining) *OutRemaining = (Int32)(Phase == NATION_WAR_PHASE_LOBBY ? Lobby - Since : Lobby + War - Since);
            return Phase;
        }
        WarForcedStart = 0;
    }
    Int64 Offset = (Int64)Server->Config->NationWar.UtcOffsetMinutes * 60;
    if (WarSuppressedUntil) {
        if (Now < WarSuppressedUntil) {
            /* Fechado pelo !war stop: o contador aponta para o proximo horario depois do fim desta janela */
            Int64 Local = WarSuppressedUntil + Offset;
            Int32 Next = 0;
            NationWarScheduleAt(Local, Lobby, War, &Next);
            if (OutRemaining) *OutRemaining = (Int32)(WarSuppressedUntil - Now) + Next;
            return NATION_WAR_PHASE_IDLE;
        }
        WarSuppressedUntil = 0;
    }
    return NationWarScheduleAt(Now + Offset, Lobby, War, OutRemaining);
}

/* O contador do S2C 600 e do 142 +12 e o do lobby. Com ele acima de zero o cliente acha que a guerra nao comecou e esconde a posicao no
 * ranking (sub_1405F7AC4); o tempo da batalha vai so no 142 +21. */
static Int32 NationWarLobbySeconds(Int32 Phase, Int32 Remaining) {
    if (Phase == NATION_WAR_PHASE_WAR || Phase == NATION_WAR_PHASE_RESULT) return 0;
    if (Phase == NATION_WAR_PHASE_CLOSING && Remaining <= NATION_WAR_CLOSING_TIMER_MARGIN) return 0;
    return Remaining;
}

static Void NationWarSendTimer(ServerContextRef Server, ClientContextRef Client, Int32 Remaining) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return;
    S2C_DATA_NFY_WAR_TIMER* Packet = PacketInit(S2C_DATA_NFY_WAR_TIMER);
    Packet->Command = S2C_NFY_WAR_TIMER;
    Packet->RemainingSeconds = MAX(0, Remaining);
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Bool NationWarSendReturnTimer(ServerContextRef Server, ClientContextRef Client) {
    if (!WarLoaded || WarEnding != NATION_WAR_PHASE_CLOSING || !Server || !Server->ClientSocket || !Client || !Client->Connection ||
        (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return false;
    Int32 Remaining = 0;
    NationWarCurrentPhase(Server, &Remaining);
    S2C_DATA_NFY_WAR_RETURN_TIMER* Packet = PacketInit(S2C_DATA_NFY_WAR_RETURN_TIMER);
    Packet->Command = S2C_NFY_WAR_RETURN_TIMER;
    Packet->Seconds = Remaining - NATION_WAR_RETURN_SECONDS + NATION_WAR_RETURN_CLIENT_MARGIN;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
    return true;
}

Void NationWarSendReturn(ServerContextRef Server, ClientContextRef Client) {
    Timestamp Now = GetMonotonicMilliseconds();
    if (!Client || Now < Client->WarReturnNextSend) return;
    /* O prazo antes da lista: com a lista e o prazo vencido ele trocaria de canal na hora */
    if (!NationWarSendReturnTimer(Server, Client)) return;
    Client->WarReturnNextSend = Now + 1000;
    ServerSendChannelList(Server, Server->ClientSocket, Client->Connection);
}

static Void NationWarSendEntryNotice(ServerContextRef Server, ClientContextRef Client, UInt8 WorldID, Bool Open) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return;
    S2C_DATA_NFY_WAR_ENTRY_NOTICE* Packet = PacketInit(S2C_DATA_NFY_WAR_ENTRY_NOTICE);
    Packet->Command = S2C_NFY_WAR_ENTRY_NOTICE;
    Packet->WorldID = WorldID;
    Packet->Open = Open ? 1 : 0;
    Packet->Fee = (UInt64)MAX(0, NationWarEntryFee(WorldID));
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Void NationWarBroadcastTimer(ServerContextRef Server, Int32 Remaining) {
    if (!Server || !Server->ClientSocket) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->CharacterEntity.Serial) continue;
        NationWarSendTimer(Server, Client, Remaining);
    }
}

static Void NationWarSendToMaster(ServerContextRef Server, UInt8 Type, UInt8 Action, Int32 Remaining) {
    if (!Server || !Server->MasterSocket || !(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED)) return;
    IPC_DATA_WORLD_NATION_WAR* Packet = PacketInit(IPC_DATA_WORLD_NATION_WAR);
    Packet->Command = IPC_WORLD_NATION_WAR;
    Packet->Type = Type;
    Packet->Action = Action;
    Packet->Hidden = Server->ChannelHidden;
    Packet->SourceWorldID = Server->Config->WorldSvr.WorldID;
    Packet->Remaining = Remaining;
    SocketSendAll(Server->MasterSocket, Packet);
}

Void NationWarLoad(ServerContextRef Server) {
    NationWarResetState();
    if (Server) {
        Server->ChannelMinLevel = 0;
        Server->ChannelLevelRange = 0;
        Server->ChannelWarMapID = 0;
        Server->ChannelHidden = 0;
    }
    if (!Server || !Server->Config || !Server->Config->NationWar.Enabled) return;
    WarTimeCount = NationWarParseTimes(Server->Config->NationWar.Times, WarTimes, NATION_WAR_MAX_TIMES);
    /* Horario extra para teste ([NationWar] TestTime = "HH:MM") */
    if (Server->Config->NationWar.TestTime[0] && WarTimeCount < NATION_WAR_MAX_TIMES) {
        NationWarTime Extra[1];
        if (NationWarParseTimes(Server->Config->NationWar.TestTime, Extra, 1) == 1) {
            Char Joined[NATION_WAR_MAX_TIMES * 6 + 8];
            Int32 Length = 0;
            for (Int32 Index = 0; Index < WarTimeCount; Index++) {
                Length += snprintf(Joined + Length, sizeof(Joined) - Length, "%02d:%02d,",
                    WarTimes[Index].StartMinuteOfDay / 60, WarTimes[Index].StartMinuteOfDay % 60);
            }
            snprintf(Joined + Length, sizeof(Joined) - Length, "%s", Server->Config->NationWar.TestTime);
            WarTimeCount = NationWarParseTimes(Joined, WarTimes, NATION_WAR_MAX_TIMES);
        }
    }
    NationWarTime Reward[1];
    if (NationWarParseTimes(Server->Config->NationWar.RewardTime, Reward, 1) == 1) WarRewardMinute = Reward[0].StartMinuteOfDay;
    WarChannelCount = NationWarParseChannels(Server->Config->NationWar.Channels, WarChannels, NATION_WAR_MAX_CHANNELS);
    for (Int32 Index = 0; Index < WarChannelCount; Index++) {
        if (WarChannels[Index].WorldID == Server->Config->WorldSvr.WorldID) WarOwnChannel = Index;
    }
    /* Taxas de entrada do War.enc (todos os canais: o pedido de entrada e checado no canal de origem) */
    {
        Char Path[MAX_PATH];
        PathCombine(Server->Config->WorldSvr.RuntimeDataPath, "War.enc", Path);
        Archive Data;
        if (ArchiveLoadFromFileEncrypted(&Data, Path, true)) {
            Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "cabal_war.war");
            for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "war_map") : NULL;
                Row; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
                Int32 WarMapID = 0;
                Int64 Fee = 0;
                if (ParseAttributeInt32(&Data, Row->Index, "warmap_id", &WarMapID) && WarMapID > 0 && WarMapID < NATION_WAR_MAX_WARMAPS &&
                    ParseAttributeInt64(&Data, Row->Index, "entry_expenses", &Fee) && Fee >= 0) WarMapFees[WarMapID] = Fee;
            }
        } else {
            LogMessageFormat(LOG_LEVEL_WARNING, "NATION_WAR: %s not readable, entry is free", Path);
        }
        ArchiveUnload(&Data);
    }
    WarLoaded = WarTimeCount > 0 && WarOwnChannel >= 0;
    if (WarOwnChannel >= 0) {
        /* Faixa e warmap anunciados ao Master (IPC REQCONNECT) e dali para a lista de canais do cliente */
        const NationWarChannel* Own = &WarChannels[WarOwnChannel];
        Server->ChannelMinLevel = (UInt8)Own->MinLevel;
        Server->ChannelLevelRange = (UInt8)(Own->MaxLevel - Own->MinLevel);
        Server->ChannelWarMapID = (UInt8)Own->WarMapID;
        /* Fora do horario o canal conecta ao Master escondido (REQCONNECT Hidden) para receber o !war start de outros canais */
        Server->ChannelHidden = WarLoaded && NationWarCurrentPhase(Server, NULL) == NATION_WAR_PHASE_IDLE ? 1 : 0;
    }
    if (WarLoaded) NationWarFieldLoad(Server, WarChannels[WarOwnChannel].WarMapID, Server->Config->NationWar.EntryWorldID);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR loaded: times=%d channels=%d this_channel=%d war_channel=%d warmap=%d level=%d-%d",
        WarTimeCount, WarChannelCount, Server->Config->WorldSvr.WorldID, (Int32)WarLoaded,
        WarOwnChannel >= 0 ? WarChannels[WarOwnChannel].WarMapID : 0,
        WarOwnChannel >= 0 ? WarChannels[WarOwnChannel].MinLevel : 0,
        WarOwnChannel >= 0 ? WarChannels[WarOwnChannel].MaxLevel : 0);
}

/* EventPass "Participar de Missao de Guerra": uma vez por guerra, com o personagem no mapa da batalha */
static Void NationWarCountParticipants(ServerContextRef Server) {
    if (!Server->OnEventPassMission || !Server->ClientSocket || !Server->Runtime) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->CharacterEntity.Serial || !Client->EventPassMissionsLoaded ||
            (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character || (Character->Nation != 1 && Character->Nation != 2) ||
            Character->Info.Position.WorldID != Server->Config->NationWar.EntryWorldID) continue;
        Bool Counted = WarCountedCount >= NATION_WAR_MAX_PAID;
        for (Int32 Seen = 0; Seen < WarCountedCount && !Counted; Seen++) Counted = WarCounted[Seen] == Client->CharacterDatabaseID;
        if (Counted) continue;
        WarCounted[WarCountedCount++] = Client->CharacterDatabaseID;
        EventPassCount(Server, Client, EVENT_PASS_MISSION_NATION_WAR, 0, 1);
    }
}

/* Fecha a guerra ou o lobby aberto agora; o horario da agenda em andamento fica fechado ate o fim dele */
static Void NationWarCloseWindow(ServerContextRef Server) {
    WarForcedStart = 0;
    Int32 Remaining = 0;
    if (NationWarCurrentPhase(Server, &Remaining) != NATION_WAR_PHASE_IDLE) WarSuppressedUntil = NationWarNow() + Remaining;
}

static ClientContextRef NationWarClientAt(ServerContextRef Server, Int32 Index) {
    SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    if (!Client || !Client->Connection || !Client->CharacterEntity.Serial ||
        (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return NULL;
    return Client;
}

/* Fim da guerra (tempo esgotado, ou Called = uma nacao ficou sem nenhum ponto): o campo para e todos veem o resultado por
 * NATION_WAR_RESULT_SECONDS; dali vao para o lobby, que fecha NATION_WAR_CLOSING_SECONDS depois. Winner 0 = empate. */
static Void NationWarBeginEnding(ServerContextRef Server, UInt8 Winner, Bool Called, Int64 Now) {
    Int32 Capella = NationWarFieldScore(1), Procyon = NationWarFieldScore(2);
    NationWarRosterUpdate(Server); /* os pontos do ultimo segundo, com o campo ainda ativo */
    NationWarSummary Summary[2];
    for (Int32 Index = 0; Index < 2; Index++) NationWarFieldSummary((UInt8)(Index + 1), &Summary[Index]);
    NationWarFieldStop(Server);
    NationWarCloseWindow(Server); /* antes de WarEnding: olha a agenda */
    WarEnding = NATION_WAR_PHASE_RESULT;
    WarEndingAt = Now + NATION_WAR_RESULT_SECONDS;

    /* Nada da guerra vai como [Sistema] no chat (pedido do usuario): o cliente ja mostra placar, donos e resultado */
    for (Int32 Index = 0; Winner && Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
        /* no empate o cliente nao tem animacao: mostraria derrota para os dois */
        ClientContextRef Client = NationWarClientAt(Server, Index);
        if (!Client) continue;
        S2C_DATA_NFY_WAR_RESULT* Packet = PacketInit(S2C_DATA_NFY_WAR_RESULT);
        Packet->Command = S2C_NFY_WAR_RESULT;
        Packet->WinnerNation = Winner;
        Packet->RegularEnd = Called ? 0 : 1;
        for (Int32 Nation = 0; Nation < 2; Nation++) {
            S2C_DATA_WAR_RESULT_NATION* Row = &Packet->Nations[Nation];
            Row->Score = Summary[Nation].Score;
            Row->Expense = NationWarRosterNationExpense((UInt8)(Nation + 1));
            Row->Headquarters = Summary[Nation].Headquarters;
            Row->Fortresses = Summary[Nation].Fortresses;
            Row->TowersDestroyed = Summary[Nation].TowersDestroyed;
            Row->GuardiansDestroyed = Summary[Nation].GuardiansDestroyed;
            Row->EnemiesDefeated = Summary[Nation].EnemiesDefeated;
            Row->TowersLeft = Summary[Nation].TowersLeft;
        }
        SocketSend(Server->ClientSocket, Client->Connection, Packet);
    }
    NationWarRosterReward(Server, Winner, NationWarEntryFee(Server->Config->WorldSvr.WorldID));
    if (WarDecidesReward && Winner) NationRewardGrant(Server, Winner, WarChannels[WarOwnChannel].WarMapID);
    WarDecidesReward = false;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR ended: winner=%u called=%d Capella=%d Procyon=%d", (UInt32)Winner, (Int32)Called,
        Capella, Procyon);
}

/* Quem ainda esta no campo. Force: o cliente nao respondeu ao 617, reconecta no proprio canal (a entrada cai no lobby) */
static Void NationWarLeaveField(ServerContextRef Server, Bool Force) {
    Int32 Count = 0;
    for (Int32 Index = 0; Server->ClientSocket && Server->Runtime && Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = NationWarClientAt(Server, Index);
        RTCharacterRef Character = Client ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
        if (!Character || Character->Info.Position.WorldID != Server->Config->NationWar.EntryWorldID) continue;
        Count++;
        if (Force) {
            NationWarWarpClient(Server, Client, Character, Server->Config->NationWar.LobbyWorldID, 0, 0);
            continue;
        }
        NationWarSendReturnTimer(Server, Client); /* antes de o lobby abrir a janela que confere o prazo */
        S2C_DATA_NFY_WAR_LEAVE_FIELD* Packet = PacketInit(S2C_DATA_NFY_WAR_LEAVE_FIELD);
        Packet->Command = S2C_NFY_WAR_LEAVE_FIELD;
        SocketSend(Server->ClientSocket, Client->Connection, Packet);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR leave field: players=%d force=%d", Count, (Int32)Force);
}

/* Uma vez por segundo, depois do fim da guerra */
static Void NationWarUpdateEnding(ServerContextRef Server, Int64 Now) {
    Int32 Remaining = WarEndingAt > Now ? (Int32)(WarEndingAt - Now) : 0;
    if (WarEnding == NATION_WAR_PHASE_RESULT) {
        if (Remaining <= NATION_WAR_RESULT_SECONDS - NATION_WAR_REPORT_SECONDS) NationWarRosterMailRewards(Server);
        if (Remaining > 0) return;
        Int32 LobbyWorldID = Server->Config->NationWar.LobbyWorldID;
        if (LobbyWorldID <= 0 || !Server->Runtime || !RTRuntimeGetWorldByID(Server->Runtime, LobbyWorldID)) {
            WarEnding = 0; /* sem mapa de lobby: fecha aqui */
            return;
        }
        WarEnding = NATION_WAR_PHASE_CLOSING;
        WarEndingAt = Now + NATION_WAR_CLOSING_SECONDS;
        WarClosingSeen = NATION_WAR_CLOSING_SECONDS;
        NationWarLeaveField(Server, false);
        return;
    }
    /* Pela passagem, nao pelo valor exato: o servidor pode pular um segundo */
    Int32 Previous = WarClosingSeen;
    WarClosingSeen = Remaining;
    const Int32 Retry = NATION_WAR_CLOSING_SECONDS - NATION_WAR_LEAVE_RETRY_SECONDS;
    if (Previous > Retry && Remaining <= Retry) NationWarLeaveField(Server, true);
    if (Previous > NATION_WAR_CLOSING_TIMER_MARGIN && Remaining <= NATION_WAR_CLOSING_TIMER_MARGIN) NationWarBroadcastTimer(Server, 0);
    if (Remaining == 0) WarEnding = 0;
}

Bool NationWarWarpToLobby(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!WarLoaded || !WarEnding || !Server || !Server->Runtime || !Client || !Character ||
        Character->Info.Position.WorldID != Server->Config->NationWar.EntryWorldID) return false;
    Int32 LobbyWorldID = Server->Config->NationWar.LobbyWorldID, X = 0, Y = 0;
    RTWorldRef Lobby = LobbyWorldID > 0 ? RTRuntimeGetWorldByID(Server->Runtime, LobbyWorldID) : NULL;
    if (!Lobby || !NationWarWarpPosition(Server->Runtime, LobbyWorldID, true, Character->Nation, &X, &Y)) return false;
    if (!RTCharacterIsAlive(Server->Runtime, Character)) {
        /* Morto no fim da guerra: o cliente se levanta sozinho ao carregar o lobby (0x140508E50), sem o pedido da ressurreicao */
        if (!RTCharacterReviveInPlace(Server->Runtime, Character, 100, false)) return false;
        Character->RevivedInPlace = false;
        Character->ReviveBroadcastPending = false;
    }
    Bool Warped = RTRuntimeWarpCharacterDirect(Server->Runtime, Client->CharacterEntity, Lobby, X, Y, true);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR back to the lobby: character=%d nation=%u warped=%d position=(%d,%d)",
        Client->CharacterDatabaseID, (UInt32)Character->Nation, (Int32)Warped, Character->Info.Position.X, Character->Info.Position.Y);
    return Warped;
}

Void NationWarUpdate(ServerContextRef Server) {
    static Int64 LastSecond = -1;
    if (!WarLoaded) return;
    /* Os bots andam e lutam entre um segundo e outro. Nunca na guerra de domingo que decide a Recompensa da Nacao (regra do usuario). */
    NationWarBotsUpdate(Server, WarPhase == NATION_WAR_PHASE_WAR && !WarDecidesReward, WarChannels[WarOwnChannel].MaxLevel);
    Int64 Now = NationWarNow();
    if (Now == LastSecond) return;
    LastSecond = Now;

    Int32 Remaining = 0;
    if (WarEnding) NationWarUpdateEnding(Server, Now);
    Int32 Phase = NationWarCurrentPhase(Server, &Remaining);
    if (Phase == NATION_WAR_PHASE_WAR) {
        NationWarFieldUpdate(Server, Now);
        NationWarCountParticipants(Server);
        UInt8 Winner = NationWarFieldCalledWinner();
        if (Winner) {
            NationWarBeginEnding(Server, Winner, true, Now);
            Phase = NationWarCurrentPhase(Server, &Remaining);
        }
    } else if (WarPhase == NATION_WAR_PHASE_WAR && Phase == NATION_WAR_PHASE_IDLE && !WarStopped) {
        Int32 Capella = NationWarFieldScore(1), Procyon = NationWarFieldScore(2);
        NationWarBeginEnding(Server, Capella == Procyon ? 0 : Capella > Procyon ? 1 : 2, false, Now);
        Phase = NationWarCurrentPhase(Server, &Remaining);
    }
    WarStopped = false;
    if (Phase != NATION_WAR_PHASE_IDLE) NationWarRosterUpdate(Server);
    if (Phase == WarPhase) return;
    if (Phase != NATION_WAR_PHASE_WAR) WarCountedCount = 0;
    Bool FirstTick = WarPhase == -1;
    Bool WasOpen = WarPhase > NATION_WAR_PHASE_IDLE; /* lobby, guerra ou as etapas do fim */
    Bool Aborted = WarPhase == NATION_WAR_PHASE_WAR && Phase == NATION_WAR_PHASE_IDLE; /* !war stop no meio da guerra */
    WarPhase = Phase;
    /* So o timer: as mudancas de fase nao geram mensagem [Sistema] no chat */
    NationWarBroadcastTimer(Server, NationWarLobbySeconds(Phase, Remaining));
    if (Phase == NATION_WAR_PHASE_IDLE) {
        WarPaidCount = 0; /* nova guerra, nova taxa */
        NationWarRosterMailRewards(Server); /* o que faltou enviar */
        NationWarRosterClear();
    }
    if (Phase == NATION_WAR_PHASE_WAR) {
        NationWarRosterReset();
        WarDecidesReward = NationWarIsRewardWar(Server);
    }
    /* Campo de batalha: fortalezas nascem no inicio da guerra e somem no fim (com o resultado) */
    if (Phase == NATION_WAR_PHASE_WAR) NationWarFieldStart(Server);
    if (Aborted) NationWarFieldStop(Server);
    /* Fechou: tira quem estiver no canal (volta para a selecao de servidor) */
    if (Phase == NATION_WAR_PHASE_IDLE && WasOpen && Server->ClientSocket) {
        Int32 Kicked = 0;
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            if (!Connection || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
            SocketDisconnect(Server->ClientSocket, Connection);
            Kicked++;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR channel closed: %d player(s) disconnected", Kicked);
    }
    /* Inicio da guerra: quem esta no lobby reconecta no proprio canal e entra no mapa da guerra, na base da nacao */
    if (Phase == NATION_WAR_PHASE_WAR && Server->ClientSocket && Server->Runtime && Server->Config->NationWar.LobbyWorldID > 0) {
        Int32 Moved = 0;
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
            if (!Client || !Client->CharacterEntity.Serial || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
            RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
            if (!Character || Character->Info.Position.WorldID != Server->Config->NationWar.LobbyWorldID) continue;
            Int32 X = 0, Y = 0;
            if (!NationWarWarpPosition(Server->Runtime, Server->Config->NationWar.EntryWorldID, true, Character->Nation, &X, &Y)) continue;
            if (NationWarWarpClient(Server, Client, Character, Server->Config->NationWar.EntryWorldID, X, Y)) Moved++;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR war started: %d player(s) moved from the lobby to the war map", Moved);
    }
    /* Entra/sai da lista de canais sem desconectar do Master */
    Bool Joinable = Phase == NATION_WAR_PHASE_LOBBY || Phase == NATION_WAR_PHASE_WAR;
    Server->ChannelHidden = Joinable ? 0 : 1;
    NationWarSendToMaster(Server, IPC_NATION_WAR_STATE, 0, 0);
    /* Icone de entrada em todos os canais (pelo Master). So o primeiro canal de guerra da lista avisa, para nao repetir. */
    if (!FirstTick && WarOwnChannel == 0 && (Phase != NATION_WAR_PHASE_IDLE || WasOpen)) {
        NationWarSendToMaster(Server, IPC_NATION_WAR_NOTICE, (UInt8)(Joinable ? Phase : NATION_WAR_PHASE_IDLE), Remaining);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR phase=%d remaining=%d forced=%d", Phase, Remaining, WarForcedStart ? 1 : 0);
}

Void NationWarApplyNotice(ServerContextRef Server, UInt8 Phase, Int32 Remaining, UInt8 SourceWorldID) {
    if (!Server || !Server->Config || !Server->Config->NationWar.Enabled || Phase > NATION_WAR_PHASE_WAR) return;
    if (WarLoaded) return; /* canal de guerra: nao precisa do icone de entrada */
    /* Icone de entrada (S2C 680) para todos deste canal: aberto no lobby e na guerra, fechado no fim */
    WarRemoteOpen = Phase != NATION_WAR_PHASE_IDLE;
    WarRemoteWorldID = SourceWorldID;
    for (Int32 Index = 0; Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->CharacterEntity.Serial) continue;
        NationWarSendEntryNotice(Server, Client, SourceWorldID, WarRemoteOpen);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR notice from world %u: phase=%u remaining=%d", (UInt32)SourceWorldID, (UInt32)Phase, Remaining);
}

Void NationWarApplyCommand(ServerContextRef Server, UInt8 Action) {
    if (!WarLoaded) return;
    if (Action == IPC_NATION_WAR_ACTION_BOTS_ON || Action == IPC_NATION_WAR_ACTION_BOTS_OFF) {
        NationWarBotsEnable(Action == IPC_NATION_WAR_ACTION_BOTS_ON);
        return;
    }
    if (Action == IPC_NATION_WAR_ACTION_START || Action == IPC_NATION_WAR_ACTION_STOP) {
        if (WarEnding) NationWarRosterMailRewards(Server);
        WarEnding = 0;
    }
    WarStopped = Action == IPC_NATION_WAR_ACTION_STOP;
    if (Action == IPC_NATION_WAR_ACTION_START) {
        WarSuppressedUntil = 0;
        WarForcedStart = NationWarNow();
        WarPhase = -2; /* ja no lobby a fase nao muda: forca o aviso na proxima volta do Update */
    } else if (Action == IPC_NATION_WAR_ACTION_STOP) {
        /* A fase muda para fora do horario e o Update fecha tudo. Com WarPhase = -2 aqui ele achava que nada estava aberto: os monstros da
           guerra ficavam e ninguem saia do canal. */
        NationWarCloseWindow(Server);
    } else {
        return;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR command applied: action=%u", (UInt32)Action);
}

static const NationWarChannel* NationWarFindChannel(Int32 WorldID) {
    for (Int32 Index = 0; Index < WarChannelCount; Index++) if (WarChannels[Index].WorldID == WorldID) return &WarChannels[Index];
    return NULL;
}

Int64 NationWarEntryFee(Int32 WorldID) {
    const NationWarChannel* Channel = NationWarFindChannel(WorldID);
    return Channel && Channel->WarMapID > 0 && Channel->WarMapID < NATION_WAR_MAX_WARMAPS ? WarMapFees[Channel->WarMapID] : 0;
}

Void NationWarSetFeeForTest(Int32 WarMapID, Int64 Fee) {
    if (WarMapID > 0 && WarMapID < NATION_WAR_MAX_WARMAPS) WarMapFees[WarMapID] = Fee;
}

Int32 NationWarCheckEntry(ServerContextRef Server, Int32 WorldID, Int32 CharacterID, Int32 Level, UInt8 Nation, UInt64 Alz, Int64* OutFee) {
    if (OutFee) *OutFee = 0;
    const NationWarChannel* Channel = NationWarFindChannel(WorldID);
    if (!Server || !Channel || Nation == 3) return NATION_WAR_ENTRY_OK; /* canal comum ou GM */
    if (Nation != 1 && Nation != 2) return NATION_WAR_ENTRY_NO_NATION;
    if (Level < Channel->MinLevel || Level > Channel->MaxLevel) return NATION_WAR_ENTRY_LEVEL;
    if (WorldID == Server->Config->WorldSvr.WorldID) {
        for (Int32 Index = 0; Index < WarPaidCount; Index++) if (WarPaid[Index] == CharacterID) return NATION_WAR_ENTRY_OK; /* ja pagou */
    }
    Int64 Fee = NationWarEntryFee(WorldID);
    if (OutFee) *OutFee = Fee;
    if (Fee > 0 && Alz < (UInt64)Fee) return NATION_WAR_ENTRY_FEE;
    return NATION_WAR_ENTRY_OK;
}

Bool NationWarChargeEntry(ServerContextRef Server, Int32 CharacterID, Int32 Level, UInt8 Nation, UInt64* Alz, Int64* OutCharged) {
    if (OutCharged) *OutCharged = 0;
    if (!WarLoaded || !Server || !Alz) return true;
    if (WarEnding) return true; /* a guerra acabou: quem reconecta no lobby final nao paga */
    Int32 WorldID = Server->Config->WorldSvr.WorldID;
    Int64 Fee = 0;
    Int32 Result = NationWarCheckEntry(Server, WorldID, CharacterID, Level, Nation, *Alz, &Fee);
    if (Result != NATION_WAR_ENTRY_OK) {
        WarRefusedCharacterID = CharacterID;
        if (Result == NATION_WAR_ENTRY_FEE) {
            snprintf(WarRefusedText, sizeof(WarRefusedText),
                "Miss\xE3o de Guerra: a taxa de entrada \xE9 de %lld Alz. Voc\xEA foi levado para a Central de Teletransporte.", (long long)Fee);
        } else if (Result == NATION_WAR_ENTRY_LEVEL) {
            const NationWarChannel* Own = NationWarFindChannel(WorldID);
            snprintf(WarRefusedText, sizeof(WarRefusedText),
                "Miss\xE3o de Guerra: este canal \xE9 para os n\xEDveis %d a %d. Voc\xEA foi levado para a Central de Teletransporte.",
                Own ? Own->MinLevel : 0, Own ? Own->MaxLevel : 0);
        } else {
            snprintf(WarRefusedText, sizeof(WarRefusedText),
                "Somente personagens com na\xE7\xE3o podem participar das Guerras de Miss\xE3o.");
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR entry refused: character=%d result=%d level=%d nation=%u alz=%llu fee=%lld",
            CharacterID, Result, Level, (UInt32)Nation, (unsigned long long)*Alz, (long long)Fee);
        return false;
    }
    Bool AlreadyPaid = false;
    for (Int32 Index = 0; Index < WarPaidCount; Index++) if (WarPaid[Index] == CharacterID) AlreadyPaid = true;
    if (!AlreadyPaid && Nation != 3) {
        if (Fee > 0) {
            *Alz -= (UInt64)Fee;
            if (OutCharged) *OutCharged = Fee;
        }
        if (WarPaidCount < NATION_WAR_MAX_PAID) WarPaid[WarPaidCount++] = CharacterID;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR entry fee charged: character=%d fee=%lld alz_left=%llu",
            CharacterID, (long long)Fee, (unsigned long long)*Alz);
    }
    return true;
}

static Bool NationWarWarpPosition(RTRuntimeRef Runtime, Int32 WorldID, Bool GPSOnly, UInt8 Nation, Int32* OutX, Int32* OutY) {
    for (Int32 Index = 0; Index < Runtime->WarpIndexCount; Index++) {
        RTWarpIndexRef Warp = &Runtime->WarpIndices[Index];
        if (Warp->WorldID != WorldID || (GPSOnly && Warp->GPSMode != 1)) continue;
        RTPositionRef Target = RTWarpResolveTargetPosition(Warp, Nation);
        if (!Target) continue;
        *OutX = Target->X;
        *OutY = Target->Y;
        return true;
    }
    return false;
}

Bool NationWarBasePosition(RTRuntimeRef Runtime, Int32 WorldID, UInt8 Nation, Int32* OutX, Int32* OutY) {
    return NationWarWarpPosition(Runtime, WorldID, true, Nation, OutX, OutY);
}

/* Base tomada pelo inimigo: ninguem da nacao aparece nela, e sim no ponto da nacao (base ou fortaleza capturada) mais perto de From */
static Bool NationWarLostBasePosition(ServerContextRef Server, UInt8 Nation, Int32 FromX, Int32 FromY, Int32* OutX, Int32* OutY) {
    if (!NationWarFieldIsActive() || (Nation != 1 && Nation != 2) || NationWarFieldFortOwner(Nation) == Nation) return false;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, Server->Config->NationWar.EntryWorldID);
    if (!World) return false;
    Int32 BestDistance = INT32_MAX;
    for (Int32 Index = 0; Index < NationWarFieldPointCount(); Index++) {
        NationWarPoint Point;
        if (!NationWarFieldPoint(Server, Index, &Point) || Point.Owner != Nation) continue;
        const Int32 Distance = RTCalculateDistance(FromX, FromY, Point.X, Point.Y);
        if (Distance >= BestDistance) continue;
        /* Ao lado do Nucleo ou da Insignia, numa celula com as vizinhas livres */
        Bool Found = false;
        for (Int32 Radius = 2; Radius <= 8 && !Found; Radius++) {
            for (Int32 Y = Point.Y - Radius; Y <= Point.Y + Radius && !Found; Y++) {
                for (Int32 X = Point.X - Radius; X <= Point.X + Radius && !Found; X++) {
                    if (RTCalculateDistance(X, Y, Point.X, Point.Y) != Radius) continue;
                    Bool Open = true;
                    for (Int32 Side = 0; Side < 9 && Open; Side++) {
                        Open = !RTWorldIsTileColliding(Server->Runtime, World, X + Side % 3 - 1, Y + Side / 3 - 1, RUNTIME_WORLD_TILE_WALL);
                    }
                    if (!Open) continue;
                    *OutX = X;
                    *OutY = Y;
                    Found = true;
                }
            }
        }
        if (Found) BestDistance = Distance;
    }
    return BestDistance != INT32_MAX;
}

Void NationWarLeaveLostBase(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FromX, Int32 FromY) {
    if (!WarLoaded || Character->Info.Position.WorldID != Server->Config->NationWar.EntryWorldID) return;
    Int32 X = 0, Y = 0;
    if (!NationWarBasePosition(Server->Runtime, Server->Config->NationWar.EntryWorldID, Character->Nation, &X, &Y) ||
        RTCalculateDistance(Character->Info.Position.X, Character->Info.Position.Y, X, Y) > NATION_WAR_BASE_AREA ||
        !NationWarLostBasePosition(Server, Character->Nation, FromX, FromY, &X, &Y)) return;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, Server->Config->NationWar.EntryWorldID);
    const Bool Warped = RTRuntimeWarpCharacterDirect(Server->Runtime, Client->CharacterEntity, World, X, Y, true);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR base lost: character=%d nation=%u moved=%d position=(%d,%d)", Client->CharacterDatabaseID,
        (UInt32)Character->Nation, (Int32)Warped, Character->Info.Position.X, Character->Info.Position.Y);
}

Bool NationWarExitPosition(RTRuntimeRef Runtime, UInt8 Nation, Int32* OutWorldID, Int32* OutX, Int32* OutY) {
    if (!Runtime || !RTRuntimeGetWorldByID(Runtime, NATION_WAR_EXIT_WORLD_ID)) return false;
    if (!NationWarWarpPosition(Runtime, NATION_WAR_EXIT_WORLD_ID, false, Nation, OutX, OutY)) return false;
    *OutWorldID = NATION_WAR_EXIT_WORLD_ID;
    return true;
}

Bool NationWarEntryPosition(ServerContextRef Server, RTRuntimeRef Runtime, UInt8 Nation, Int32 SavedWorldID,
                            Int32* OutWorldID, Int32* OutX, Int32* OutY) {
    if (!Server || !Server->Config || !Runtime || !Server->Config->NationWar.Enabled) return false;
    Int32 WarWorldID = Server->Config->NationWar.EntryWorldID;
    if (WarWorldID <= 0 || !RTRuntimeGetWorldByID(Runtime, WarWorldID)) return false;
    Int32 LobbyWorldID = Server->Config->NationWar.LobbyWorldID;
    if (LobbyWorldID > 0 && !RTRuntimeGetWorldByID(Runtime, LobbyWorldID)) LobbyWorldID = 0;
    Int32 Phase = WarLoaded ? NationWarCurrentPhase(Server, NULL) : NATION_WAR_PHASE_IDLE;
    /* Lobby aberto (antes ou depois da guerra): lado da nacao no mapa do lobby */
    if ((Phase == NATION_WAR_PHASE_LOBBY || Phase == NATION_WAR_PHASE_CLOSING) && LobbyWorldID > 0 && NationWarWarpPosition(Runtime, LobbyWorldID, true, Nation, OutX, OutY)) {
        *OutWorldID = LobbyWorldID;
        return true;
    }
    /* Guerra (ou lobby sem mapa de lobby): base da nacao no mapa da guerra */
    if (Phase != NATION_WAR_PHASE_IDLE && NationWarWarpPosition(Runtime, WarWorldID, true, Nation, OutX, OutY)) {
        if (Phase == NATION_WAR_PHASE_WAR) NationWarLostBasePosition(Server, Nation, *OutX, *OutY, OutX, OutY);
        *OutWorldID = WarWorldID;
        return true;
    }
    /* Salvo no mapa da guerra ou do lobby em qualquer outra situacao: Central de Teletransporte */
    if ((SavedWorldID == WarWorldID || (LobbyWorldID > 0 && SavedWorldID == LobbyWorldID)) &&
        RTRuntimeGetWorldByID(Runtime, NATION_WAR_EXIT_WORLD_ID) &&
        NationWarWarpPosition(Runtime, NATION_WAR_EXIT_WORLD_ID, false, Nation, OutX, OutY)) {
        *OutWorldID = NATION_WAR_EXIT_WORLD_ID;
        return true;
    }
    return false;
}

Void NationWarOnCharacterEnterWorld(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!Client) return;
    if (Server->Config->NationWar.Enabled) NationRewardSend(Server, Client); /* bandeira da Recompensa da Nacao, em todo canal */
    /* Canal comum com a guerra aberta: icone "Missao de Guerra ira comecar. Gostaria de participar?" */
    if (!WarLoaded) {
        if (WarRemoteOpen && WarRemoteWorldID) NationWarSendEntryNotice(Server, Client, WarRemoteWorldID, true);
        return;
    }
    /* Ja esta no canal de guerra (lobby ou batalha): esconde o convite que o cliente possa trazer do canal anterior */
    NationWarSendEntryNotice(Server, Client, (UInt8)Server->Config->WorldSvr.WorldID, false);
    /* Painel "Informacao": participantes mudaram, atualiza todos */
    if (NationWarCurrentPhase(Server, NULL) != NATION_WAR_PHASE_IDLE) NationWarFieldBroadcastScore(Server);
    NationWarFieldSendState(Server, Client);
    if (WarRefusedCharacterID && WarRefusedCharacterID == Client->CharacterDatabaseID) {
        WarRefusedCharacterID = 0;
        GMSendNotice(Server, Client, WarRefusedText);
    }
    Int32 Remaining = 0;
    Int32 Phase = NationWarCurrentPhase(Server, &Remaining);
    NationWarSendTimer(Server, Client, NationWarLobbySeconds(Phase, Remaining));
    NationWarSendReturnTimer(Server, Client);
}

Void NationWarOnMapReady(ServerContextRef Server, ClientContextRef Client) {
    if (!WarLoaded) return;
    NationWarSendReturn(Server, Client);
    NationWarTowerSendList(Server, Client);
    NationWarRosterSendAll(Server, Client);
    NationWarLegacyOnMapReady(Server, Client);
}

Void NationWarFillEnvironment(ServerContextRef Server, UInt32* OutServerKey, UInt8* OutPairCount, UInt32 (*OutPairs)[3]) {
    if (!Server || !Server->Config || !Server->Config->NationWar.Enabled || WarChannelCount <= 0) return;
    /* Cada par e {chave, MAPA do lobby, MAPA da batalha}: o cliente compara com o mapa atual (qword_1410DCC08 +43592, o mesmo campo
       que ele testa contra 30 = Central de Teletransporte). No mapa do lobby abre o timer (sub_140941140 -> sub_1409411E4, janela
       9100000); no mapa da batalha, o painel da guerra. +96 = chave da guerra DESTE servidor: so o canal de guerra a manda
       (1 = Tierra Gloriosa); canal comum manda 0, como o oficial (captura 20261220-125020). O cliente procura nos pares o que tem a chave do
       servidor (sub_140940990 = mapa da batalha, sub_140940AAC = mapa do lobby) e devolve -1 se nao achar. A tabela de pares vai em todo canal. */
    Int32 LobbyWorldID = Server->Config->NationWar.LobbyWorldID;
    Int32 WarWorldID = Server->Config->NationWar.EntryWorldID;
    if (WarWorldID <= 0) return;
    UInt32 Key = Server->Config->NationWar.ServerKey;
    if (OutServerKey) *OutServerKey = WarOwnChannel >= 0 ? Key : 0;
    if (OutPairs) {
        OutPairs[0][0] = Key;
        OutPairs[0][1] = (UInt32)(LobbyWorldID > 0 ? LobbyWorldID : WarWorldID);
        OutPairs[0][2] = (UInt32)WarWorldID;
    }
    if (OutPairCount) *OutPairCount = 1;
}

Void NationWarFillInitialize(ServerContextRef Server, UInt8* WarBlock, Int32 WarBlockLength) {
    /* WarBlock = byte +8 do S2C 142 (Unknown1). O cliente le +12 (Int32 segundos) e +20 (1 = relativo a agora) para o contador do
       lobby e +21 (Int32 segundos) para o timer da batalha. */
    if (!WarLoaded || !WarBlock || WarBlockLength < 13) return;
    Int32 Remaining = 0;
    Int32 Phase = NationWarCurrentPhase(Server, &Remaining);
    Int32 LobbySeconds = NationWarLobbySeconds(Phase, Remaining);
    memcpy(WarBlock + 4, &LobbySeconds, sizeof(LobbySeconds));
    WarBlock[12] = 1;
    /* +21: tempo da batalha para o gerenciador da guerra (sub_1405F4EAC: fim = agora + valor), lido pelo painel do mapa da
       batalha (janela 9200000, sub_14093B728 -> sub_1405F143C). Sem ele o timer da batalha fica parado. */
    if (Phase == NATION_WAR_PHASE_WAR && WarBlockLength >= 17) memcpy(WarBlock + 13, &Remaining, sizeof(Remaining));
}

Void NationWarHandleCommand(ServerContextRef Server, const Char* Args, UInt16 ArgsLength, Char* Out, Int32 OutLength) {
    Char Word[24] = { 0 };
    Int32 Length = MIN((Int32)ArgsLength, (Int32)sizeof(Word) - 1);
    for (Int32 Index = 0; Index < Length && Args; Index++) Word[Index] = Args[Index];
    if (!Server || !Server->Config || !Server->Config->NationWar.Enabled) {
        snprintf(Out, OutLength, "Missao de Guerra desligada ([NationWar] Enabled = 0).");
        return;
    }
    /* !war premio capella|procyon|nenhum: define a Recompensa da Nacao sem esperar o domingo */
    if (strncmp(Word, "premio", 6) == 0) {
        const Char* Target = Word + 6;
        while (*Target == ' ') Target++;
        Int32 Winner = strncmp(Target, "capella", 7) == 0 ? 1 : strncmp(Target, "procyon", 7) == 0 ? 2 : strncmp(Target, "nenhum", 6) == 0 ? 0 : -1;
        if (Winner < 0) {
            snprintf(Out, OutLength, "Use !war premio capella, !war premio procyon ou !war premio nenhum.");
        } else if (!NationRewardGrant(Server, (UInt8)Winner, WarChannelCount > 0 ? WarChannels[0].WarMapID : 6)) {
            snprintf(Out, OutLength, "Recompensa da Nacao nao gravada: veja o log do servidor.");
        } else {
            snprintf(Out, OutLength, "Recompensa da Nacao: %s. Os outros canais atualizam em ate 30 segundos.",
                Winner == 1 ? "Capella por 7 dias" : Winner == 2 ? "Procyon por 7 dias" : "retirada");
        }
        return;
    }
    UInt8 Action = strncmp(Word, "start", 5) == 0 ? IPC_NATION_WAR_ACTION_START :
        strncmp(Word, "stop", 4) == 0 ? IPC_NATION_WAR_ACTION_STOP :
        strncmp(Word, "bots on", 7) == 0 ? IPC_NATION_WAR_ACTION_BOTS_ON :
        strncmp(Word, "bots off", 8) == 0 ? IPC_NATION_WAR_ACTION_BOTS_OFF : 0;
    if (Action) {
        /* Vale em qualquer canal: o Master repassa a todos e so os canais de guerra agem (inclusive este, se for de guerra) */
        if (!(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED)) {
            NationWarApplyCommand(Server, Action);
            snprintf(Out, OutLength, "Master desconectado: comando aplicado so neste canal.");
            return;
        }
        NationWarSendToMaster(Server, IPC_NATION_WAR_COMMAND, Action, 0);
        if (Action == IPC_NATION_WAR_ACTION_BOTS_ON || Action == IPC_NATION_WAR_ACTION_BOTS_OFF) {
            snprintf(Out, OutLength, "Bots da Tierra Gloriosa %s.", Action == IPC_NATION_WAR_ACTION_BOTS_ON ? "ligados" : "desligados");
            return;
        }
        snprintf(Out, OutLength, Action == IPC_NATION_WAR_ACTION_START ?
            "Missao de Guerra iniciada: o lobby abre agora nos canais de guerra (10 min de lobby, 30 min de guerra)." :
            "Missao de Guerra encerrada: os canais de guerra fecham agora.");
        return;
    }
    Int32 Remaining = 0;
    Int32 Phase = NationWarCurrentPhase(Server, &Remaining);
    static const Char* Names[] = { "fora do horario", "lobby aberto", "em guerra", "resultado no campo", "lobby final" };
    snprintf(Out, OutLength, "Missao de Guerra (agenda%s): %s, faltam %d:%02d. Use !war start, !war stop, !war bots on ou !war bots off.",
        WarLoaded ? "" : ", vista deste canal", Names[Phase], Remaining / 60, Remaining % 60);
}
