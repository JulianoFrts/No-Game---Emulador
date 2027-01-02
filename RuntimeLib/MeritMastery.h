#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Merito (Insignia). Dados: RuntimeDataLib/MeritSystem.h (meritsystem.enc do cliente EP42); trofeus e sorteio da maestria especial em
   RuntimeLib/MeritRules.h. Grau da categoria (Badge_Grade): 0 Ouro (4 categorias, 64 maestrias), 1 Platina (94), 2 Diamante (316).
   Estado salvo pelo WorldSvr (WorldSvr/MeritState.c). Regras portadas do breaklee (RuntimeLib/MeritMastery.c) com os bugs corrigidos. */

#define RUNTIME_MERIT_GRADE_GOLD 0
#define RUNTIME_MERIT_GRADE_PLATINUM 1
#define RUNTIME_MERIT_GRADE_DIAMOND 2
#define RUNTIME_MERIT_EXTENDED_COUNT 2
#define RUNTIME_CHARACTER_MAX_GOLD_MERIT_SLOT_COUNT 64
#define RUNTIME_MERIT_DEFAULT_MEMORIZE_COUNT 3
#define RUNTIME_MERIT_MAX_MEMORIZE_COUNT 5
/* Os registros somam todas as paginas (ate 5): Platina tem 94 maestrias e Diamante 316; especiais, 3 por categoria em 16 categorias */
#define RUNTIME_MERIT_MAX_SLOT_COUNT 320
#define RUNTIME_MERIT_MAX_SPECIAL_SLOT_COUNT 240
#define RUNTIME_MERIT_MAX_TRAINED_SLOT 64
#define RUNTIME_ITEM_TYPE_MERIT_MEDAL 134

#pragma pack(push, 1)
/* Registros do INITIALIZE EP42, na ordem e no tamanho que o leitor 0x14088f3ce consome */
struct _RTMeritGoldSlot { Int32 Index; Int32 Level; };                                  // 8 bytes, contagem em +0x2156
struct _RTMeritMemorizeSlot { UInt8 MemorizeIndex; Int32 Points; };                     // 5 bytes, +0x2178 / +0x2197
struct _RTMeritUnlockedSlot { Int32 MasteryIndex; };                                     // 4 bytes, +0x217a / +0x2199
struct _RTMeritMasterySlot { UInt8 MemorizeIndex; Int32 Index; Int32 Level; };          // 9 bytes, +0x217c / +0x219b
struct _RTMeritSpecialSlot { UInt8 MemorizeIndex; Int32 Category; Int32 Index; Int32 Grade; }; // 13 bytes, +0x217e / +0x219d
#pragma pack(pop)

/* Platina (Extended[0]) e Diamante (Extended[1]) */
struct _RTMeritExtendedInfo {
    UInt8 IsEnabled;
    Int32 Exp;
    Int32 Points;
    UInt8 ActiveMemorizeIndex;
    Int32 OpenSlotMasteryIndex;
    Int64 OpenSlotUnlockTime;
    Int32 SpecialMasteryExp;
    UInt8 ExtendedMemorizeCount;
    Int32 MemorizeCount;
    struct _RTMeritMemorizeSlot Memorize[RUNTIME_MERIT_MAX_MEMORIZE_COUNT];
    Int32 UnlockedCount;
    struct _RTMeritUnlockedSlot Unlocked[RUNTIME_MERIT_MAX_SLOT_COUNT];
    Int32 MasteryCount;
    struct _RTMeritMasterySlot Masteries[RUNTIME_MERIT_MAX_SLOT_COUNT];
    Int32 SpecialCount;
    struct _RTMeritSpecialSlot Specials[RUNTIME_MERIT_MAX_SPECIAL_SLOT_COUNT];
};

struct _RTCharacterMeritInfo {
    Int32 GoldExp;
    Int32 GoldPoints;
    Int32 GoldSlotCount;
    struct _RTMeritGoldSlot GoldSlots[RUNTIME_CHARACTER_MAX_GOLD_MERIT_SLOT_COUNT];
    struct _RTMeritExtendedInfo Extended[RUNTIME_MERIT_EXTENDED_COUNT];
    Bool Dirty; // o WorldSvr grava e zera
};

typedef struct _RTMeritExtendedInfo* RTMeritExtendedInfoRef;

