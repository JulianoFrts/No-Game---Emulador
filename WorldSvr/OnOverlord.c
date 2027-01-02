#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "SpecialBoxState.h"
#include "MeritState.h"
#include "HonorMedalState.h"
#include "ForceGemPrices.h"
#include "MythRebirth.h"
#include "WarehouseState.h"
#include "BlessingBeadService.h"
#include "AwakenedAuraState.h"
#include "AnimaMasteryState.h"
#include "EventPass.h"
#include "SeasonMission.h"
#include "PlatinumBuff.h"
#include "GemServices.h"
#include <RuntimeLib/MagicTech.h>

extern Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* OutBalance);
extern Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* OutBalance);

_Static_assert(sizeof(S2C_DATA_NFY_MYTH_REBIRTH_REWARD) == 10, "S2C 2964 header");
_Static_assert(sizeof(S2C_NFY_CREATE_ITEM_SLOT) == 22, "S2C 2964 item record");

CLIENT_PROCEDURE_BINDING(OVERLORD_MASTERY_LEARN) {
    if (!Client || !Character) goto error;

    UInt8 MasteryIndex = Packet->MasteryIndex;
    if (MasteryIndex < 1 || MasteryIndex > RUNTIME_CHARACTER_MAX_OVERLORD_MASTERY_SLOT_COUNT) goto error;

    if (!RTCharacterLearnOverlordMastery(Runtime, Character, MasteryIndex)) goto error;

    struct _RTOverlordSlot* Slot = NULL;
    for (Int32 i = 0; i < Character->OverlordData.Count; i++) {
        if (Character->OverlordData.Slots[i].MasteryIndex == MasteryIndex) {
            Slot = &Character->OverlordData.Slots[i];
            break;
        }
    }
    if (!Slot) goto error;

    S2C_DATA_OVERLORD_MASTERY_SET* Response = PacketInit(S2C_DATA_OVERLORD_MASTERY_SET);
    Response->Command = S2C_OVERLORD_MASTERY_SET;
    Response->MasteryIndex = Slot->MasteryIndex;
    Response->Level = Slot->Level;
    // So o 2763: o cliente aplica o nivel e desconta o OP sozinho (0x1402d8b7c com r9=1 -> 0x1402d6108). O 2764 depois disto apagava as
    // maestrias (0x1402d6098 limpa o mapa) e o atributo voltava a 0 (15/11)
    SocketSend(Server->ClientSocket, Connection, Response);

    LogMessageFormat(
        LOG_LEVEL_CONNECTION,
        "OVERLORD_MASTERY_LEARN: character=%d mastery=%d level=%d remaining_points=%d",
        Character->CharacterIndex,
        Slot->MasteryIndex,
        Slot->Level,
        Character->OverlordData.Point
    );
    return;

error:
    LogMessageFormat(
        LOG_LEVEL_ERROR,
        "OVERLORD_MASTERY_LEARN failed: character=%d mastery=%d points=%d",
        Character ? Character->CharacterIndex : -1,
        Packet->MasteryIndex,
        Character ? Character->OverlordData.Point : -1
    );
    // O cliente espera a resposta 2763 do pedido: devolve o nivel atual para a janela nao ficar presa
    if (Character) {
        UInt8 Level = 0;
        for (Int32 i = 0; i < Character->OverlordData.Count; i++)
            if (Character->OverlordData.Slots[i].MasteryIndex == Packet->MasteryIndex) Level = Character->OverlordData.Slots[i].Level;
        S2C_DATA_OVERLORD_MASTERY_SET* Failure = PacketInit(S2C_DATA_OVERLORD_MASTERY_SET);
        Failure->Command = S2C_OVERLORD_MASTERY_SET;
        Failure->MasteryIndex = Packet->MasteryIndex;
        Failure->Level = Level;
        SocketSend(Server->ClientSocket, Connection, Failure);
    }
}

