#include "Character.h"
#include "Item.h"
#include "Inventory.h"
#include "Runtime.h"
#include "ForceWing.h"
#include "HonorMedalSystem.h"
#include "Myth.h"
#include <RuntimeDataLib/RuntimeDataLoader.h>
#include <time.h>
#include <stdlib.h>

RUNTIME_ITEM_PROCEDURE_BINDING(RTItemStub) {
	return false;
}

/* Agua Sagrada (tipo 169, 33556371, premio da missao "Grande conquista de Vovo Yerte"): libera a Asa Arcana, uma vez por personagem.
   Nivel minimo no ForceWing.enc (130). O cliente apaga o slot sozinho quando o S2C 285 volta com sucesso (0x1408976F4). */
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemHolyWater) {
	if (!RTCharacterEnableForceWing(Runtime, Character)) return false;
	RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
	return true;
}

static const UInt64 kDefaultExpValues[21] = {
	5000ULL, 10500ULL, 24500ULL, 41000ULL, 61000ULL, 90000ULL, 450000ULL, 900000ULL,
	2799857ULL, 6855892ULL, 22694311ULL, 65137754ULL, 104201199ULL, 119831379ULL,
	140202714ULL, 166841229ULL, 201877887ULL, 246291023ULL, 302937958ULL, 375643068ULL,
	469553834ULL
};

static const UInt64 kDefaultOxpValues[10] = {
	237212024ULL, 291465942ULL, 332761752ULL, 360869076ULL, 404424049ULL,
	477979021ULL, 545122993ULL, 610937128ULL, 674858586ULL, 762931883ULL
};

static const UInt64 kDefaultHonorValues[16] = {
	8000ULL, 17000ULL, 25000ULL, 40000ULL, 60000ULL, 80000ULL, 120000ULL, 210000ULL,
	310000ULL, 370000ULL, 510000ULL, 600000ULL, 700000ULL, 800000ULL, 950000ULL, 1100000ULL
};

/* Tipo 175 (Elixir da Alianca, Elixir EXP/OXP/Honra/Mitico, Insignia...): recompensa imediata. A quantidade fica nos 16 bits de baixo
   das opcoes e o valor acima deles (cliente EP42 sub_1409E50FC, ramo 0xAF: +0x188 = opcoes & 0xFFFF, +0xC0 = (opcoes >> 16) &
   0x7FFFFFFFFFFF; Leilao oficial 17/11: Elixir da Alianca Nv.4 (Medalha) = 0x640001 = 100 pontos, 1 unidade). A opcao 0 do item.enc
   escolhe a recompensa: 2 EXP, 6 Honra, 12 Medalha de Honra, 13 OXP, 14 Asa, 15 Insignia Dourada, 16 MXP, 17 Insignia de Platina,
   18 Despacho. Para itens da loja de cupom com Options[0] == 0, o tipo e inferido pelo ItemID. */