// Grau (0/1/2), categoria e nivel maximo da maestria; false quando ela nao existe nos dados
Bool RTMeritMasteryFind(RTRuntimeRef Runtime, Int32 MasteryIndex, Int32 *Grade, Int32 *Category, Int32 *MaxLevel, Int32 *PreMasteryIndex, Int32 *PreMasteryLevel);
// Pontos de Merito para ir do nivel atual ao alvo (soma dos req_meritpoint dos niveis no meio); -1 quando falta dado
Int32 RTMeritMasteryRequiredPoints(RTRuntimeRef Runtime, Int32 MasteryIndex, Int32 CurrentLevel, Int32 TargetLevel);
// Platina (Grade 1) ou Diamante (Grade 2); NULL para Ouro
RTMeritExtendedInfoRef RTCharacterMeritExtended(RTCharacterRef Character, Int32 Grade);
// Pontos da pagina ativa da Platina/Diamante
Int32 RTCharacterMeritPagePoints(RTMeritExtendedInfoRef Info);
// Nivel da maestria no personagem (Ouro, ou pagina ativa da Platina/Diamante); 0 quando nao treinou
Int32 RTCharacterMeritLevel(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 MasteryIndex);
// Pontuacao de Merito das medalhas: vai para o grau mais alto liberado e converte em pontos pela tabela do grau
Void RTCharacterMeritAddExp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Exp);
// Treina uma maestria (qualquer grau) ate TargetLevel; Remaining recebe os pontos que sobraram; Reason o motivo da recusa
Bool RTCharacterMeritTrain(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 MasteryIndex, Int32 TargetLevel, Int32 *Remaining, const char **Reason);
// Sobe para Platina (Grade 1) ou Diamante (Grade 2): WExp e itens do UpGrade_Material
Bool RTCharacterMeritGradeUp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, UInt16 SlotCount, UInt16 *Slots, const char **Reason);
// Comeca a abrir o slot da maestria (itens do SlotOpen_Material, tempo do SlotOpen_Time)
Bool RTCharacterMeritOpenSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 MasteryIndex, UInt16 Count1, UInt16 *Slots1, UInt16 Count2, UInt16 *Slots2, const char **Reason);
// Cancela a abertura em andamento
Bool RTCharacterMeritOpenSlotCancel(RTCharacterRef Character, Int32 Grade, Int32 MasteryIndex);
// Conclui aberturas vencidas: devolve quantas maestrias liberou em Opened (ate 3)
Int32 RTCharacterMeritUpdateOpenSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 *Opened);
// Troca a pagina ativa (memorize)
Bool RTCharacterMeritSetPage(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 MemorizeIndex);
// Extensor de Memoria (tipo 181): abre mais uma pagina (de 3 ate 5) com todos os pontos ja ganhos no grau
Bool RTCharacterMeritExtendPage(RTCharacterRef Character, Int32 Grade, const char **Reason);
// Sorteia a maestria especial da categoria (2 slots na Platina, 3 no Diamante); Result recebe os slots da pagina ativa
Bool RTCharacterMeritGrantSpecial(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 Category, UInt16 SlotCount, UInt16 *Slots, struct _RTMeritSpecialSlot *Result, const char **Reason);
// Medalhas: avaliar (sorteia o grau), voltar ao estado sem avaliacao e registrar (soma pontuacao e honra)
Bool RTCharacterMeritMedalEvaluate(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotIndex, const char **Reason);
Bool RTCharacterMeritMedalReset(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotIndex, const char **Reason);
Bool RTCharacterMeritMedalRegister(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SlotCount, UInt32 *Slots, const char **Reason);
// Pedido/Cancelar de avaliacao ([TrophyTransform]): o item usado troca a medalha do slot alvo; true quando o item e de transformacao
Bool RTMeritMedalIsTransformItem(UInt32 ItemID);
Bool RTCharacterMeritMedalTransform(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 UseSlotIndex, Int32 TargetSlotIndex, const char **Reason);
// Reset com Gems (2569 tipos 14/25/38): Category 0 = grau inteiro; Diamante usa a primeira categoria de cada aba de 4 (11/15/19/23).
// Devolve os pontos gastos (Ouro na reserva; Platina/Diamante na pagina ativa) e quantas maestrias apagou
Int32 RTCharacterMeritReset(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, Int32 Category, Int32 *Refunded);
// Bonus das maestrias de Merito nos atributos (chamado em RTCharacterInitializeAttributes)
Void RTCharacterApplyMeritAttributes(RTRuntimeRef Runtime, RTCharacterRef Character);

EXTERN_C_END
