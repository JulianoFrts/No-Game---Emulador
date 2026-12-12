#pragma once

#include "Base.h"
#include <string.h>

/* Caixa de Presente (Especial). Dados oficiais do EP36 (CabalOVA Data/SpecialBox.scp, conferidos com o SpecialBox.enc do cliente, 14/11).
 * Caixas: 0 Normal, 1 Premium, 2 Extra (Plus), 3 Superior, 4 PC; a Caixa Especial (meta de pontos) usa o slot 5 no cliente.
 * Decisao do usuario (14/11): so a Caixa Normal fica liberada, para todos. As outras vao no INITIALIZE como inativas. */

#define SPECIAL_BOX_COUNT 5
#define SPECIAL_BOX_SPECIAL_SLOT 5
#define SPECIAL_BOX_PRICE_COUNT 25
#define SPECIAL_BOX_POINT_GOAL 10000
#define SPECIAL_BOX_RECORD_SIZE 22
/* Tolerancia do cronometro: o cliente conta o tempo sozinho e pode pedir um pouco antes do servidor */
#define SPECIAL_BOX_TIMER_TOLERANCE 5
/* Tempo das caixas travadas: o cliente libera Extra/Superior/PC sozinho (perola, buff, LAN) e, com tempo 0, o "Receber Auto"
   pediria sem parar. 99:59:59 e o maior valor que o relogio da janela mostra sem estourar (0x7fffffff aparecia como -596523:...);
   o tempo e refeito a cada login, entao elas nunca ficam prontas */
#define SPECIAL_BOX_LOCKED_SECONDS 359999LL
/* Maior "Tempo Bonus" possivel da janela: soma do Time_Sec das 5 caixas */
#define SPECIAL_BOX_BONUS_MAX 600LL
/* Cupom (33556525): o RareBoost multiplica a chance de todo o resto */
#define SPECIAL_BOX_COUPON_ITEM 33556525U

typedef struct { Int32 Seconds; Int32 Weight; } SpecialBoxTimer;
/* Weight em decimilesimos de porcento (Ratio do .scp x 10000), para somar exatamente 100% */
typedef struct { UInt32 ItemID; Int32 Count; Int32 Options; Int32 Weight; Int32 DurationIndex; } SpecialBoxReward;

/* Normal para todos; Premium (1) tambem, porque o proprio cliente a libera para quem tem servico premium (0x1402dfd48 ->
 * 0x1405b5f4c) e, travada, o "Receber Auto" pedia sem parar (decisao do usuario, 15/11). */
static inline Bool SpecialBoxEnabled(Int32 Box) { return Box >= 0 && Box <= 3; }

/* [SpecialBox_TimeList]: tempo (s) e chance (%) das caixas 0 e 1 */
static const SpecialBoxTimer kSpecialBoxNormalTimers[] = {
    { 600, 3 }, { 900, 5 }, { 1800, 7 }, { 2700, 10 }, { 3000, 27 }, { 3600, 22 }, { 4500, 16 }, { 5400, 10 },
};
/* Premium (1) e Extra (2) tem as mesmas tabelas no .scp */
static const SpecialBoxTimer kSpecialBoxPremiumTimers[] = {
    { 600, 5 }, { 900, 7 }, { 1800, 12 }, { 2700, 28 }, { 3000, 20 }, { 3600, 17 }, { 4500, 8 }, { 5400, 3 },
};
static const SpecialBoxTimer kSpecialBoxSuperiorTimers[] = {
    { 300, 3 }, { 600, 5 }, { 900, 10 }, { 1500, 20 }, { 2100, 30 }, { 2700, 15 }, { 3300, 12 }, { 3600, 5 },
};

/* [ServiceBox_ItemList] da caixa 3 (Superior) */
static const SpecialBoxReward kSpecialBoxSuperiorRewards[] = {
    { 33556525, 3, 3, 410000, 31 }, { 33556525, 5, 5, 390000, 31 }, { 33556525, 7, 7, 48000, 31 },
    { 33556525, 10, 10, 25000, 31 }, { 33556525, 25, 25, 4000, 31 }, { 33556525, 40, 40, 3000, 31 },
    { 9, 1, 0, 3000, 0 }, { 10, 1, 0, 5000, 0 }, { 1, 1, 0, 7000, 0 }, { 1214, 1, 0, 10000, 0 }, { 33556422, 1, 0, 5000, 0 },
    { 582, 1, 0, 3000, 0 }, { 583, 1, 0, 5000, 0 }, { 2, 1, 0, 7000, 0 }, { 1215, 1, 0, 10000, 0 }, { 33556421, 1, 0, 5000, 0 },
    { 33554733, 1, 0, 7000, 0 }, { 33555961, 1, 0, 3000, 0 }, { 3107, 50, 0, 25000, 31 }, { 3104, 50, 0, 25000, 31 },
};