static Bool RTItemStackableReward(RTRuntimeRef Runtime, RTCharacterRef Character, RTItemSlotRef ItemSlot, RTItemDataRef ItemData) {
	UInt64 Count = ItemSlot->ItemOptions & 0xFFFFULL;
	UInt64 Amount = (ItemSlot->ItemOptions >> 16) & 0x7FFFFFFFFFFFULL;
	if (Count == 0) Count = 1;

	Int32 Subtype = ItemData->Options[0];
	UInt32 ItemID = (UInt32)ItemData->ItemID;

	if (Subtype == 0) {
		if ((ItemID >= 33556964 && ItemID <= 33556984) ||
			ItemID == 33556680 || ItemID == 33556778 || ItemID == 33556783 || ItemID == 33556788 ||
			ItemID == 33557401 || ItemID == 67109331) {
			Subtype = RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_EXP;
		} else if ((ItemID >= 33556954 && ItemID <= 33556963) ||
				   ItemID == 33556683 || ItemID == 33556781 || ItemID == 33556786 || ItemID == 33556791 ||
				   ItemID == 33557403 || ItemID == 67109330) {
			Subtype = 13; /* OXP */
		} else if ((ItemID >= 33556938 && ItemID <= 33556953) ||
				   ItemID == 33556681 || ItemID == 33556779 || ItemID == 33556784 || ItemID == 33556789 ||
				   ItemID == 33557402 || (ItemID >= 67109263 && ItemID <= 67109267)) {
			Subtype = RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_HONOR;
		} else if (ItemID == 33556682 || ItemID == 33556780 || ItemID == 33556785 || ItemID == 33556790 ||
				   (ItemID >= 67109260 && ItemID <= 67109262)) {
			Subtype = RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_MEDALSCORE;
		} else if (ItemID == 33556684 || ItemID == 33556782 || ItemID == 33556787 || ItemID == 33556792 ||
				   ItemID == 33556820 || ItemID == 33556883 || ItemID == 67109258 || ItemID == 67109259) {
			Subtype = 14; /* Asa */
		} else if (ItemID == 33556850 || (ItemID >= 67109252 && ItemID <= 67109254)) {
			Subtype = 15; /* Pontos de Insignia Dourada */
		} else if ((ItemID >= RUNTIME_ITEM_ID_MYTH_ELIXIR_FIRST && ItemID <= RUNTIME_ITEM_ID_MYTH_ELIXIR_LAST) || ItemID == RUNTIME_ITEM_ID_ALLIANCE_MYTH_ELIXIR) {
			Subtype = RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_MXP;
		}
	}

	if (Amount == 0) {
		if (ItemID >= 33556964 && ItemID <= 33556984) {
			Amount = kDefaultExpValues[ItemID - 33556964];
		} else if (ItemID >= 33556954 && ItemID <= 33556963) {
			Amount = kDefaultOxpValues[ItemID - 33556954];
		} else if (ItemID >= 33556938 && ItemID <= 33556953) {
			Amount = kDefaultHonorValues[ItemID - 33556938];
		} else if (ItemID == 33556820) {
			Amount = 1000ULL;
		} else if (ItemID == 33556066 || ItemID == 33556682) {
			Amount = 100ULL;
		} else if ((ItemID >= RUNTIME_ITEM_ID_MYTH_ELIXIR_FIRST && ItemID <= RUNTIME_ITEM_ID_MYTH_ELIXIR_LAST) || ItemID == RUNTIME_ITEM_ID_ALLIANCE_MYTH_ELIXIR) {
			Amount = 1000ULL;
		}
	}
	if (Amount == 0) return false;

	switch (Subtype) {
	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_EXP: {
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level >= 200) return false;
		Int32 MinLevel = ItemData->MinLevel > 0 ? (Int32)ItemData->MinLevel : (ItemData->Options[8] > 0 ? ItemData->Options[8] : 1);
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < MinLevel) return false;
		RTCharacterAddExp(Runtime, Character, Amount);
		break;
	}

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_HONOR: {
		Int32 ReqRank = 1;
		if (ItemID >= 33556939 && ItemID <= 33556953) {
			ReqRank = 5 + (Int32)(ItemID - 33556939);
		} else if (ItemID == 33556938) {
			ReqRank = 1;
		} else if (ItemData->Options[8] > 0) {
			ReqRank = ItemData->Options[8];
		}
		if (Character->Info.Honor.Rank < ReqRank) return false;
		RTDataHonorLevelFormulaRef MaxFormula = RTRuntimeDataHonorLevelFormulaGet(Runtime->Context, 30);
		if (MaxFormula && Character->Info.Honor.Rank >= 30 && Character->Info.Honor.Point >= MaxFormula->MaxPoint) return false;
		RTCharacterAddHonorPoint(Runtime, Character, (Int64)Amount);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
		break;
	}

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_MEDALSCORE: {
		Int32 MinLevel = ItemData->Options[8] > 0 ? ItemData->Options[8] : 200;
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < MinLevel) return false;
		if (!RTCharacterHonorMedalAddScore(Runtime, Character, (Int64)Amount)) return false;
		break;
	}

	case 13: /* OXP */ {
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < 200) return false;
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level >= 100) return false;
		Int32 MinOverlord = 1;
		if (ItemID >= 33556954 && ItemID <= 33556963) {
			Int32 TierIdx = (Int32)(ItemID - 33556954);
			MinOverlord = (TierIdx == 0) ? 1 : (TierIdx * 10 + 1);
		} else if (ItemData->Options[9] > 0) {
			MinOverlord = ItemData->Options[9];
		}
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < MinOverlord) return false;
		if (!RTCharacterAddOverlordExp(Runtime, Character, Amount)) return false;
		break;
	}

	case 14: /* EXP da Asa */ {
		Int32 MinLevel = ItemData->Options[8] > 0 ? ItemData->Options[8] : 130;
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < MinLevel) return false;
		if (Character->ForceWingInfo.Info.Grade < 1) return false;
		RTDataForceWingGradeInfoRef GradeInfo = RTRuntimeDataForceWingGradeInfoGet(Runtime->Context, Character->ForceWingInfo.Info.Grade);
		if (GradeInfo && Character->ForceWingInfo.Info.Level >= GradeInfo->MaxLevel) return false;
		RTCharacterAddWingExp(Runtime, Character, Amount);
		break;
	}

	case 15: /* Pontos de Insignia Dourada */
		Character->MeritInfo.GoldPoints += (Int32)MIN(Amount, (UInt64)0x7FFFFFFF);
		Character->MeritInfo.Dirty = true;
		break;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_MXP: {
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < 200) return false;
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < 100) return false;
		if (!RTCharacterCanStartMyth(Runtime, Character) || Character->MythInfo.Level < 1) return false;
		if (Character->MythInfo.Level >= RUNTIME_CHARACTER_MAX_MYTH_LEVEL) return false;
		RTCharacterAddMythExp(Runtime, Character, Amount);
		break;
	}

	default:
		return false;
	}

	if (Count > 1) ItemSlot->ItemOptions -= 1;
	else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	return true;
}

