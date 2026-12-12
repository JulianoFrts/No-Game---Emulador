#include "ClientProcedures.h"
#include "PremiumService.h"
#include "BlessingBeadService.h"
#include "RuntimeLib/BlessingBeadProfile.h"
#include "BurnEvent.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(S2C_DATA_PREMIUM_BENEFIT)==175,"681 Premium record size");
_Static_assert(sizeof(S2C_DATA_PREMIUM_BENEFITS)==13,"681 extended benefits header");
_Static_assert(offsetof(S2C_DATA_PREMIUM_BENEFIT,ServiceID)==6,"Service ID wire offset");
_Static_assert(offsetof(S2C_DATA_PREMIUM_BENEFIT,ExpBonus)==18,"EXP wire offset");
_Static_assert(offsetof(S2C_DATA_PREMIUM_BENEFIT,Inventory1)==62,"Inventory1 wire offset");
_Static_assert(offsetof(S2C_DATA_PREMIUM_BENEFIT,Warehouse)==90,"Warehouse wire offset");
_Static_assert(offsetof(S2C_DATA_PREMIUM_BENEFIT,SkillXPTDummy)==94,"SkillXPTDummy wire offset");
_Static_assert(offsetof(S2C_DATA_PREMIUM_BENEFIT,GPSWarpMask)==98,"GPS wire offset");

static Void AppendBlessingBeadBenefits(ServerContextRef Server, S2C_DATA_PREMIUM_BENEFITS* Response,
                                      RTCharacterRef Character, Timestamp Now) {
    for (UInt32 Index = 0; Index < Character->BlessingBeadCount &&
            Index < RUNTIME_CHARACTER_MAX_BLESSING_BEADS; Index++) {
        const RTActiveBlessingBead* Bead = &Character->BlessingBeads[Index];
        if (Bead->ExpiredAt <= Now) continue;
        const struct _RTBlessingBeadProfile* Profile = RTBlessingBeadProfileGet(Bead->BeadID, Bead->ItemID);
        if (!Profile) continue;
        // The EP42 receiver uses the native service ID and category to find the
        // blessing bead definition. The active item and expiry arrive in 142/425.
        S2C_DATA_PREMIUM_BENEFIT* Row = PacketAppendStruct(S2C_DATA_PREMIUM_BENEFIT);
        Row->ServiceID = Bead->BeadID;
        Row->Type = Profile->Type;
        Row->ExpBonus = Profile->XP;
        Row->SkillExpBonus = Profile->SkillXP;
        Row->DropRate = Profile->DropRate;
        Row->AlzBombRate = Profile->AlzBombRate;
        Row->WarXP = Profile->WarXP;
        Row->PetXP = Profile->PetXP;
        Row->AXP = Profile->AXP;
        Row->TPointUp = Profile->TPointUp;
        Row->AlzDropRate = Profile->AlzDropRate;
        Row->BoxDropRate = Profile->BoxDropRate;
        Row->ForceWingXP = Profile->ForceWingXP;
        Row->Inventory1 = Profile->Inventory1;
        Row->Inventory2 = Profile->Inventory2;
        Row->Inventory3 = Profile->Inventory3;
        Row->Inventory4 = Profile->Inventory4;
        Row->Inventory5 = Profile->Inventory5;
        Row->Inventory6 = Profile->Inventory6;
        Row->ExtendPetSlot = Profile->ExtendPetSlot;
        Row->Warehouse = Profile->Warehouse;
        Row->SkillXPTDummy = Profile->SkillXPTDummy;
        Row->GPSWarpMask = Profile->GPSWarpMask;
        Row->UnlimitedWarp = Profile->UnlimitedWarp;
        Row->AuctionHouseItemBonusSlots = Profile->AuctionHouseItemBonusSlots;
        Row->AuctionHouseItemBonusQuantity = Profile->AuctionHouseItemBonusQuantity;
        Row->AuctionHouseItemBonusPeriod = Profile->AuctionHouseItemBonusPeriod;
        Row->AuctionHouseFeeExemption = Profile->AuctionHouseFeeExemption;
        Row->AbleToBuyPremiumItemFromShop = Profile->AbleToBuyPremiumItemFromShop;
        Row->RemoteShop = Profile->RemoteShop;
        Row->AbleToEnterPremiumDungeon = Profile->AbleToEnterPremiumDungeon;
        Row->PremiumDungeonReward = Profile->PremiumDungeonReward;
        Row->RemoteWarehouse = Profile->RemoteWarehouse;
        Row->CraftMasteryUp = Profile->CraftMasteryUp;
        Row->RequestAmityUp = Profile->RequestAmityUp;
        Row->RequestAmitySlots = Profile->RequestAmitySlots;
        Row->DungeonPlayTimeIncreased = Profile->DungeonPlayTimeIncreased;
        Response->ServiceCount++;
    }

    if (Server) {
        struct _ConfigBurnEvent* Event = &Server->Config->BurnEvent;
        UInt64 Start = 0, End = 0;
        Int32 BurnActive = 0;
        BurnEventGetSchedule(Event->Enabled, Event->RecurringWeekend, Event->Start, Event->End,
            Event->UtcOffsetMinutes, (UInt64)Now, &Start, &End, &BurnActive);
        if (BurnActive) {
            S2C_DATA_PREMIUM_BENEFIT* Row = PacketAppendStruct(S2C_DATA_PREMIUM_BENEFIT);
            Row->ServiceID = BURN_EVENT_BEAD_ID;
            Row->Type = 1;
            Row->ExpBonus = Event->Exp;
            Row->SkillExpBonus = Event->SkillExp;
            Row->DropRate = Event->Drop;
            Row->WarXP = Event->Wexp;
            Row->AXP = Event->Axp;
            Row->ForceWingXP = Event->ForceWingExp;
            Row->BoxDropRate = Event->BoxDrop;
            Response->ServiceCount++;
        }
    }
}