/* [ServiceBox_ItemList] da caixa 1 */
static const SpecialBoxReward kSpecialBoxPremiumRewards[] = {
    { 33556525, 3, 3, 250000, 31 }, { 33556525, 5, 5, 400000, 31 }, { 33556525, 7, 7, 210000, 31 },
    { 33556525, 15, 15, 30000, 31 }, { 33556525, 25, 25, 10000, 31 },
    { 9, 1, 0, 4000, 0 }, { 10, 1, 0, 4000, 0 }, { 1, 1, 0, 6000, 0 }, { 1214, 1, 0, 6000, 0 }, { 33556422, 1, 0, 2500, 0 },
    { 582, 1, 0, 4000, 0 }, { 583, 1, 0, 4000, 0 }, { 2, 1, 0, 6000, 0 }, { 1215, 1, 0, 6000, 0 }, { 33556421, 1, 0, 2500, 0 },
    { 33554733, 1, 0, 5000, 0 }, { 3106, 50, 0, 25000, 31 }, { 3104, 50, 0, 25000, 31 },
};

/* [ServiceBox_ItemList] da caixa 0: Item_Index, Count, Item_Opt, Ratio, DurationIdx */
static const SpecialBoxReward kSpecialBoxNormalRewards[] = {
    { 33556525, 1, 1, 300000, 31 }, { 33556525, 3, 3, 400000, 31 }, { 33556525, 5, 5, 190000, 31 },
    { 33556525, 10, 10, 30000, 31 }, { 33556525, 20, 20, 10000, 31 },
    { 9, 1, 0, 3000, 0 }, { 10, 1, 0, 3000, 0 }, { 1, 1, 0, 2000, 0 }, { 1214, 1, 0, 2000, 0 },
    { 582, 1, 0, 3000, 0 }, { 583, 1, 0, 3000, 0 }, { 2, 1, 0, 2000, 0 }, { 1215, 1, 0, 2000, 0 },
    { 3103, 50, 0, 25000, 31 }, { 3104, 50, 0, 25000, 31 },
};

/* [SpecialBox_ItemList]: premio da Caixa Especial (10000 pontos) */
static const SpecialBoxReward kSpecialBoxSpecialRewards[] = {
    { 33556525, 50, 0, 253997, 31 }, { 33556525, 100, 0, 275000, 31 }, { 33556525, 200, 0, 100000, 31 },
    { 33556525, 500, 0, 70000, 31 }, { 33555611, 1, 0, 50000, 10 }, { 33555596, 1, 1, 30000, 0 },
    { 33555597, 1, 1, 20000, 0 }, { 33555598, 1, 1, 10000, 0 }, { 33555966, 1, 1, 2000, 0 },
    { 33556512, 3, 0, 8000, 0 }, { 33556513, 3, 0, 20000, 0 }, { 33556514, 3, 0, 40000, 0 },
    { 33556515, 3, 0, 72000, 0 }, { 33556517, 3, 0, 48000, 0 }, { 637, 1, 0, 500, 0 }, { 638, 1, 0, 200, 0 },
    { 639, 1, 0, 50, 0 }, { 1216, 1, 0, 1, 0 }, { 437, 1, 0, 200, 0 }, { 439, 1, 0, 50, 0 }, { 4084, 1, 0, 2, 0 },
};

/* [SpecialBox_Forcegem]: Gems para abrir antes do tempo, pela abertura (1..25) do dia. O servidor oficial manda esta tabela
 * inteira no login (S2C 2801, 550 bytes, capturas 20261031..20261108). */
static const Int32 kSpecialBoxPrices[SPECIAL_BOX_COUNT][SPECIAL_BOX_PRICE_COUNT] = {
    { 3,3,3,3,3,4,4,4,4,4,5,5,5,5,5,6,6,6,6,6,7,7,7,7,7 },
    { 4,4,4,4,4,5,5,5,5,5,6,6,6,6,6,7,7,7,7,7,8,8,8,8,8 },
    { 4,4,4,4,4,5,5,5,5,5,6,6,6,6,6,7,7,7,7,7,8,8,8,8,8 },
    { 5,5,5,5,5,6,6,6,6,6,7,7,7,7,7,8,8,8,8,8,9,9,9,9,9 },
    { 5,5,5,5,5,6,6,6,6,6,7,7,7,7,7,8,8,8,8,8,9,9,9,9,9 },
};