RUNTIME_ITEM_PROCEDURE_BINDING(RTItemPotion) {
	/* TODO: Send notification event in character!
	S2C_DATA_CHARACTER_UPDATE* Notification = PacketInit(S2C_DATA_CHARACTER_UPDATE);
	Notification->Command = S2C_CHARACTER_UPDATE;

	switch (ItemData->Options[0]) {
	case RUNTIME_ITEM_POTION_TYPE_HP:
		RTCharacterAddHP(Runtime, Character, ItemData->Options[4]);
		Notification->Type = S2C_DATA_CHARACTER_UPDATE_TYPE_HPPOTION;
		Notification->HP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
		break;

	case RUNTIME_ITEM_POTION_TYPE_MP:
		RTCharacterAddMP(Runtime, Character, ItemData->Options[4]);
		Notification->Type = S2C_DATA_CHARACTER_UPDATE_TYPE_MPPOTION;
		Notification->MP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
		break;

	case RUNTIME_ITEM_POTION_TYPE_SP:
		break;

	default:
		goto error;
	}
	*/

	/* Tipo 175 (Elixir da Alianca/Honra/OXP/Asa/Insignia/Mitico/Despacho): a opcao 0 e outro subtipo (2 EXP, 6 Honra, 12 Medalha, 13 OXP,
	   14 Asa, 15/17 Insignia, 16 MXP, 18 Despacho) e a quantidade nao esta no item.enc; antes caia no HP/MP abaixo (Alianca EXP = "MP +0") */
	if (ItemData->ItemType == RUNTIME_ITEM_TYPE_POTION_STACKABLE) return RTItemStackableReward(Runtime, Character, ItemSlot, ItemData);

	/* Usado pelos subtipos de status: valores iniciais da classe (os mesmos da criacao do personagem) */
	Int32 Style = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
	RTDataCharacterInitStatRef InitStat = RTRuntimeDataCharacterInitStatGet(Runtime->Context, Style);
	Int32 BaseStat[3] = { InitStat ? InitStat->Str : 0, InitStat ? InitStat->Dex : 0, InitStat ? InitStat->Int : 0 };

	/* Captura oficial 16/11: o 287 tipo 1/2 leva em +16 as opcoes que sobram na pilha (HP 350; 0 quando a ultima unidade sai) e e
	   so com ele que o cliente EP42 desconta a pocao (o 285 nao mexe no slot) */
	/* RTCharacterNotifyData consome o valor (volta a 0), entao so e gravado logo antes do aviso da pocao */
	UInt64 RemainingOptions = ItemData->MaxStackSize > 0 ? (ItemSlot->ItemOptions > 1 ? ItemSlot->ItemOptions - 1 : 0) : ItemSlot->ItemOptions;

	switch (ItemData->Options[0]) {
		case RUNTIME_ITEM_SUBTYPE_POTION_HP:
		case 8:  /* Capsula de Vida: HP da opcao 4 */
		case 10: /* Agua Sagrada da Vitalidade: HP da opcao 4 */
			if (!RTCharacterIsAlive(Runtime, Character)) return false;
			Character->PotionItemOptions = RemainingOptions;
			RTCharacterAddHP(Runtime, Character, ItemData->Options[4], true);
			break;

		case 4: { /* Pocao da Extracao: tira a opcao 4 de pontos do status da opcao 8 (2 FOR, 3 DES, 4 INT) e devolve como pontos livres */
			Int32 Stat = ItemData->Options[8] - 2;
			if (Stat < RUNTIME_CHARACTER_STAT_STR || Stat > RUNTIME_CHARACTER_STAT_INT) return false;
			Int32 Removed = MIN(ItemData->Options[4], (Int32)Character->Info.Stat[Stat] - BaseStat[Stat]);
			if (Removed <= 0) return false;
			Character->Info.Stat[Stat] -= (UInt16)Removed;
			Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] += (UInt16)Removed;
			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
			RTCharacterInitializeAttributes(Runtime, Character);
			break;
		}

		case 5: /* Pocao de Gloria: pontos de Honra da opcao 4 (10/100/1000) */
			RTCharacterAddHonorPoint(Runtime, Character, ItemData->Options[4]);
			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
			break;

		case 11: { /* Pocao de Resetar Status: FOR/DES/INT voltam ao inicial da classe e o resto vira ponto livre */
			Int32 Returned = 0;
			for (Int32 Stat = RUNTIME_CHARACTER_STAT_STR; Stat <= RUNTIME_CHARACTER_STAT_INT; Stat++) {
				Int32 Extra = (Int32)Character->Info.Stat[Stat] - BaseStat[Stat];
				if (Extra <= 0) continue;
				Character->Info.Stat[Stat] = (UInt16)BaseStat[Stat];
				Returned += Extra;
			}
			if (Returned <= 0) return false;
			Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] += (UInt16)Returned;
			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
			RTCharacterInitializeAttributes(Runtime, Character);
			break;
		}

		case RUNTIME_ITEM_SUBTYPE_POTION_MP:
			if (!RTCharacterIsAlive(Runtime, Character)) return false;
			Character->PotionItemOptions = RemainingOptions;
			RTCharacterAddMP(Runtime, Character, ItemData->Options[4], true);
			break;

		case RUNTIME_ITEM_SUBTYPE_POTION_SP:
			/* Captura oficial 17/11 (Furia): S2C 287 tipo 5 com o SP novo em +41, antes do 285; sai mesmo com o SP cheio */
			Character->PotionItemOptions = RemainingOptions;
			RTCharacterAddSPPotion(Runtime, Character, ItemData->Options[4]);
			break;

		case RUNTIME_ITEM_SUBTYPE_POTION_BP:
			/* Pocao de Comando (Nv. 1..5, Options[0] = 13, Options[4] = 1000..10000): exige Representante e BP abaixo de 10.000 */
			if (!RTCharacterIsAlive(Runtime, Character) ||
				!Character->IsGuildRepresentative ||
				ItemData->Options[4] <= 0 ||
				Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] >= Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_MAX]) {
				return false;
			}
			RTCharacterAddBP(Runtime, Character, ItemData->Options[4], true);
			break;

		default:
			return false;
	}

	if (ItemData->MaxStackSize > 0) {
		// ItemOptions is unsigned: subtracting from 0 used to wrap to a huge value shown as a negative quantity.
		// A stack never goes below 1; when the last unit is used (or the stack is already empty) the item is removed.
		if (ItemSlot->ItemOptions > 1) {
			ItemSlot->ItemOptions -= 1;
		}
		else {
			RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);
		}

		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	}
	else {
		// Inexhaustible items (MaxStackSize == 0) are not consumed or deleted on use
	}

	return true;
}

