#include "DispatchShop.h"
#include "ItemPrice.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <string.h>

static struct _RTDispatchOffer kOffers[RUNTIME_DISPATCH_SHOP_MAX_OFFERS];
static Int32 kOfferCount = 0;

/* NULL = valida; senao, o motivo da recusa */
static const Char* DispatchShopReadOffer(RTRuntimeRef Runtime, Archive* Data, Int32 Node, struct _RTDispatchOffer* Offer) {
    Int32 Tab = -1, Count = 0;
    memset(Offer, 0, sizeof(*Offer));
    if (!ParseAttributeInt32(Data, Node, "id", &Offer->ID) || !ParseAttributeInt32(Data, Node, "tab", &Tab) ||
        !ParseAttributeUInt64(Data, Node, "item", &Offer->Item) || !ParseAttributeInt32(Data, Node, "count", &Count) ||
        !ParseAttributeInt32(Data, Node, "cost1", &Offer->CostTypes[0]) || !ParseAttributeInt64(Data, Node, "price1", &Offer->Prices[0])) {
        return "missing attribute";
    }
    /* Opcionais: sem eles, 0 */
    ParseAttributeInt32(Data, Node, "cost2", &Offer->CostTypes[1]);
    ParseAttributeInt64(Data, Node, "price2", &Offer->Prices[1]);
    ParseAttributeInt32(Data, Node, "limit", &Offer->Limit);
    ParseAttributeInt32(Data, Node, "research", &Offer->LabSlot);
    ParseAttributeInt32(Data, Node, "level", &Offer->LabLevel);
    ParseAttributeInt32(Data, Node, "grade", &Offer->Grade);
    if (Tab < 0 || Tab >= RUNTIME_DISPATCH_SHOP_TAB_COUNT) return "invalid tab";
    Offer->Tab = (UInt8)Tab;
    if (!RTDispatchShopOfferIsValid(Offer)) return "invalid cost, limit, research or grade";
    for (Int32 Index = 0; Index < kOfferCount; Index++) if (kOffers[Index].ID == Offer->ID) return "repeated id";

    RTItemDataRef Item = RTRuntimeGetItemDataByIndex(Runtime, (Int32)(Offer->Item & RUNTIME_ITEM_MASK_INDEX));
    if (!Item) return "unknown item";
    const Bool Stackable = Item->ClientMaxStackSize > 1;
    if (Count < 1 || Count > (Stackable ? Item->ClientMaxStackSize : 1)) return "invalid count";
    if (Stackable) {
        if ((UInt64)Count > RTItemStackCountLimit(Item)) return "invalid count";
        Offer->Options = RTItemWithStackCount(Item->ItemType, 0, (UInt64)Count);
    }
    Offer->Options = RTItemNormalizeOptions(Item, Offer->Options);

    /* Comprar com Alz e revender ao NPC nao pode dar lucro */
    if (Offer->CostTypes[0] == 1 && ItemPriceSell(Item, Offer->Item, Offer->Options, (UInt64)Count) > (UInt64)Offer->Prices[0]) {
        return "price below the NPC resale value";
    }
    return NULL;
}

Void DispatchShopLoad(ServerContextRef Server) {
    kOfferCount = 0;
    memset(kOffers, 0, sizeof(kOffers));

    Char FilePath[MAX_PATH] = { 0 };
    PathCombine(Server->Config->WorldSvr.ServerDataPath, "dispatch_shop.xml", FilePath);
    Archive Data = { 0 };
    if (!ServerDataArchiveExists(FilePath) || !ServerDataLoadArchive(&Data, FilePath, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "DISPATCH_SHOP disabled: file missing or invalid: %s", FilePath);
        return;
    }

    UInt16 TabCounts[RUNTIME_DISPATCH_SHOP_TAB_COUNT] = { 0 };
    const Int32 Root = ArchiveNodeGetChildByPath(&Data, -1, "dispatch_shop");
    ArchiveIterator* It = Root >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Root, "item") : NULL;
    for (; It; It = ArchiveQueryNodeIteratorNext(&Data, It)) {
        struct _RTDispatchOffer Offer;
        const Char* Refused = kOfferCount < RUNTIME_DISPATCH_SHOP_MAX_OFFERS
            ? DispatchShopReadOffer(Server->Runtime, &Data, It->Index, &Offer)
            : "too many offers";
        if (Refused) {
            LogMessageFormat(LOG_LEVEL_ERROR, "DISPATCH_SHOP offer ignored: id=%d reason=%s", kOfferCount < RUNTIME_DISPATCH_SHOP_MAX_OFFERS ? Offer.ID : 0, Refused);
            continue;
        }
        Offer.Slot = TabCounts[Offer.Tab]++;
        kOffers[kOfferCount++] = Offer;
    }
    ArchiveUnload(&Data);

    if (!TabCounts[0]) {
        kOfferCount = 0;
        LogMessageFormat(LOG_LEVEL_ERROR, "DISPATCH_SHOP disabled: tab 0 has no valid offer in %s", FilePath);
        return;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "DISPATCH_SHOP loaded: offers=%d tabs=%u,%u,%u,%u,%u,%u", kOfferCount,
        (unsigned)TabCounts[0], (unsigned)TabCounts[1], (unsigned)TabCounts[2], (unsigned)TabCounts[3], (unsigned)TabCounts[4],
        (unsigned)TabCounts[5]);
}

Int32 DispatchShopOffers(const struct _RTDispatchOffer** Offers) {
    *Offers = kOffers;
    return kOfferCount;
}