/* [ServiceBox_info] Open_Point: pontos da Caixa Especial por abertura */
static const Int32 kSpecialBoxOpenPoints[SPECIAL_BOX_COUNT] = { 13, 25, 25, 45, 45 };

/* [ServiceBox_info] Time_Sec: "Tempo Bonus" da janela. O cliente libera o Receber quando falta ate esse tempo (Superior: 3 min);
   o servidor tem de aceitar a mesma antecedencia, senao o "Receber Auto" repete o pedido e aparece "Falha ao abrir a caixa" (15/11) */
static const Int32 kSpecialBoxBonusSeconds[SPECIAL_BOX_COUNT] = { 0, 120, 120, 180, 180 };

/* Pode abrir: tempo online + Tempo Bonus + tolerancia alcanca o total. O "Tempo Bonus" da janela e um so para todas as caixas e
   soma o Time_Sec das caixas ativas (Superior: 3 min; Extra + Superior: 5 min, prints de 15/11); o servidor nao sabe quais o cliente
   ativou, entao aceita a soma de todas (10 min). */
static inline Bool SpecialBoxReady(Int32 Box, Int64 Elapsed, Int64 Total) {
    (void)Box;
    Int64 Bonus = 0;
    for (Int32 Index = 0; Index < SPECIAL_BOX_COUNT; Index++) Bonus += kSpecialBoxBonusSeconds[Index];
    return Elapsed + Bonus + SPECIAL_BOX_TIMER_TOLERANCE >= Total;
}

/* [SpecialBox_CountBouns]: multiplicador da abertura 1..20. Normal: 20a x2; Premium/Extra: 10a e 20a x2; Superior: 7a e 14a x2, 20a x3 */
static inline Int32 SpecialBoxCountBonus(Int32 Box, Int32 ReceivedCount) {
    Int32 Count = (ReceivedCount % 20) + 1;
    if (Box == 3) return Count == 20 ? 3 : (Count == 7 || Count == 14) ? 2 : 1;
    if ((Box == 1 || Box == 2) && Count == 10) return 2;
    return Count == 20 ? 2 : 1;
}

/* Tabela de premios da caixa (NULL quando nao esta liberada) */
static inline const SpecialBoxReward *SpecialBoxRewards(Int32 Box, Int32 *Count) {
    if (Box == 0) { *Count = (Int32)(sizeof(kSpecialBoxNormalRewards) / sizeof(kSpecialBoxNormalRewards[0])); return kSpecialBoxNormalRewards; }
    if (Box == 1 || Box == 2) { *Count = (Int32)(sizeof(kSpecialBoxPremiumRewards) / sizeof(kSpecialBoxPremiumRewards[0])); return kSpecialBoxPremiumRewards; }
    if (Box == 3) { *Count = (Int32)(sizeof(kSpecialBoxSuperiorRewards) / sizeof(kSpecialBoxSuperiorRewards[0])); return kSpecialBoxSuperiorRewards; }
    *Count = 0;
    return NULL;
}

/* Tempo da proxima abertura da caixa: Roll em 0..99 */
static inline Int32 SpecialBoxPickTimer(Int32 Box, UInt32 Roll) {
    const SpecialBoxTimer *Timers = kSpecialBoxNormalTimers;
    Int32 Count = (Int32)(sizeof(kSpecialBoxNormalTimers) / sizeof(kSpecialBoxNormalTimers[0]));
    if (Box == 1 || Box == 2) { Timers = kSpecialBoxPremiumTimers; Count = (Int32)(sizeof(kSpecialBoxPremiumTimers) / sizeof(kSpecialBoxPremiumTimers[0])); }
    if (Box == 3) { Timers = kSpecialBoxSuperiorTimers; Count = (Int32)(sizeof(kSpecialBoxSuperiorTimers) / sizeof(kSpecialBoxSuperiorTimers[0])); }
    UInt32 Sum = 0;
    for (Int32 Index = 0; Index < Count; Index++) {
        Sum += (UInt32)Timers[Index].Weight;
        if (Roll % 100 < Sum) return Timers[Index].Seconds;
    }
    return Timers[0].Seconds;
}

/* Peso do premio com o RareBoost: tudo que nao e Cupom tem a chance multiplicada (decisao do usuario 15/11: x5) */
static inline UInt32 SpecialBoxRewardWeight(const SpecialBoxReward *Reward, UInt32 Boost) {
    UInt32 Weight = (UInt32)Reward->Weight;
    return Reward->ItemID == SPECIAL_BOX_COUPON_ITEM || Boost <= 1 ? Weight : Weight * Boost;
}