/* Pocoes de buff (15/11: o tipo 27 caia no RTItemPotion, que le a opcao 0 como HP/MP/SP; os tipos 83/108/137/152 eram stub).
   Opcao 8 = duracao em ms (tooltip "Duracao 300.0 Seg."), opcao 6 = recarga (o cliente controla).
   - 27: opcao 0 = codigo do atributo, valor em PotionBuffValues.h (o item.enc EP42 nao traz o valor)
   - 83/108/137: opcao 0 = value_id do multibuff.enc (MultiBuffData.h), opcao 5 = grupo (mesmo grupo substitui)
   - 152: opcao 0 = skill de buff (Bencao do GM: skills 460/461/462/587/693), nivel 1 */
#include "MultiBuffData.h"
#include "PotionBuffValues.h"
#define RUNTIME_POTION_BUFF_BASE 910000 /* >= BM3_SYNERGY_BUFF_BASE: sem S2C 289 de fim (o cliente controla o icone da pocao) */

static const struct _RTPotionBuffValue* RTItemPotionBuffValueFind(Int32 ItemID) {
	for (size_t Index = 0; Index < sizeof(kRTPotionBuffValues) / sizeof(kRTPotionBuffValues[0]); Index++) {
		if (kRTPotionBuffValues[Index].ItemID == ItemID) return &kRTPotionBuffValues[Index];
	}
	return NULL;
}

UInt64 RTItemNormalizeOptions(RTItemDataRef ItemData, UInt64 Options) {
	/* Orbe do Dragao (bau da dungeon 4352): item de quest tipo 19, o cliente EP42 (sub_1409EBAAC) compara as opcoes cruas com o
	   id 2192. A forma deslocada (2192 << 7 | 1), gravada pelo drop de quest, vira o valor cru. */
	if (ItemData && ItemData->ItemID == RUNTIME_ITEM_DRAGON_ORB_ID && Options == RTQuestItemOptions(RUNTIME_ITEM_DRAGON_ORB_OPTION, 1)) {
		return RUNTIME_ITEM_DRAGON_ORB_OPTION;
	}
	if (!ItemData || (Options >> 7) != 0) return Options;
	/* Nucleo que nao empilha: a "quantidade 1" vinda de drop ou loja vira 0 */
	if (Options == 1 && ItemData->MaxStackSize <= 1 && RTItemTypeIsCore((UInt32)ItemData->ItemType)) return 0;
	if (ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_S && ItemData->MaxStackSize > 1) {
		// These Chloe materials have a single required option in request.enc and are
		// obtained from extraction or Chloe rewards (e.g. recipe 114 grants 618:148:1).
		switch (ItemData->ItemID) {
			case 606: case 607: case 608: case 609: case 610: case 611: case 613:
			case 617: case 618: case 619: case 620: case 621: case 622: case 624:
			case 628: case 629: case 630: case 631: case 633: case 635: case 681: case 1200:
			case 2810: case 2811: case 2813: case 3802:
			case 3898: case 3899: case 3900: case 3901: case 3902: case 4071:
			case 33554644: case 33554725: case 33555044: case 33555350: case 33555351: case 33555352:
				return RTQuestItemOptions(1, MAX(1, RTQuestItemGetCount(Options)));
		}
	}
	if (ItemData->ItemType != RUNTIME_ITEM_TYPE_POTION_SPECIAL) return Options;
	const struct _RTPotionBuffValue* Value = RTItemPotionBuffValueFind(ItemData->ItemID);
	if (!Value || Value->ForceValue <= 0) return Options;
	UInt64 Count = Options & 0x7FULL;
	return ((UInt64)Value->ForceValue << 7) | (Count > 0 ? Count : 1);
}

