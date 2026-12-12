#include "RuntimeLib/Runtime.h"
#include "RuntimeLib/YulExchange.h"
#include "RuntimeLib/YulTokenUpgrade.h"

RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 index) {
    return index == RT_YUL_TOKEN_HIGH || index == 1 || index == 125 ? &runtime->ItemData[0] : NULL;
}

int main(void) {
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(runtime && character);
    UInt64 *alz = &character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    *alz = 5000000;
    RTYulOffer purchase = {.Item.Serial = RT_YUL_TOKEN_HIGH, .Days = 7, .Alz = 5000000};
    assert(RTYulExchange(runtime, character, &purchase, 2, NULL, 0, time(NULL)));
    assert(*alz == 0);
    RTItemSlotRef token = RTInventoryGetSlot(runtime, &character->InventoryInfo, 2);
    assert(token && token->ItemDuration.Month && token->Item.UpgradeLevel == 0);
    assert(!RTYulExchange(runtime, character, &purchase, 3, NULL, 0, time(NULL)));

    struct _RTItemSlot core = {.Item.Serial = 1, .SlotIndex = 3};
    assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &core));
    RTYulOffer exchange = {.Item.Serial = 125, .CostCount = 2,
        .Costs = {{.Item.Serial = RT_YUL_TOKEN_HIGH, .Count = 1}, {.Item.Serial = 1, .Count = 1}}};
    UInt16 duplicate[] = {2, 2};
    const struct _RTCharacterInventoryInfo snapshot = character->InventoryInfo;
    assert(!RTYulExchange(runtime, character, &exchange, 4, duplicate, 2, time(NULL)));
    UInt16 prices[] = {2, 3};
    assert(!RTYulExchange(runtime, character, &exchange, 3, prices, 2, time(NULL)));
    assert(!RTYulExchange(runtime, character, &exchange, 4, prices, 2, time(NULL) + 8 * 86400));
    assert(memcmp(&snapshot, &character->InventoryInfo, sizeof(snapshot)) == 0);
    assert(RTYulExchange(runtime, character, &exchange, 4, prices, 2, time(NULL)));
    assert(character->InventoryInfo.Count == 1);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 4)->Item.Serial == 125);
    free(character);
    free(runtime);
    return 0;
}
