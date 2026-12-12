#include <stdio.h>
#include <stddef.h>
#include "WorldSvr/ServerDataLoader.c"

int main() {
    printf("sizeof(_ArchiveItemData) = %zu\n", sizeof(struct _ArchiveItemData));
    printf("offset of SlotSize = %zu\n", offsetof(struct _ArchiveItemData, SlotSize));
    printf("offset of ItemType = %zu\n", offsetof(struct _ArchiveItemData, ItemType));
    printf("offset of SellPrice = %zu\n", offsetof(struct _ArchiveItemData, SellPrice));
    printf("offset of BuyPrice = %zu\n", offsetof(struct _ArchiveItemData, BuyPrice));
    return 0;
}