/* Catalogo oficial do 999 (captura de 17/11, reports/cabal-ep42-network-20261028/20261117-093941): no login o oficial manda
   TODOS os 122 registros (36 servicos Premium tipo 0 e as Perolas Abencoadas tipos 1/2/3/7, todos com Reserved3 = {1, 200}),
   nao so o que esta ativo. O ativo chega pelo 324 (Premium) e pelo 142/425 (Perolas). Com a lista curta o cliente nao achava as
   definicoes (cadeado do Combo do Modo Batalha 3, aba Outros e Customizacao da Perola vazias). */
#define PREMIUM_CATALOG_PATH "ServerData/premium_benefits_ep42.bin"
static UInt8 kPremiumCatalog[sizeof(S2C_DATA_PREMIUM_BENEFIT) * 256];
static Int32 kPremiumCatalogCount = -1;

static Int32 PremiumCatalogLoad(Void) {
    if (kPremiumCatalogCount >= 0) return kPremiumCatalogCount;
    kPremiumCatalogCount = 0;
    FILE* File = fopen(PREMIUM_CATALOG_PATH, "rb");
    if (!File) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Premium catalog missing: %s (sending active benefits only)", PREMIUM_CATALOG_PATH);
        return 0;
    }
    UInt8* RawBuffer = (UInt8*)malloc(sizeof(kPremiumCatalog));
    if (!RawBuffer) {
        fclose(File);
        return 0;
    }
    size_t Read = fread(RawBuffer, 1, sizeof(kPremiumCatalog), File);
    fclose(File);
    if (Read == 0 || Read % sizeof(S2C_DATA_PREMIUM_BENEFIT) != 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Premium catalog invalid: %s bytes=%zu", PREMIUM_CATALOG_PATH, Read);
        free(RawBuffer);
        return 0;
    }
    Int32 RawCount = (Int32)(Read / sizeof(S2C_DATA_PREMIUM_BENEFIT));
    for (Int32 Index = 0; Index < RawCount; Index++) {
        S2C_DATA_PREMIUM_BENEFIT* Row = (S2C_DATA_PREMIUM_BENEFIT*)(RawBuffer + Index * sizeof(S2C_DATA_PREMIUM_BENEFIT));
        // Omit Lan House / PCBang records: Type 4 (PCB base) or Type 0 with ServiceID 0 (PCB profile)
        if (Row->Type == 4 || (Row->Type == 0 && Row->ServiceID == 0)) {
            continue;
        }
        memcpy(kPremiumCatalog + (size_t)kPremiumCatalogCount * sizeof(S2C_DATA_PREMIUM_BENEFIT), Row, sizeof(S2C_DATA_PREMIUM_BENEFIT));
        kPremiumCatalogCount++;
    }
    free(RawBuffer);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Premium catalog ready: records=%d (omitted %d Lan House records)",
        kPremiumCatalogCount, RawCount - kPremiumCatalogCount);
    return kPremiumCatalogCount;
}

