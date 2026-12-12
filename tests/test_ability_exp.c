#include "RuntimeLib/Runtime.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/PartyExp.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Int32 GuildAPCreditCount;
static Int32 GuildAPCreditCharacter[4];
static UInt32 GuildAPCreditAmount[4];
UInt32 __wrap_GuildCreditMonsterAPContribution(Int32 CharacterID, UInt32 APCount) {
    if (GuildAPCreditCount < 4) {
        GuildAPCreditCharacter[GuildAPCreditCount] = CharacterID;
        GuildAPCreditAmount[GuildAPCreditCount] = APCount;
    }
    GuildAPCreditCount++;
    return APCount;
}

/* AP / AXP (Habilidade da Alma). Blog TDR Nevareth "Runas de Essencia": AXP a partir do nivel 120 ao derrotar monstros,
 * 10.000.000 AXP = 1 AP, limite 700. Captura oficial 20261107-103531 (S2C 174): AP 700 em +50, AXP 9.999.999 em +52 (no limite a
 * barra fica cheia). Pocao da Alma (2848, tipo 101 / subtipo 7): AXP = ItemOptions do slot (57.500.000 vindo do cubo). */
_Static_assert(offsetof(S2C_DATA_SKILL_TO_MOB, AP) == 50, "S2C 174 AP");
_Static_assert(offsetof(S2C_DATA_SKILL_TO_MOB, AXP) == 52, "S2C 174 AXP");
/* S2C 176 (golpe normal), receptor EP42 0x14097A620: HP +11, MP +19, SP +23, tipo +25, AP +70, AXP u64 +72, 93 bytes */
_Static_assert(offsetof(S2C_DATA_ATTACK_TO_MOB, CharacterHP) == 11 && offsetof(S2C_DATA_ATTACK_TO_MOB, AttackType) == 25, "S2C 176 head");
_Static_assert(offsetof(S2C_DATA_ATTACK_TO_MOB, MobHP) == 62, "S2C 176 MobHP");
_Static_assert(offsetof(S2C_DATA_ATTACK_TO_MOB, AP) == 70 && offsetof(S2C_DATA_ATTACK_TO_MOB, AXP) == 72, "S2C 176 AP/AXP");
_Static_assert(sizeof(S2C_DATA_ATTACK_TO_MOB) == 93, "S2C 176 size");

int main(void) {
    int checks = 0;
    #define CHECK(x) do { ++checks; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return EXIT_FAILURE; } } while (0)
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));

    /* 1. Pocao da Alma do cubo: +57.500.000 AXP = 5 AP e 7.500.000 na barra; marca para salvar */
    struct _RTItemData potion = { 0 };
    potion.ItemID = 2848; potion.ItemType = RUNTIME_ITEM_TYPE_IMMEDIATE_REWARD; potion.Options[0] = RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_AXP;
    struct _RTItemSlot slot = { 0 };
    slot.Item.Serial = 527136; slot.ItemOptions = 57500000; slot.SlotIndex = 4;
    character->InventoryInfo.Count = 1; character->InventoryInfo.Slots[0] = slot;
    CHECK(RTItemImmediateReward(runtime, character, &character->InventoryInfo.Slots[0], &potion, NULL));
    CHECK(character->Info.Ability.Point == 5 && character->Info.Ability.Exp == 7500000);
    CHECK(character->InventoryInfo.Count == 0);
    CHECK(character->SyncMask & RUNTIME_CHARACTER_SYNC_INFO);

    /* 2. Monstro: abaixo do 120 nada; 120-129 = 75% do EXP; 170+ = 100% */
    CHECK(RTCharacterAbilityExpRate(119) == 0 && RTCharacterAbilityExpRate(120) == 75 && RTCharacterAbilityExpRate(165) == 95);
    CHECK(RTCharacterAbilityExpRate(200) == 100);
    character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 110;
    CHECK(RTCharacterAddMobAbilityExp(runtime, character, 1000000) == 0 && character->Info.Ability.Exp == 7500000);
    character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 125;
    CHECK(RTCharacterAddMobAbilityExp(runtime, character, 4000000) == 3000000);
    CHECK(character->Info.Ability.Point == 6 && character->Info.Ability.Exp == 500000);

    /* 3. Limite de 700 AP: a barra para em 9.999.999 (como no oficial) */
    character->Info.Ability.Point = 699; character->Info.Ability.Exp = 9000000;
    RTCharacterAddAbilityExp(runtime, character, 25000000);
    CHECK(character->Info.Ability.Point == 700 && character->Info.Ability.Exp == 9999999);
    RTCharacterAddAbilityExp(runtime, character, 57500000);
    CHECK(character->Info.Ability.Point == 700 && character->Info.Ability.Exp == 9999999);

    /* 4. Cada AP conquistado via AXP de monstros credita o personagem individualmente. */
    struct _ClientContext contributor = { 0 };
    contributor.CharacterDatabaseID = 101;
    character->Info.Ability.Point = 5;
    character->Info.Ability.Exp = 9000000;
    ServerAddMobAbilityExpAndGuildContribution(runtime, &contributor, character, 4000000);
    CHECK(character->Info.Ability.Point == 6 && character->Info.Ability.Exp == 2000000);
    CHECK(GuildAPCreditCount == 1 && GuildAPCreditCharacter[0] == 101 && GuildAPCreditAmount[0] == 1);
    ServerAddMobAbilityExpAndGuildContribution(runtime, &contributor, character, 1000000);
    CHECK(GuildAPCreditCount == 1); /* AXP sem completar outro AP não gera ponto. */

    RTCharacterRef partyMember = calloc(1, sizeof(*partyMember));
    struct _ClientContext partyContributor = { 0 };
    partyContributor.CharacterDatabaseID = 202;
    partyMember->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 125;
    partyMember->Info.Ability.Point = 699;
    partyMember->Info.Ability.Exp = 9000000;
    ServerAddMobAbilityExpAndGuildContribution(runtime, &partyContributor, partyMember, 25000000);
    CHECK(partyMember->Info.Ability.Point == 700 && partyMember->Info.Ability.Exp == 9999999);
    CHECK(GuildAPCreditCount == 2 && GuildAPCreditCharacter[1] == 202 && GuildAPCreditAmount[1] == 1);
    ServerAddMobAbilityExpAndGuildContribution(runtime, &partyContributor, partyMember, 25000000);
    CHECK(GuildAPCreditCount == 2); /* O limite de 700 AP não concede contribuição adicional. */

    free(partyMember); free(character); free(runtime);
    printf("PASS ability exp (%d checks)\n", checks);
    return 0;
}