/* Premio sorteado: Roll em 0..(soma dos pesos - 1); devolve o indice na tabela */
static inline Int32 SpecialBoxPickRewardBoosted(const SpecialBoxReward *Table, Int32 Count, UInt32 Roll, UInt32 Boost) {
    UInt32 Total = 0;
    for (Int32 Index = 0; Index < Count; Index++) Total += SpecialBoxRewardWeight(&Table[Index], Boost);
    if (!Total) return 0;
    Roll %= Total;
    for (Int32 Index = 0; Index < Count; Index++) {
        UInt32 Weight = SpecialBoxRewardWeight(&Table[Index], Boost);
        if (Roll < Weight) return Index;
        Roll -= Weight;
    }
    return Count - 1;
}

static inline Int32 SpecialBoxPickReward(const SpecialBoxReward *Table, Int32 Count, UInt32 Roll) {
    return SpecialBoxPickRewardBoosted(Table, Count, Roll, 1);
}

/* Gems para abrir agora pela abertura paga do dia (ResetCount); 0 depois das 25 */
static inline Int32 SpecialBoxPrice(Int32 Box, Int32 PaidCount) {
    if (Box < 0 || Box >= SPECIAL_BOX_COUNT || PaidCount < 0 || PaidCount >= SPECIAL_BOX_PRICE_COUNT) return 0;
    return kSpecialBoxPrices[Box][PaidCount];
}

/* Opcoes entregues: Item_Opt do .scp, ou a quantidade quando o item empilha; o bonus de contagem multiplica a pilha */
static inline UInt64 SpecialBoxRewardOptions(const SpecialBoxReward *Reward, Bool Stackable, Int32 Bonus) {
    UInt64 Options = Reward->Options > 0 ? (UInt64)Reward->Options : (Stackable ? (UInt64)Reward->Count : 0);
    if (Stackable && Bonus > 1) Options *= (UInt64)Bonus;
    return Options;
}

/* Planejamento dos slots de entrega (cliente EP42 sub_1402e0a80): para item nao empilhavel no cliente,
   entrega Bonus slots com ItemOptions = 0 e StackSize = 1; para empilhavel, soma BaseOptions * Bonus em
   pilhas de ate ClientMaxStack (ou Bonus pilhas de BaseOptions quando ja iguala/excede o limite). */
static inline Int32 SpecialBoxPlanDelivery(
    Int32 ClientMaxStack,
    UInt64 BaseOptions,
    Int32 Bonus,
    UInt64 *OutSlotOptions,
    UInt16 *OutExpectedStackSize,
    Int32 Capacity
) {
    if (Bonus < 1) Bonus = 1;
    Int32 SlotCount = 0;
    if (ClientMaxStack >= 2) {
        UInt64 BaseCount = BaseOptions > 0 ? BaseOptions : 1;
        if (BaseCount < (UInt64)ClientMaxStack) {
            UInt64 Total = BaseCount * (UInt64)Bonus;
            while (Total > 0) {
                if (SlotCount >= Capacity) return -1;
                UInt64 Chunk = Total > (UInt64)ClientMaxStack ? (UInt64)ClientMaxStack : Total;
                OutSlotOptions[SlotCount] = Chunk;
                OutExpectedStackSize[SlotCount] = (UInt16)Chunk;
                Total -= Chunk;
                SlotCount += 1;
            }
        } else {
            for (Int32 Index = 0; Index < Bonus; Index += 1) {
                if (SlotCount >= Capacity) return -1;
                OutSlotOptions[SlotCount] = BaseCount;
                OutExpectedStackSize[SlotCount] = (UInt16)BaseCount;
                SlotCount += 1;
            }
        }
    } else {
        for (Int32 Index = 0; Index < Bonus; Index += 1) {
            if (SlotCount >= Capacity) return -1;
            OutSlotOptions[SlotCount] = 0;
            OutExpectedStackSize[SlotCount] = 1;
            SlotCount += 1;
        }
    }
    return SlotCount;
}

/* Registro de 22 bytes do INITIALIZE (lido em 0x1402e1150; cronometro em 0x1402e39dc usa Total - Elapsed):
 * u8 Index, i16 ReceivedCount, i16 ResetCount, u64 Elapsed, u64 Total, u8 Active */
static inline Void SpecialBoxWriteRecord(UInt8 *Out, UInt8 Index, Int16 ReceivedCount, Int16 ResetCount,
                                         UInt64 Elapsed, UInt64 Total, UInt8 Active) {
    Out[0] = Index;
    memcpy(Out + 1, &ReceivedCount, 2);
    memcpy(Out + 3, &ResetCount, 2);
    memcpy(Out + 5, &Elapsed, 8);
    memcpy(Out + 13, &Total, 8);
    Out[21] = Active;
}