CLIENT_PROCEDURE_BINDING(OVERLORD_MASTERY_RESET) {
    if (!Client || !Character) goto error;

    /* 2569 e o "servico com Gems" do cliente (ServiceType em Action). Tipo 23: abrir a Caixa de Presente agora (emissor EP42 0x1402e0f00,
       18 bytes: Action + Int32 caixa). */
    if (Packet->Action == 23) {
        if (Packet->Signature.Length < 18) goto error;
        Int32 Box = 0;
        memcpy(&Box, Packet->Data, sizeof(Box));
        SpecialBoxCompleteWithGems(Server->ClientSocket, Connection, Client, Character, Box);
        return;
    }

    if (Packet->Action == 27) {
        Int32 Category = 0;
        if (Packet->Signature.Length >= 18) memcpy(&Category, Packet->Data, sizeof(Category));
        AwakenedAuraHandleReset(Server, Connection, Client, Runtime, Character, Category);
        return;
    }

    /* Premium do Passe de Evento (emissor EP42 0x14017F3B4, 18 bytes: Action + UInt32 EventPassId) */
    if (Packet->Action == EVENT_PASS_PREMIUM_SERVICE) {
        if (Packet->Signature.Length < 18) goto error;
        UInt32 EventPassId = 0;
        memcpy(&EventPassId, Packet->Data, sizeof(EventPassId));
        EventPassPremiumBuy(Server->ClientSocket, Connection, Client, Character, EventPassId);
        return;
    }

    /* Pontos do Passe de Evento (emissor EP42 0x140181954, 22 bytes: Action + UInt32 EventPassId + UInt32 pontos) */
    if (Packet->Action == EVENT_PASS_POINT_SERVICE) {
        if (Packet->Signature.Length < 22) goto error;
        UInt32 PointFields[2] = { 0 };
        memcpy(PointFields, Packet->Data, sizeof(PointFields));
        EventPassPointBuy(Server->ClientSocket, Connection, Client, Character, PointFields[0], PointFields[1]);
        return;
    }

    /* Premium da Missao de Temporada (emissor EP42 0x1401FCE50, 18 bytes: Action + Int32 temporada) */
    if (Packet->Action == SEASON_MISSION_PREMIUM_SERVICE) {
        if (Packet->Signature.Length < 18) goto error;
        Int32 SeasonID = 0;
        memcpy(&SeasonID, Packet->Data, sizeof(SeasonID));
        SeasonMissionPremiumBuy(Server, Client, Character, SeasonID);
        return;
    }

    if (Packet->Action == 40 || Packet->Action == 42) {
        UInt32 DataLen = Packet->Signature.Length > 14 ? (UInt32)(Packet->Signature.Length - 14) : 0;
        AnimaMasteryHandleForceGemService(Server, Connection, Client, Runtime, Character, Packet->Action, Packet->Data, DataLen);
        return;
    }

    if (Packet->Action == 37) {
        UInt32 DataLen = Packet->Signature.Length > 14 ? (UInt32)(Packet->Signature.Length - 14) : 0;
        S2C_DATA_PURCHASE_PREMIUM_SERVICE* MagicTechResponse = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        MagicTechResponse->Command = S2C_OVERLORD_MASTERY_RESET;
        MagicTechResponse->Result = 1;
        MagicTechResponse->ServiceType = 37;
        MagicTechResponse->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];

        if (DataLen < 8) {
            SocketSend(Server->ClientSocket, Connection, MagicTechResponse);
            return;
        }

        UInt16 InvSlot = 0;
        UInt16 AssembleSlot = 0;
        memcpy(&InvSlot, Packet->Data + 4, sizeof(InvSlot));
        memcpy(&AssembleSlot, Packet->Data + 6, sizeof(AssembleSlot));

        Int32 Price = -1;
        for (Int32 Index = 0; Index < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Index++) {
            if (kForceGemPrices[Index].Pool == 37 && kForceGemPrices[Index].Index == 0) Price = kForceGemPrices[Index].Price;
        }
        if (Price < 0) Price = 150;

        RTItemSlotRef ArtifactSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)InvSlot);
        UInt64 SavedOptions = ArtifactSlot ? ArtifactSlot->ItemOptions : 0;
        UInt64 Balance = 0;
        if (!RTMagicTechResetTuningCount(Runtime, Character, InvSlot, AssembleSlot)) {
            SocketSend(Server->ClientSocket, Connection, MagicTechResponse);
            return;
        }
        if (!WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
            if (ArtifactSlot) ArtifactSlot->ItemOptions = SavedOptions;
            SocketSend(Server->ClientSocket, Connection, MagicTechResponse);
            return;
        }

        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        MagicTechResponse->Result = 0;
        MagicTechResponse->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
        SocketSend(Server->ClientSocket, Connection, MagicTechResponse);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MAGICTECH tuning count reset: character=%d slot=%u assemble=%u price=%d",
            Client->CharacterDatabaseID, (UInt32)InvSlot, (UInt32)AssembleSlot, Price);
        return;
    }

    /* Reset do Merito com Gems: 14 Ouro, 25 Platina, 38 Diamante; Int32 categoria nos dados (0 = tudo). Preco = tabela do S2C 2571 oficial
       (pool = tipo, indice = categoria). */
    if (Packet->Action == 14 || Packet->Action == 25 || Packet->Action == 38) {
        Int32 Category = 0;
        if (Packet->Signature.Length >= 18) memcpy(&Category, Packet->Data, sizeof(Category));
        Int32 Grade = Packet->Action == 14 ? RUNTIME_MERIT_GRADE_GOLD : (Packet->Action == 25 ? RUNTIME_MERIT_GRADE_PLATINUM : RUNTIME_MERIT_GRADE_DIAMOND);
        Int32 Price = -1;
        for (Int32 Index = 0; Index < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Index++) {
            if (kForceGemPrices[Index].Pool == (Int32)Packet->Action && kForceGemPrices[Index].Index == Category) Price = kForceGemPrices[Index].Price;
        }
        S2C_DATA_PURCHASE_PREMIUM_SERVICE* MeritResponse = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        MeritResponse->Command = S2C_OVERLORD_MASTERY_RESET;
        MeritResponse->Result = 1;
        MeritResponse->ServiceType = (Int32)Packet->Action;
        MeritResponse->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
        /* Reseta primeiro numa copia: sem maestria para apagar nao cobra (15/11: o cliente nao redesenha a arvore apos o reset, o jogador
           clicava de novo e pagava 400 Gems por nada; a arvore so aparece zerada depois de relogar) */
        static struct _RTCharacterMeritInfo Backup;
        memcpy(&Backup, &Character->MeritInfo, sizeof(Backup));
        Int32 Refunded = 0;
        Int32 Removed = RTCharacterMeritReset(Runtime, Character, Grade, Category, &Refunded);
        UInt64 Balance = 0;
        if (Price < 0 || Removed <= 0 || !WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
            memcpy(&Character->MeritInfo, &Backup, sizeof(Backup));
            RTCharacterInitializeAttributes(Runtime, Character);
            LogMessageFormat(LOG_LEVEL_ERROR, "MERIT reset refused: character=%d type=%u category=%d price=%d masteries=%d", Client->CharacterDatabaseID,
                (UInt32)Packet->Action, Category, Price, Removed);
            SocketSend(Server->ClientSocket, Connection, MeritResponse);
            return;
        }
        MeritSave(Client->CharacterDatabaseID, &Character->MeritInfo);
        MeritResponse->Result = 0;
        MeritResponse->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
        SocketSend(Server->ClientSocket, Connection, MeritResponse);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT reset: character=%d type=%u category=%d price=%d masteries=%d refunded=%d gold_points=%d",
            Client->CharacterDatabaseID, (UInt32)Packet->Action, Category, Price, Removed, Refunded, Character->MeritInfo.GoldPoints);
        // O cliente so redesenha a arvore do Merito no INITIALIZE (unica limpeza: 0x1404fcee0; a Asa tem o 2795, o Merito nao tem
        // pacote de reset): recarrega no mesmo canal ou, com Merit.ResetReload=0, volta para a selecao
        // Merit.ResetReload: 0 nao forca nada (15/11: as duas saidas abaixo desconectam, o cliente refaz o login no Auth sem ter pedido)
        if (ServerOptionsGet()->MeritResetReload == 1) ServerForceChannelReload(Server, Server->ClientSocket, Client, Connection, Runtime, Character);
        else if (ServerOptionsGet()->MeritResetReload == 2) ServerForceReturnToCharacterSelection(Server, Server->ClientSocket, Client, Connection, Runtime, Character);
        return;
    }

    /* Asa: 34 abre a predefinicao (Int32 pagina, cliente 0x140240598), 35 reseta o treino da pagina (Int32 pagina, 0x140240690). Preco =
       tabela 2571 (pool = tipo, indice = pagina). Sucesso: 2569 Result 0 e depois 2967/2795 com os pontos da pagina. */
    if (Packet->Action == 33 || Packet->Action == 34 || Packet->Action == 35) {
        /* 33 = voltar os atributos da habilidade de chegada de antes do ultimo sorteio (sem argumento, preco indice 0) */
        Int32 Page = Packet->Action == 33 ? 0 : -1;
        if (Packet->Action != 33 && Packet->Signature.Length >= 18) memcpy(&Page, Packet->Data, sizeof(Page));
        Int32 Price = -1;
        for (Int32 Index = 0; Index < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Index++) {
            if (kForceGemPrices[Index].Pool == (Int32)Packet->Action && kForceGemPrices[Index].Index == Page) Price = kForceGemPrices[Index].Price;
        }
        S2C_DATA_PURCHASE_PREMIUM_SERVICE* WingResponse = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        WingResponse->Command = S2C_OVERLORD_MASTERY_RESET;
        WingResponse->Result = 1;
        WingResponse->ServiceType = (Int32)Packet->Action;
        WingResponse->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];

        static struct _RTCharacterForceWingInfo WingBackup;
        memcpy(&WingBackup, &Character->ForceWingInfo, sizeof(WingBackup));
        Int32 Refunded = 0;
        Bool Done = false;
        if (Price >= 0) {
            if (Packet->Action == 33) Done = RTCharacterForceWingRestoreArrivalSkill(Runtime, Character);
            else if (Packet->Action == 34) Done = RTCharacterForceWingOpenPreset(Runtime, Character, Page);
            else Done = RTCharacterForceWingResetTraining(Runtime, Character, Page, &Refunded) > 0; /* sem treino para apagar nao cobra */
        }
        UInt64 Balance = 0;
        if (!Done || !WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
            memcpy(&Character->ForceWingInfo, &WingBackup, sizeof(WingBackup));
            RTCharacterInitializeAttributes(Runtime, Character);
            LogMessageFormat(LOG_LEVEL_ERROR, "FORCEWING service refused: character=%d type=%u page=%d price=%d done=%d", Client->CharacterDatabaseID,
                (UInt32)Packet->Action, Page, Price, Done ? 1 : 0);
            SocketSend(Server->ClientSocket, Connection, WingResponse);
            return;
        }
        WingResponse->Result = 0;
        WingResponse->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
        SocketSend(Server->ClientSocket, Connection, WingResponse);

        UInt32 Points = (UInt32)MAX(0, Character->ForceWingInfo.Info.PresetTrainingPointCount[Page]);
        if (Packet->Action == 33) {
            /* O cliente aplica o backup dele no 2569 Result 0 (0x1408a7374, ramo 0x21); nao ha pacote proprio */
        } else if (Packet->Action == 34) {
            S2C_DATA_FORCEWING_PRESET_OPEN* Open = PacketInit(S2C_DATA_FORCEWING_PRESET_OPEN);
            Open->Command = S2C_FORCEWING_PRESET_OPEN;
            Open->TrainingPointCount = Points;
            SocketSend(Server->ClientSocket, Connection, Open);
        } else {
            S2C_DATA_FORCEWING_TRAINING_RESET* Reset = PacketInit(S2C_DATA_FORCEWING_TRAINING_RESET);
            Reset->Command = S2C_FORCEWING_TRAINING_RESET;
            Reset->TrainingPointCount = Points;
            SocketSend(Server->ClientSocket, Connection, Reset);
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "FORCEWING service: character=%d type=%u page=%d price=%d refunded=%d points=%u",
            Client->CharacterDatabaseID, (UInt32)Packet->Action, Page, Price, Refunded, Points);
        return;
    }

    /* Medalha de Honra: 17 apaga as opcoes do grupo (botao de reset, emissor EP42 0x1408b554c: Int32 = grupo - 1). Preco = tabela
       2571 (pool 17, indice = grupo - 1). Sucesso: o cliente zera as forcas do grupo sozinho (0x1408a7374 -> 0x1402bb1fc). */
    if (Packet->Action == 17) {
        Int32 GroupIndex = -1;
        if (Packet->Signature.Length >= 18) memcpy(&GroupIndex, Packet->Data, sizeof(GroupIndex));
        Int32 Price = -1;
        for (Int32 Index = 0; Index < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Index++) {
            if (kForceGemPrices[Index].Pool == 17 && kForceGemPrices[Index].Index == GroupIndex) Price = kForceGemPrices[Index].Price;
        }
        S2C_DATA_PURCHASE_PREMIUM_SERVICE* MedalResponse = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        MedalResponse->Command = S2C_OVERLORD_MASTERY_RESET;
        MedalResponse->Result = 1;
        MedalResponse->ServiceType = 17;
        MedalResponse->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
        static struct _RTCharacterHonorMedalInfo MedalBackup;
        memcpy(&MedalBackup, &Character->HonorMedalInfo, sizeof(MedalBackup));
        /* Sem opcao para apagar nao cobra */
        Int32 Cleared = Price >= 0 ? RTCharacterHonorMedalResetGroup(Character, 0, GroupIndex + 1) : 0;
        UInt64 Balance = 0;
        if (Cleared <= 0 || !WalletSpendGems(Client->Account.AccountID, (UInt64)Price, &Balance)) {
            memcpy(&Character->HonorMedalInfo, &MedalBackup, sizeof(MedalBackup));
            LogMessageFormat(LOG_LEVEL_ERROR, "HONOR MEDAL reset refused: character=%d group=%d price=%d options=%d", Client->CharacterDatabaseID,
                GroupIndex + 1, Price, Cleared);
            SocketSend(Server->ClientSocket, Connection, MedalResponse);
            return;
        }
        HonorMedalStateSave(Client->CharacterDatabaseID, &Character->HonorMedalInfo);
        RTCharacterInitializeAttributes(Runtime, Character);
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        MedalResponse->Result = 0;
        MedalResponse->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
        SocketSend(Server->ClientSocket, Connection, MedalResponse);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "HONOR MEDAL reset: character=%d group=%d price=%d options=%d gems=%llu",
            Client->CharacterDatabaseID, GroupIndex + 1, Price, Cleared, (unsigned long long)Balance);
        return;
    }

    /* Compra de Perola Abencoada com Gems (Customizacao da Perola, menu Informacao). Emissor EP42 0x1408B476C: Action 12, u32 contagem,
       contagem x {u32 bbc_idx, u32 percentual, u32 duracao << 27}; resposta 2569 {Result 0, 12, Gems restantes}. bbc_idx/percentual ->
       item pela tabela customizing do caz.enc; duracao = item_duration do caz.enc. Preco: BlessingBeadCustomizingPrice. */
    if (Packet->Action == 12) {
        static const struct { Int32 Bbc; Int32 Percent; UInt32 Item; } kBeadCustomizing[] = {
            {0,25,1389},{0,50,1719},{0,10,1846},{0,75,2410},{0,100,2411},{0,200,33555053},
            {1,10,916},{1,25,917},{1,30,1717},{1,40,1731},{1,40,2151},{1,50,2194},{1,100,2195},{1,80,2199},{1,150,2407},{1,200,2408},
            {2,10,918},{2,25,919},{2,50,1440},{2,100,1718},{2,40,1732},{2,40,2152},{2,200,2310},{2,150,2409},
            {3,0,1510},{4,25,1706},{4,40,2200},{4,80,2201},{4,100,2412},{4,200,2413},{4,10,2601},{4,50,2602},{4,75,2603},
            {5,100,33555261},{5,200,33555262},{5,300,33555263},{6,100,2197},{7,0,33555379},{8,0,1382},{9,0,33554651},{10,0,33554652},
        };
        static const Int32 kDurationMinutes[32] = { 0, 60, 120, 180, 240, 300, 360, 600, 720, 1440, 4320, 7200, 10080, 14400, 20160,
            21600, 28800, 43200, 64800, 86400, 129600, 144000, 172800, 259200, 388800, 525600, 3, 30, 90, 10, 0, 0 };
        /* Linha que o cliente manda = bbc_idx do customizing do caz.enc (conferido no jogo 17/11: AXP chega como 4): 1 EXP,
           2 EXP Tecnica, 3 EXP Pet (nao aparece na janela), 4 AXP, 5 Drop de Bau, 6 Bomba de Alz, 7 Superior, 8 Extra, 9 Suprema,
           10 Extrema. */
        static const Int32 kRowToBbc[11] = { -1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
        S2C_DATA_PURCHASE_PREMIUM_SERVICE* BeadResponse = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        BeadResponse->Command = S2C_OVERLORD_MASTERY_RESET;
        BeadResponse->Result = 1;
        BeadResponse->ServiceType = 12;
        BeadResponse->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
        UInt32 Count = 0;
        if (Packet->Signature.Length >= 18) memcpy(&Count, Packet->Data, sizeof(Count));
        if (Count < 1 || Count > 16 || Packet->Signature.Length != 18 + Count * 12) {
            LogMessageFormat(LOG_LEVEL_ERROR, "BEAD buy refused: character=%d reason=length count=%u length=%u", Client->CharacterDatabaseID,
                Count, (UInt32)Packet->Signature.Length);
            SocketSend(Server->ClientSocket, Connection, BeadResponse);
            return;
        }
        /* Confere todas as linhas e soma o preco antes de cobrar */
        UInt32 Items[16] = { 0 };
        Int64 Seconds[16] = { 0 };
        Int32 Percents[16] = { 0 };
        Int64 TotalPrice = 0;
        for (UInt32 Row = 0; Row < Count; Row++) {
            UInt32 Fields[3] = { 0 };
            memcpy(Fields, Packet->Data + 4 + Row * 12, sizeof(Fields));
            /* Campo 3 = duracao no formato de item: indice nos 5 bits de cima (0x08000000 = 1 = 1 h) */
            Int32 UiRow = (Int32)Fields[0], Percent = (Int32)Fields[1], DurationID = (Int32)(Fields[2] >> 27);
            Int32 Bbc = UiRow >= 1 && UiRow <= 10 ? kRowToBbc[UiRow] : -1;
            Int32 Minimum = 0, Maximum = 0;
            Bool HasPercent = BlessingBeadCustomizingPercentRange(UiRow, &Minimum, &Maximum);
            Bool PercentOk = HasPercent ? (Percent >= Minimum && Percent <= Maximum && Percent % 10 == 0) : (Percent == 0);
            /* Item do caz.enc: o de mesmo percentual; senao o primeiro da linha (o percentual comprado vai para o banco) */
            for (Int32 Index = 0; Index < (Int32)(sizeof(kBeadCustomizing) / sizeof(kBeadCustomizing[0])) && Bbc >= 0; Index++) {
                if (kBeadCustomizing[Index].Bbc != Bbc) continue;
                if (!Items[Row] || kBeadCustomizing[Index].Percent == Percent) Items[Row] = kBeadCustomizing[Index].Item;
            }
            Int32 UnitPrice = BlessingBeadCustomizingPrice(UiRow, DurationID, Percent);
            Seconds[Row] = DurationID > 0 && DurationID < 32 ? (Int64)kDurationMinutes[DurationID] * 60 : 0;
            Percents[Row] = HasPercent ? Percent : 0;
            LogMessageFormat(LOG_LEVEL_ERROR, "BEAD buy row: character=%d row=%d bbc=%d percent=%d range=%d..%d duration=%d raw=%08x item=%u price=%d seconds=%lld",
                Client->CharacterDatabaseID, UiRow, Bbc, Percent, Minimum, Maximum, DurationID, Fields[2], Items[Row], UnitPrice, (long long)Seconds[Row]);
            if (!Items[Row] || UnitPrice < 0 || Seconds[Row] <= 0 || !PercentOk) {
                LogMessageFormat(LOG_LEVEL_ERROR, "BEAD buy refused: character=%d reason=row row=%d percent=%d duration=%d",
                    Client->CharacterDatabaseID, UiRow, Percent, DurationID);
                SocketSend(Server->ClientSocket, Connection, BeadResponse);
                return;
            }
            TotalPrice += UnitPrice;
        }
        UInt64 Balance = 0;
        if (TotalPrice > 0 && !WalletSpendGems(Client->Account.AccountID, (UInt64)TotalPrice, &Balance)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "BEAD buy refused: character=%d reason=gems price=%lld", Client->CharacterDatabaseID, (long long)TotalPrice);
            SocketSend(Server->ClientSocket, Connection, BeadResponse);
            return;
        }
        if (TotalPrice <= 0) Balance = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
        UInt32 Activated = 0;
        for (UInt32 Row = 0; Row < Count; Row++) {
            if (BlessingBeadServiceBuy(Server, Client, Character, Items[Row], Seconds[Row], Percents[Row])) Activated++;
        }
        if (Activated < Count && TotalPrice > 0) {
            /* Linha que o banco recusou: devolve tudo das que nao ativaram (preco proporcional seria impreciso; devolve o total
               se nenhuma ativou, senao so registra) */
            if (!Activated) {
                UInt64 Back = 0;
                if (WalletAddGems(Client->Account.AccountID, (UInt64)TotalPrice, &Back)) Balance = Back;
            }
            LogMessageFormat(LOG_LEVEL_ERROR, "BEAD buy partial: character=%d activated=%u of %u price=%lld", Client->CharacterDatabaseID,
                Activated, Count, (long long)TotalPrice);
        }
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        BeadResponse = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        BeadResponse->Command = S2C_OVERLORD_MASTERY_RESET;
        BeadResponse->Result = Activated ? 0 : 1;
        BeadResponse->ServiceType = 12;
        BeadResponse->ForceGemCount = Balance > 0x7fffffffULL ? 0x7fffffff : (Int32)Balance;
        SocketSend(Server->ClientSocket, Connection, BeadResponse);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "BEAD buy: character=%d rows=%u activated=%u price=%lld gems=%llu", Client->CharacterDatabaseID,
            Count, Activated, (long long)TotalPrice, (unsigned long long)Balance);
        return;
    }

    /* Renascimento do Dominio Mitico (Action 32): o preco em Gems depende do MLV atual (pool 32 da tabela 2571) */
    if (Packet->Action == RUNTIME_CHARACTER_MYTH_REBIRTH_SERVICE) {
        S2C_DATA_PURCHASE_PREMIUM_SERVICE* MythResponse = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        MythResponse->Command = S2C_OVERLORD_MASTERY_RESET;
        MythResponse->Result = 1;
        MythResponse->ServiceType = RUNTIME_CHARACTER_MYTH_REBIRTH_SERVICE;
        MythResponse->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];

        Int32 MythPrice = -1;
        for (Int32 Row = 0; Row < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Row++) {
            if (kForceGemPrices[Row].Pool == RUNTIME_CHARACTER_MYTH_REBIRTH_SERVICE && kForceGemPrices[Row].Index == (Int32)Character->MythInfo.Level) {
                MythPrice = kForceGemPrices[Row].Price;
                break;
            }
        }
        /* Recompensa (30 Fragmentos) preparada em copias antes de cobrar: sem espaco nem no temporario, recusa sem custo */
        static struct _RTCharacterInventoryInfo MythInventory, MythTemporary;
        static struct _MythRebirthReward MythReward;
        memcpy(&MythInventory, &Character->InventoryInfo, sizeof(MythInventory));
        memcpy(&MythTemporary, &Character->TemporaryInventoryInfo, sizeof(MythTemporary));
        Int32 MythSlotLimit = (Int32)(ServerOptionsGet()->InventoryPages * RUNTIME_INVENTORY_PAGE_SIZE);
        if (MythSlotLimit <= 0 || MythSlotLimit > RUNTIME_INVENTORY_TOTAL_SIZE) MythSlotLimit = RUNTIME_INVENTORY_PAGE_SIZE * 2;
        Bool RewardReady = MythRebirthPrepareReward(Runtime, MythSlotLimit, &MythInventory, &MythTemporary, &MythReward);

        UInt64 MythBalance = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
        Bool Charged = false;
        if (RewardReady && MythPrice >= 0 && MythPrice <= 1000) {
            Charged = MythPrice == 0 || WalletSpendGems(Client->Account.AccountID, (UInt64)MythPrice, &MythBalance);
        }
        if (Charged && RTCharacterMythReset(Runtime, Character)) {
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = MythBalance;
            Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
            if (MythReward.InventoryUnits > 0 || MythReward.TemporaryUnits > 0) {
                memcpy(&Character->InventoryInfo, &MythInventory, sizeof(MythInventory));
                memcpy(&Character->TemporaryInventoryInfo, &MythTemporary, sizeof(MythTemporary));
                Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY;
                Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
            }
            MythResponse->Result = 0;
            MythResponse->ForceGemCount = MythBalance > 0x7fffffffULL ? 0x7fffffff : (Int32)MythBalance;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "MYTH_REBIRTH: character=%d price=%d rebirths=%u gems=%llu reward=%llu inventory=%d temporary=%d",
                Character->CharacterIndex, MythPrice, Character->MythInfo.RebirthCount, (unsigned long long)MythBalance,
                (unsigned long long)MythReward.ItemKind, MythReward.InventoryUnits, MythReward.TemporaryUnits);
        } else {
            if (Charged && MythPrice > 0) {
                UInt64 Back = 0;
                WalletAddGems(Client->Account.AccountID, (UInt64)MythPrice, &Back);
            }
            LogMessageFormat(LOG_LEVEL_ERROR, "MYTH_REBIRTH refused: character=%d mlv=%u price=%d reason=%s",
                Character->CharacterIndex, (UInt32)Character->MythInfo.Level, MythPrice,
                !RewardReady ? "reward_space" : (Charged ? "level" : "gems"));
        }
        SocketSend(Server->ClientSocket, Connection, MythResponse);

        /* Receptor EP42 0x14024485c (S2C 2964): coloca os itens no inventario normal e sempre chama
         * ResetItemActionLock(0x1414ff950, 0) ao terminar, destravando coleta/inventario inclusive em recusa ou temporario. */
        S2C_DATA_NFY_MYTH_REBIRTH_REWARD* RewardNfy = PacketInit(S2C_DATA_NFY_MYTH_REBIRTH_REWARD);
        RewardNfy->Command = S2C_NFY_MYTH_REBIRTH_REWARD;
        if (MythResponse->Result == 0 && MythReward.ChangedCount > 0) {
            RewardNfy->ItemCount = (UInt32)MythReward.ChangedCount;
            for (Int32 Index = 0; Index < MythReward.ChangedCount; Index++) {
                S2C_NFY_CREATE_ITEM_SLOT* Created = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
                Created->ItemID = MythReward.Changed[Index].Item.Serial;
                Created->ItemOptions = MythReward.Changed[Index].ItemOptions;
                Created->InventorySlotIndex = MythReward.Changed[Index].SlotIndex;
                Created->ItemDuration = MythReward.Changed[Index].ItemDuration.Serial;
            }
        } else {
            RewardNfy->ItemCount = 0;
        }
        SocketSend(Server->ClientSocket, Connection, RewardNfy);
        return;
    }

    /* Grau do Buff Platinum (emissor EP42 0x1408B7308: Action + modo e os campos do modo) */
    if (Packet->Action == PLATINUM_BUFF_SERVICE) {
        const Int32 HeaderLength = (Int32)(sizeof(*Packet) - sizeof(Packet->Data));
        PlatinumBuffBuy(Server, Client, Character, (const UInt8*)Packet + HeaderLength, (Int32)Packet->Signature.Length - HeaderLength);
        return;
    }

    if (Packet->Action == GEM_SERVICE_TELEPORT || Packet->Action == GEM_SERVICE_REVIVE ||
        Packet->Action == GEM_SERVICE_POINT || Packet->Action == GEM_SERVICE_MEMBER || Packet->Action == GEM_SERVICE_DUNGEON_TIME ||
        Packet->Action == GEM_SERVICE_WAR_EXP) {
        const Int32 HeaderLength = (Int32)(sizeof(*Packet) - sizeof(Packet->Data));
        const UInt8* Data = (const UInt8*)Packet + HeaderLength;
        const Int32 DataLength = (Int32)Packet->Signature.Length - HeaderLength;
        if (Packet->Action == GEM_SERVICE_TELEPORT) GemServiceTeleportBuy(Server, Client, Character, Data, DataLength);
        else if (Packet->Action == GEM_SERVICE_POINT) GemServicePointBuy(Server, Client, Character, Data, DataLength);
        else if (Packet->Action == GEM_SERVICE_MEMBER) GemServiceMemberBuy(Server, Client, Character, Data, DataLength);
        else if (Packet->Action == GEM_SERVICE_DUNGEON_TIME) GemServiceDungeonTimeBuy(Server, Client, Character, Data, DataLength);
        else if (Packet->Action == GEM_SERVICE_WAR_EXP) GemServiceWarExpBuy(Server, Client, Character, Data, DataLength);
        else GemServiceRevive(Server, Client, Character, Data, DataLength);
        return;
    }

    /* Sem sistema no servidor: 11/20 reiniciar entradas do calabouco, 19 trocar profissao de criacao, 24, 26, 28 e 31 */
    if (Packet->Action != 15) {
        GemServiceRefuse(Server, Client, Character, (Int32)Packet->Action);
        return;
    }

    if (!RTCharacterResetOverlordMastery(Runtime, Character)) goto error;

    // Resposta do servico 2569 no formato do receptor 0x1408a7374 (Result 0 = ok, ServiceType em +0xA, Gems em +0xE)
    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = 0;
    Response->ServiceType = 15;
    Response->ForceGemCount = (Int32)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    SocketSend(Server->ClientSocket, Connection, Response);

    // 2764 e o "reset" do cliente: apaga as maestrias (0x1402d6098) e grava o OP devolvido
    S2C_DATA_OVERLORD_POINT_SET* PointResponse = PacketInit(S2C_DATA_OVERLORD_POINT_SET);
    PointResponse->Command = S2C_OVERLORD_POINT_SET;
    PointResponse->OverlordPoint = Character->OverlordData.Point;
    SocketSend(Server->ClientSocket, Connection, PointResponse);

    LogMessageFormat(
        LOG_LEVEL_CONNECTION,
        "OVERLORD_MASTERY_RESET: character=%d refunded_points=%d",
        Character->CharacterIndex,
        Character->OverlordData.Point
    );
    return;

error:
    LogMessageFormat(
        LOG_LEVEL_ERROR,
        "OVERLORD_MASTERY_RESET failed: character=%d action=%d",
        Character ? Character->CharacterIndex : -1,
        Packet->Action
    );
}