/* O dialogo "Usar Item" do cliente (Quantidade 36/36) manda o pedido 285 com a quantidade em um u32 logo depois do slot (captura oficial
   20261128-212240: slot, 36, 23). O servidor so gastava uma unidade por pedido, e o Mitico subia bem menos do que a previa do cliente. */
UInt32 RTItemStackableRewardRequestQuantity(const UInt8* Data, UInt32 DataLength, UInt64 SlotOptions) {
	UInt32 Count = (UInt32)(SlotOptions & 0xFFFFULL);
	if (Count == 0) Count = 1;
	if (!Data || DataLength < sizeof(UInt32)) return 1;
	UInt32 Requested = 0;
	memcpy(&Requested, Data, sizeof(Requested));
	return (Requested >= 1 && Requested <= Count) ? Requested : 1;
}

/* A primeira unidade sai pelo uso normal; aqui saem as extras, relendo o slot a cada uma (a ultima unidade apaga o slot) */
UInt32 RTItemStackableRewardRepeat(RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 SlotIndex,
								   RTItemDataRef ItemData, UInt32 ItemIndex, UInt32 Extra) {
	if (!Runtime || !Character || !ItemData || ItemData->ItemType != RUNTIME_ITEM_TYPE_POTION_STACKABLE) return 0;
	UInt32 Done = 0;
	while (Done < Extra) {
		RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
		if (!Slot || (UInt32)Slot->Item.ID != ItemIndex) break;
		if (!RTItemPotion(Runtime, Character, Slot, ItemData, NULL)) break;
		Done++;
	}
	return Done;
}

RUNTIME_ITEM_PROCEDURE_BINDING(RTItemBuffPotion) {
	if (!RTCharacterIsAlive(Runtime, Character)) return false;
	Timestamp Now = GetMonotonicMilliseconds();
	Int32 Duration = ItemData->Options[8] > 0 ? ItemData->Options[8] : 180000;
	Bool Added = false;
	/* Tipo 27: quantidade nos 7 bits de baixo, valor do buff acima (o mesmo que o tooltip do cliente mostra) */
	Bool LowCount = RTItemTypeHasLowCount(ItemData->ItemType);

	if (ItemData->ItemType == RUNTIME_ITEM_TYPE_POTION_BUFF_SKILL) {
		RTCharacterSkillDataRef Skill = RTRuntimeGetCharacterSkillDataByID(Runtime, ItemData->Options[0]);
		if (!Skill) return false;
		Added = RTBuffListAdd(&Character->BuffList, Skill, 1, Now);
	} else {
		struct _RTCharacterSkillData Data = { 0 };
		if (ItemData->ItemType == RUNTIME_ITEM_TYPE_POTION_SPECIAL) {
			Data.SkillID = RUNTIME_POTION_BUFF_BASE + ItemData->Options[0];
			const struct _RTPotionBuffValue* Entry = RTItemPotionBuffValueFind(ItemData->ItemID);
			Int32 ItemValue = (Int32)MIN(ItemSlot->ItemOptions >> 7, (UInt64)0x7FFFFFFF);
			if (Entry || ItemValue > 0) {
				struct _RTSkillValueData* Value = &Data.Values[Data.ValueCount++];
				Value->ForceID = Entry ? Entry->ForceCode : ItemData->Options[0]; /* opcao 0 = codigo do atributo */
				Value->Value[1] = (ItemValue > 0 ? ItemValue : Entry->ForceValue) * 10; /* RTBuffListAdd: (a * nivel + b) / 10 */
				Value->Duration[1] = Duration;
				Value->ValueType = Entry ? Entry->ValueType : 1;
			}
		} else {
			Data.SkillID = RUNTIME_POTION_BUFF_BASE + 1000 + (ItemData->Options[5] > 0 ? ItemData->Options[5] : ItemData->Options[0]);
			for (size_t Index = 0; Index < sizeof(kRTMultiBuffValues) / sizeof(kRTMultiBuffValues[0]) && Data.ValueCount < RUNTIME_SKILL_MAX_VALUE_COUNT; Index++) {
				if (kRTMultiBuffValues[Index].ValueID != ItemData->Options[0]) continue;
				struct _RTSkillValueData* Value = &Data.Values[Data.ValueCount++];
				Value->ForceID = kRTMultiBuffValues[Index].ForceCode;
				Value->Value[1] = kRTMultiBuffValues[Index].ForceValue * 10;
				Value->Duration[1] = Duration;
				Value->ValueType = kRTMultiBuffValues[Index].ValueType;
			}
		}
		if (Data.ValueCount < 1) return false;
		Added = RTBuffListAdd(&Character->BuffList, &Data, 1, Now);
	}
	if (!Added) return false;

	RTCharacterInitializeAttributes(Runtime, Character);
	UInt64 Count = LowCount ? (ItemSlot->ItemOptions & 0x7FULL) : ItemSlot->ItemOptions;
	if (Count > 1) ItemSlot->ItemOptions -= 1;
	else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	return true;
}