Void PremiumServiceSendBenefits(ServerContextRef Server,ClientContextRef Client,RTCharacterRef Character) {
    if (!Server || !Client || !Character || Client->ClientVersion!=681) return;
    Int32 CatalogCount = PremiumCatalogLoad();
    if (CatalogCount > 0) {
        Int32 Total = (Int32)sizeof(S2C_DATA_PREMIUM_BENEFITS) + CatalogCount * (Int32)sizeof(S2C_DATA_PREMIUM_BENEFIT);
        /* 21 KB: no login o buffer de envio (64 KB) ja leva o 142; estourar desconecta. Espera a proxima volta do sync. */
        if (!Client->Connection || Client->Connection->WriteBufferOffset + Total > SOCKET_MAX_PACKET_SIZE) {
            Client->PremiumCatalogPending = true;
            return;
        }
        Client->PremiumCatalogPending = false;
        S2C_DATA_PREMIUM_BENEFITS *Catalog=PacketInitExtended(S2C_DATA_PREMIUM_BENEFITS);
        Catalog->Command=S2C_PREMIUM_BENEFITS;
        Catalog->Result=0;
        Catalog->ServiceCount=(UInt16)CatalogCount;
        Catalog->BeadCount=0;
        UInt8* CatalogMemory = PacketAppendMemory(CatalogCount * (Int32)sizeof(S2C_DATA_PREMIUM_BENEFIT));
        memcpy(CatalogMemory, kPremiumCatalog, (size_t)CatalogCount * sizeof(S2C_DATA_PREMIUM_BENEFIT));

        struct _ConfigBurnEvent* Event = &Server->Config->BurnEvent;
        UInt64 Start = 0, End = 0;
        Int32 BurnActive = 0;
        BurnEventGetSchedule(Event->Enabled, Event->RecurringWeekend, Event->Start, Event->End,
            Event->UtcOffsetMinutes, (UInt64)time(NULL), &Start, &End, &BurnActive);

        for (Int32 Index = 0; Index < CatalogCount; Index++) {
            S2C_DATA_PREMIUM_BENEFIT* Row = (S2C_DATA_PREMIUM_BENEFIT*)(CatalogMemory + Index * sizeof(S2C_DATA_PREMIUM_BENEFIT));
            if (Row->ServiceID == BURN_EVENT_BEAD_ID) {
                if (BurnActive) {
                    Row->Type = 1;
                    Row->ExpBonus = Event->Exp;
                    Row->AXP = Event->Axp;
                    Row->WarXP = Event->Wexp;
                    Row->DropRate = Event->Drop;
                    Row->SkillExpBonus = Event->SkillExp;
                    Row->ForceWingXP = Event->ForceWingExp;
                    Row->BoxDropRate = Event->BoxDrop;
                } else {
                    Row->ExpBonus = 0;
                    Row->AXP = 0;
                    Row->WarXP = 0;
                    Row->DropRate = 0;
                    Row->SkillExpBonus = 0;
                    Row->ForceWingXP = 0;
                    Row->BoxDropRate = 0;
                }
                break;
            }
        }
        SocketSend(Server->ClientSocket,Client->Connection,Catalog);
        Client->PremiumCatalogSent = true;
        return;
    }
    S2C_DATA_PREMIUM_BENEFITS *Response=PacketInitExtended(S2C_DATA_PREMIUM_BENEFITS);
    Response->Command=S2C_PREMIUM_BENEFITS;
    Timestamp Now = GetTimestamp();
    if (Character->PremiumServiceType && Character->PremiumExpiredAt>=Now &&
        Character->PremiumExpPercent<=100000 && Character->PremiumSkillExpPercent<=100000) {
        Response->ServiceCount=1;
        S2C_DATA_PREMIUM_BENEFIT *Row=PacketAppendStruct(S2C_DATA_PREMIUM_BENEFIT);
        Row->ServiceID=Character->PremiumServiceType;
        Row->ExpBonus=Character->PremiumExpPercent;
        Row->SkillExpBonus=Character->PremiumSkillExpPercent;
        Row->DropRate=Character->PremiumDropRatePercent;
        Row->WarXP=Character->PremiumWarExpPercent;
        Row->AXP=Character->PremiumAXPPercent;
        Row->ForceWingXP=Character->PremiumForceWingExpPercent;
        Row->Inventory1=Character->PremiumInventoryTabs >= 1 ? 1 : 0;
        Row->Inventory2=Character->PremiumInventoryTabs >= 2 ? 1 : 0;
        Row->Inventory3=Character->PremiumInventoryTabs >= 3 ? 1 : 0;
        Row->Inventory4=Character->PremiumInventoryTabs >= 4 ? 1 : 0;
        Row->Inventory5=Character->PremiumInventoryTabs >= 5 ? 1 : 0;
        Row->Inventory6=Character->PremiumInventoryTabs >= 6 ? 1 : 0;
        Row->Warehouse=Character->PremiumWarehouseTabs >= 1 ? 1 : 0;
        Row->RemoteWarehouse=Character->PremiumRemoteWarehouse ? 1 : 0;
        Row->RemoteShop=Character->PremiumRemoteShop ? 1 : 0;
        Row->GPSWarpMask=Character->PremiumGPS || RTCharacterHasBlessingBeadGPS(Character, Now);
        Row->UnlimitedWarp=Character->PremiumGPS ? 1 : 0;
        Row->AuctionHouseItemBonusSlots=(UInt16)Character->PremiumAgentShopSlots;
        Row->AuctionHouseItemBonusQuantity=(UInt16)Character->PremiumAgentShopQuantity;
        Row->RequestAmitySlots=(UInt8)Character->PremiumRequestAmitySlots;
        Row->DungeonPlayTimeIncreased=Character->PremiumDungeonPlayTimeSeconds;
        Row->SkillXPTDummy=1;
    } else {
        Response->ServiceCount=0;
    }

    AppendBlessingBeadBenefits(Server, Response, Character, Now);

    SocketSend(Server->ClientSocket,Client->Connection,Response);
}

