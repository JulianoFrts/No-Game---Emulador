#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef struct { uint32_t ItemID, Diamonds, Mileage; } WardrobePrice;
/* Client 681 shopping UI holds ten items; the seven appearance slots are
   independent of this cart capacity. */
enum { WARDROBE_CART_CAPACITY = 10 };
/* S2C3019 receiver 0x14028aeac: active +6, account value +10,
   count +14, records +18; 0x1402963fc reads four UInt32 per entry. */
static inline size_t WardrobeBuildList(void* Data, size_t Capacity, uint32_t Mileage,
    const WardrobePrice* Prices, size_t Count) {
    if (!Data || Count>4094 || (Count && !Prices) || Mileage>2147483647U) return 0;
    size_t Length=18+16*Count;
    if (Capacity<Length) return 0;
    for (size_t I=0; I<Count; I++) if (!Prices[I].ItemID || !Prices[I].Diamonds || Prices[I].Diamonds>61356675U) return 0;
    uint8_t* B=Data; memset(B,0,Length);
    uint16_t Magic=0xb7e2, Size=(uint16_t)Length, Command=3019;
    uint32_t Active=1, N=(uint32_t)Count;
    memcpy(B,&Magic,2); memcpy(B+2,&Size,2); memcpy(B+4,&Command,2);
    memcpy(B+6,&Active,4); memcpy(B+10,&Mileage,4); memcpy(B+14,&N,4);
    for (size_t I=0; I<Count; I++) {
        memcpy(B+18+16*I,&Prices[I].ItemID,4);
        memcpy(B+22+16*I,&Prices[I].Mileage,4);
        memcpy(B+26+16*I,&Prices[I].Diamonds,4);
    }
    return Length;
}

/* Client 681 sender 0x14028a224: C2S3021 = 23 + 5*count bytes.
   Payment bytes are preserved verbatim until their UI mapping is verified.
   The final two client totals are intentionally not used for charging. */
typedef struct {
    uint32_t Count;
    uint32_t Items[WARDROBE_CART_CAPACITY];
    uint8_t Payment[WARDROBE_CART_CAPACITY];
    uint8_t Mode;
} WardrobeCart;

static inline int WardrobeParseCart(const void* Data, size_t Length, WardrobeCart* Cart) {
    if (!Data || !Cart || Length < 28) return 0;
    const uint8_t* B = Data;
    uint16_t Declared, Command;
    uint32_t Count;
    memcpy(&Declared,B+2,2); memcpy(&Command,B+8,2); memcpy(&Count,B+11,4);
    if (B[0]!=0xe2 || B[1]!=0xb7 || Declared!=Length || Command!=3021 ||
        Count<1 || Count>WARDROBE_CART_CAPACITY || Length!=23+5*Count) return 0;
    WardrobeCart Next = {0}; Next.Count=Count; Next.Mode=B[10];
    for (uint32_t I=0; I<Count; I++) {
        memcpy(&Next.Items[I],B+15+5*I,4); Next.Payment[I]=B[19+5*I];
        if (!Next.Items[I]) return 0;
        for (uint32_t J=0; J<I; J++) if (Next.Items[J]==Next.Items[I]) return 0;
    }
    *Cart=Next;
    return 1;
}