/* Talisma da Ressurreicao (tipo 42: 939, 940 Porcao, 3588 Aprimorado, 33555048 Hiper). Cliente EP42: o botao "Usar Talisma" da tela de
   morte (0x14038719c) usa o item pelo USE_ITEM (285) e a resposta e o mesmo 285; o receptor (0x1408fb04c) despacha pela chave da janela
   (0x17 Talisma, 0x33 Aprimorado, 0x36 Hiper -> 0x140894af8): byte +6 = 0 mostra a msg 714/1609 e revive no lugar. Opcao 0 = % de
   HP/MP ao reviver (100 talisma, 50 porcao). O Aprimorado e o Hiper mantem os buffs (0x1407CC888, +5881). Os limites do cliente (1 por
   calabouco, 10 por guerra, msg 773/774) ainda nao sao contados. */
RUNTIME_ITEM_PROCEDURE_BINDING(RTItemResurrection) {
	enum { ENHANCED_TALISMAN = 3588, HYPER_TALISMAN = 33555048 };
	Bool KeepBuffs = ItemData->ItemID == ENHANCED_TALISMAN || ItemData->ItemID == HYPER_TALISMAN;
	if (!RTCharacterReviveInPlace(Runtime, Character, ItemData->Options[0] > 0 ? ItemData->Options[0] : 100, KeepBuffs)) return false;

	if (ItemSlot->ItemOptions > 1) ItemSlot->ItemOptions -= 1;
	else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
	return true;
}

RUNTIME_ITEM_PROCEDURE_BINDING(RTItemSkillBook) {
    struct {
        UInt8 SkillSlotIndex;
    } *Data = Payload;

    RTCharacterSkillDataRef SkillData = RTRuntimeGetCharacterSkillDataByID(Runtime, ItemData->Options[0]);
    if (!SkillData) return false;

    if (SkillData->SkillGroup == RUNTIME_SKILL_GROUP_BATTLE_MODE) {
        RTSkillLevelDataRef Requirements = RTRuntimeGetSkillLevelDataByID(Runtime, SkillData->SkillID, 1);
        Int32 BattleStyle = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
        if (!Requirements || BattleStyle < 1 || BattleStyle > RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX ||
            Requirements->BattleStyles[BattleStyle - 1] <= 0 ||
            Character->Info.Skill.Rank < Requirements->SkillRank ||
            (Character->Info.Skill.Rank == Requirements->SkillRank && Character->Info.Skill.Level < Requirements->SkillRankPoint) ||
            RTCharacterGetSkillSlotBySkillID(Runtime, Character, SkillData->SkillID)) return false;
    }

    RTSkillSlotRef SkillSlot = RTCharacterGetSkillSlotByIndex(Runtime, Character, Data->SkillSlotIndex);
    if (SkillSlot) return false;

    // TODO: Check if ItemOptions begins at 0 for Level 1

    Int32 SkillLevel = MAX(1, ItemSlot->ItemOptions);
    SkillSlot = RTCharacterAddSkillSlot(Runtime, Character, SkillData->SkillID, SkillLevel, Data->SkillSlotIndex);
    if (!SkillSlot) return false;

    RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    return true;
}