CLIENT_PROCEDURE_BINDING(PREMIUM_BENEFITS) {
    if (!Client || !Character || !Packet || !(Client->Flags&CLIENT_FLAGS_VERIFIED) ||
        Client->Account.AccountID<=0 || Client->CharacterDatabaseID<=0 ||
        Client->ClientVersion!=681 || Packet->Signature.Length!=sizeof(*Packet)) return;
    /* Captura oficial 17/11: depois do login, cada pedido do cliente (ao abrir as janelas de Premium/Informacao e depois de comprar)
       recebe so o cabecalho com Result 1 e nenhum registro (13 bytes); o catalogo inteiro vai uma vez. */
    if (Client->PremiumCatalogSent && PremiumCatalogLoad() > 0) {
        S2C_DATA_PREMIUM_BENEFITS *Short=PacketInitExtended(S2C_DATA_PREMIUM_BENEFITS);
        Short->Command=S2C_PREMIUM_BENEFITS;
        Short->Result=1;
        SocketSend(Socket,Connection,Short);
        /* Category 1 (abrir a Customizacao da Perola): o oficial manda em seguida o S2C 2644 com a configuracao fixa, que abre a janela */
        if (Packet->Category == 1) {
            const UInt8* Customizing = NULL;
            Int32 CustomizingLength = BlessingBeadCustomizingData(&Customizing);
            if (CustomizingLength > 0) {
                S2C_DATA_BEAD_CUSTOMIZING_INFO* Info = PacketInit(S2C_DATA_BEAD_CUSTOMIZING_INFO);
                Info->Command = S2C_BEAD_CUSTOMIZING_INFO;
                memcpy(PacketAppendMemory(CustomizingLength), Customizing, (size_t)CustomizingLength);
                SocketSend(Socket,Connection,Info);
            }
        }
        return;
    }
    PremiumServiceSendBenefits(Server,Client,Character);
}