RUNTIME_ITEM_PROCEDURE_BINDING(RTItemImmediateReward) {
	/* Amplificador Mitico (33557367..33557376 "Abaixo de Nv X" e 33557377 "Altissimo"): concede percentual (normalmente 2%) da
	   barra de MXP do nivel atual. Limite de MNv pelo LimitMLv do item.enc (11..91; -1 = sem limite; Altissimo = 91) */
	if (ItemData->ItemID >= RUNTIME_ITEM_ID_MYTH_AMPLIFIER_FIRST && ItemData->ItemID <= RUNTIME_ITEM_ID_MYTH_AMPLIFIER_LAST) {
		Int32 MinLevel = ItemData->Options[8] > 0 ? ItemData->Options[8] : 200;
		Int32 MinOverlord = ItemData->Options[9] > 0 ? ItemData->Options[9] : 100;
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < MinLevel) return false;
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < MinOverlord) return false;
		if (!RTCharacterCanStartMyth(Runtime, Character) || Character->MythInfo.Level < 1) return false;
		if (Character->MythInfo.Level >= RUNTIME_CHARACTER_MAX_MYTH_LEVEL) return false;

		Int32 MaxMlv = RUNTIME_CHARACTER_MAX_MYTH_LEVEL;
		if (ItemData->LimitMythLevel > 0) {
			MaxMlv = ItemData->LimitMythLevel;
		} else if (ItemData->LimitMythLevel == 0) {
			/* Sem o campo (dados antigos/testes): mesma escada do nome, 11, 21 ... 91 */
			Int32 Step = (Int32)(ItemData->ItemID - RUNTIME_ITEM_ID_MYTH_AMPLIFIER_FIRST);
			MaxMlv = (Step < 9) ? (Step + 1) * 10 + 1 : (Step == 10 ? 91 : RUNTIME_CHARACTER_MAX_MYTH_LEVEL);
		}
		if (Character->MythInfo.Level >= MaxMlv) return false;

		RTDataMythExpRef ExpRow = RTRuntimeDataMythExpGet(Runtime->Context, Character->MythInfo.Level);
		if (!ExpRow || ExpRow->RequiredExp == 0) return false;
		UInt64 ScaledReq = RTCharacterGetMythScaledReqExp(Runtime->Context, MAX(1, (Int32)Character->MythInfo.Level), Character->MythInfo.RebirthCount);
		if (ScaledReq == 0) return false;

		UInt64 Percent = RUNTIME_ITEM_MYTH_AMPLIFIER_DEFAULT_PERCENT;
		if ((ItemSlot->ItemOptions >> 16) > 0 && (ItemSlot->ItemOptions >> 16) <= 100) {
			Percent = ItemSlot->ItemOptions >> 16;
		} else if ((ItemSlot->ItemOptions & 0xFFFFULL) > 0 && (ItemSlot->ItemOptions & 0xFFFFULL) <= 100) {
			Percent = ItemSlot->ItemOptions & 0xFFFFULL;
		} else if (ItemSlot->ItemOptions > 0 && ItemSlot->ItemOptions <= 100) {
			Percent = ItemSlot->ItemOptions;
		}

		UInt64 AddedExp = (ScaledReq * Percent) / 100ULL;
		if (AddedExp == 0) AddedExp = 1ULL;

		RTCharacterAddMythExp(Runtime, Character, AddedExp);
		RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
		return true;
	}

	switch (ItemData->Options[0]) {
	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_ALZ:
		RTCharacterAddCurrency(Runtime, Character, RUNTIME_CHARACTER_CURRENCY_ALZ, ItemSlot->ItemOptions);
		break;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_EXP:
		if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level >= 200) return false;
		RTCharacterAddExp(Runtime, Character, ItemSlot->ItemOptions);
		break;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_SKILLEXP:
		RTCharacterAddSkillExp(Runtime, Character, ItemSlot->ItemOptions);
		break;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_PETEXP:
		UNIMPLEMENTED;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_GUILDEXP:
		UNIMPLEMENTED;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_HONOR:
		RTCharacterAddHonorPoint(Runtime, Character, ItemSlot->ItemOptions);
		break;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_AXP:
		RTCharacterAddAbilityExp(Runtime, Character, ItemSlot->ItemOptions);
		break;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_WAREXP:
		UNIMPLEMENTED;

	case RUNTIME_ITEM_SUBTYPE_IMMEDIATE_REWARD_MEDALSCORE:
		/* Pontuacao da Medalha de Honra (item 33556066); quantidade = ItemOptions, no maximo o Areqscore do ultimo grau */
		if (!RTCharacterHonorMedalAddScore(Runtime, Character, (Int64)MAX(1, ItemSlot->ItemOptions))) return false;
		break;

	default:
		return false;
	}

	RTInventoryClearSlot(Runtime, &Character->InventoryInfo, ItemSlot->SlotIndex);

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    return true;
}
/* Lifetime of each duration type in minutes: <item_duration> of caz.enc.xml (0 = none, 31 = permanent) */
static const Int32 kItemDurationMinutes[32] = {
	0, 60, 120, 180, 240, 300, 360, 600, 720, 1440, 4320, 7200, 10080, 14400, 20160, 21600,
	28800, 43200, 64800, 86400, 129600, 144000, 172800, 259200, 388800, 525600, 3, 30, 90, 10, 0, 0
};

Int32 RTItemDurationMinutes(Int32 DurationIndex) {
	return DurationIndex >= 0 && DurationIndex < 32 ? kItemDurationMinutes[DurationIndex] : 0;
}

Int32 RTItemDurationIndexForDays(Int32 Days) {
	if (Days <= 0) return 31;
	for (Int32 Index = 9; Index <= 25; Index++) if (kItemDurationMinutes[Index] >= (Int64)Days * 1440) return Index;
	return 25;
}

UInt32 RTItemDurationWord(Int32 DurationIndex, Int32 Days) {
	RTItemDuration Duration = { 0 };
	/* Nunca criar item "permanente + data de validade": se Days > 0 e o índice for 31 (permanente) ou 0 (indefinido),
	   converte para o menor índice time-limited que cobre os dias. Itens com Days == 0 mantêm o índice recebido. */
	if (Days > 0 && (DurationIndex == 31 || DurationIndex == 0)) {
		Int32 RawIndex = DurationIndex;
		DurationIndex = RTItemDurationIndexForDays(Days);
		LogMessageFormat(LOG_LEVEL_WARNING, "ITEM duration normalized: raw_index=%d days=%d -> normalized_index=%d",
			RawIndex, Days, DurationIndex);
	}
	Duration.DurationIndex = (UInt32)DurationIndex & 31;
	Int64 Minutes = Days > 0 ? (Int64)Days * 1440 : kItemDurationMinutes[Duration.DurationIndex];
	if (Minutes > 0) {
		// The official server writes the expiry in local (Brazil) time: year since 2000, month, day, hour, minute
		Int32 Offset = (Int32)ServerOptionsGet()->UtcOffsetHours;
		time_t Expiry = time(NULL) + (time_t)Offset * 3600 + (time_t)Minutes * 60;
		struct tm Local;
#ifdef _WIN32
		gmtime_s(&Local, &Expiry);
#else
		gmtime_r(&Expiry, &Local);
#endif
		Duration.Year = (UInt32)(Local.tm_year - 100) & 0x7F;
		Duration.Month = (UInt32)(Local.tm_mon + 1);
		Duration.Day = (UInt32)Local.tm_mday;
		Duration.Hour = (UInt32)Local.tm_hour;
		Duration.Minute = (UInt32)Local.tm_min;
	}
	return Duration.Serial;
}

Bool RTItemDurationIsExpired(RTItemDuration Duration, Int64 NowSeconds) {
	if (kItemDurationMinutes[Duration.DurationIndex] <= 0 ||
		Duration.Month < 1 || Duration.Month > 12 || Duration.Day < 1 ||
		Duration.Hour > 23 || Duration.Minute > 59) return false;

	static const UInt8 DaysPerMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	UInt32 Year = 2000 + Duration.Year;
	Bool LeapYear = Year % 4 == 0 && (Year % 100 != 0 || Year % 400 == 0);
	if (Duration.Day > DaysPerMonth[Duration.Month - 1] + (Duration.Month == 2 && LeapYear))
		return false;

	time_t WallTime = (time_t)(NowSeconds + ServerOptionsGet()->UtcOffsetHours * 3600);
	struct tm Local;
#ifdef _WIN32
	if (gmtime_s(&Local, &WallTime) != 0) return false;
#else
	if (!gmtime_r(&WallTime, &Local)) return false;
#endif
	if (Local.tm_year < 100) return false;
	UInt32 Now = ((UInt32)(Local.tm_year - 100) << 20) | ((Local.tm_mon + 1) << 16) |
		(Local.tm_mday << 11) | (Local.tm_hour << 6) | Local.tm_min;
	UInt32 Expiry = (Duration.Year << 20) | (Duration.Month << 16) |
		(Duration.Day << 11) | (Duration.Hour << 6) | Duration.Minute;
	return Now >= Expiry;
}

RTRemoteService RTItemRemoteService(RTItemDataRef Item) {
	if (!Item) return RT_REMOTE_SERVICE_NONE;
	switch (Item->ItemType) {
	case RUNTIME_ITEM_TYPE_REMOTE_SHOP: return RT_REMOTE_SERVICE_SHOP;
	case RUNTIME_ITEM_TYPE_REMOTE_WAREHOUSE: return RT_REMOTE_SERVICE_WAREHOUSE;
	case RUNTIME_ITEM_TYPE_REMOTE_AGENT_SHOP: return RT_REMOTE_SERVICE_AGENT_SHOP;
	case RUNTIME_ITEM_TYPE_REMOTE_SHOP2:
		/* EP42 groups the three cards under item type 57 (1275, 2335, 1542). */
		switch (Item->Options[0]) {
		case 1: return RT_REMOTE_SERVICE_SHOP;
		case 2: return RT_REMOTE_SERVICE_WAREHOUSE;
		case 3: return RT_REMOTE_SERVICE_AGENT_SHOP;
		default: return RT_REMOTE_SERVICE_NONE;
		}
	default: return RT_REMOTE_SERVICE_NONE;
	}
}

Bool RTItemNormalizeRemoteCardDuration(RTItemDataRef Item, RTItemSlotRef Slot) {
	if (!RTItemRemoteService(Item)) return false;
	UInt32 Permanent = RTItemDurationWord(31, 0);
	if (Slot->ItemDuration.Serial == Permanent) return false;
	Slot->ItemDuration.Serial = Permanent;
	return true;
}
