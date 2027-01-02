#include "Dispatch.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"

/* Laboratorio do Despacho (EP42). Tabelas do Dispatch.xml (Lab e PetAssistant). */

#define LAB_TIME_POINTS 100 /* DefaultTimePoint: pontos por minuto */
#define LAB_COST_COUNT 2
#define LAB_LEVEL_TOTAL 305
#define LAB_FORCE_CODE_TIME_POINTS 242

/* Condicao do nivel: G = grau de despacho, L = nivel de outra pesquisa (categoria, slot, nivel), 0 = nenhuma */
#define G(Grade) (Grade)
#define L(Category, Slot, Level) (-((Category) * 10000 + (Slot) * 100 + (Level)))

enum { LAB_REWARD_FORCE_CODE, LAB_REWARD_SERVICE };

static const Int32 kLabSlotCounts[RUNTIME_DISPATCH_LAB_CATEGORY_COUNT] = { 22, 39, 5 };

/* Na ordem do XML: categoria 0, 1 e 2 */
static const struct { UInt8 LevelMax, Kind, Index; } kLabSlots[] = {
    { 7, LAB_REWARD_FORCE_CODE, 236 }, { 7, LAB_REWARD_FORCE_CODE, 237 }, { 5, LAB_REWARD_FORCE_CODE, 238 },
    { 5, LAB_REWARD_SERVICE, 9 }, { 1, LAB_REWARD_SERVICE, 1 }, { 1, LAB_REWARD_SERVICE, 2 }, { 1, LAB_REWARD_SERVICE, 3 },
    { 1, LAB_REWARD_SERVICE, 4 }, { 2, LAB_REWARD_SERVICE, 5 }, { 2, LAB_REWARD_SERVICE, 6 }, { 2, LAB_REWARD_SERVICE, 7 },
    { 2, LAB_REWARD_SERVICE, 8 }, { 7, LAB_REWARD_FORCE_CODE, 239 }, { 7, LAB_REWARD_FORCE_CODE, 240 },
    { 4, LAB_REWARD_FORCE_CODE, 241 }, { 6, LAB_REWARD_FORCE_CODE, 245 }, { 4, LAB_REWARD_FORCE_CODE, 246 },
    { 4, LAB_REWARD_FORCE_CODE, 247 }, { 5, LAB_REWARD_FORCE_CODE, 248 }, { 5, LAB_REWARD_FORCE_CODE, 249 },
    { 4, LAB_REWARD_FORCE_CODE, 243 }, { 4, LAB_REWARD_FORCE_CODE, 244 },

    { 5, LAB_REWARD_FORCE_CODE, 242 }, { 30, LAB_REWARD_SERVICE, 20 }, { 6, LAB_REWARD_SERVICE, 14 }, { 5, LAB_REWARD_SERVICE, 21 },
    { 5, LAB_REWARD_SERVICE, 22 }, { 5, LAB_REWARD_SERVICE, 23 }, { 4, LAB_REWARD_SERVICE, 24 }, { 4, LAB_REWARD_SERVICE, 35 },
    { 4, LAB_REWARD_SERVICE, 27 }, { 4, LAB_REWARD_SERVICE, 36 }, { 4, LAB_REWARD_SERVICE, 26 }, { 4, LAB_REWARD_SERVICE, 37 },
    { 4, LAB_REWARD_SERVICE, 25 }, { 5, LAB_REWARD_SERVICE, 32 }, { 3, LAB_REWARD_SERVICE, 33 }, { 4, LAB_REWARD_SERVICE, 38 },
    { 4, LAB_REWARD_SERVICE, 28 }, { 4, LAB_REWARD_SERVICE, 39 }, { 4, LAB_REWARD_SERVICE, 29 }, { 4, LAB_REWARD_SERVICE, 42 },
    { 4, LAB_REWARD_SERVICE, 34 }, { 3, LAB_REWARD_SERVICE, 40 }, { 3, LAB_REWARD_SERVICE, 30 }, { 4, LAB_REWARD_SERVICE, 41 },
    { 4, LAB_REWARD_SERVICE, 31 }, { 4, LAB_REWARD_SERVICE, 43 }, { 1, LAB_REWARD_SERVICE, 11 }, { 1, LAB_REWARD_SERVICE, 12 },
    { 1, LAB_REWARD_SERVICE, 13 }, { 3, LAB_REWARD_SERVICE, 52 }, { 3, LAB_REWARD_SERVICE, 53 }, { 3, LAB_REWARD_SERVICE, 54 },
    { 3, LAB_REWARD_SERVICE, 55 }, { 3, LAB_REWARD_SERVICE, 56 }, { 3, LAB_REWARD_SERVICE, 57 }, { 3, LAB_REWARD_SERVICE, 58 },
    { 3, LAB_REWARD_SERVICE, 59 }, { 3, LAB_REWARD_SERVICE, 60 }, { 3, LAB_REWARD_SERVICE, 61 },

    { 10, LAB_REWARD_SERVICE, 45 }, { 11, LAB_REWARD_SERVICE, 46 }, { 13, LAB_REWARD_SERVICE, 47 }, { 10, LAB_REWARD_SERVICE, 49 },
    { 8, LAB_REWARD_SERVICE, 51 },
};
_Static_assert(sizeof(kLabSlots) / sizeof(kLabSlots[0]) == 66, "Dispatch lab slots");

/* Custo: Type de 0 a 5 = cristal; acima disso = item */
struct _LabCost { UInt32 Type; Int32 Count; };
struct _LabLevel { Int32 Level; Int32 Points; struct _LabCost Costs[LAB_COST_COUNT]; Int32 Condition; Int32 Value; };

static const struct _LabLevel kLabLevels[] = {
    /* 0.0 */
    { 1, 18000, { { 0, 60 }, { 2, 60 } }, 0, 3 },
    { 2, 72000, { { 1, 300 }, { 2, 300 } }, L(1, 3, 1), 7 },
    { 3, 288000, { { 0, 4000 }, { 2, 4000 } }, L(1, 3, 3), 12 },
    { 4, 1008000, { { 1, 8000 }, { 2, 8000 } }, L(1, 3, 4), 20 },
    { 5, 3024000, { { 0, 16000 }, { 1, 16000 } }, L(1, 3, 5), 35 },
    { 6, 6048000, { { 0, 25000 }, { 2, 25000 } }, 0, 60 },
    { 7, 8640000, { { 1, 40000 }, { 2, 40000 } }, 0, 100 },
    /* 0.1 */
    { 1, 18000, { { 1, 60 }, { 2, 60 } }, 0, 1 },
    { 2, 72000, { { 0, 300 }, { 1, 300 } }, L(1, 3, 1), 2 },
    { 3, 144000, { { 0, 4000 }, { 1, 4000 } }, L(1, 3, 2), 4 },
    { 4, 720000, { { 0, 8000 }, { 2, 8000 } }, L(1, 3, 3), 8 },
    { 5, 1440000, { { 1, 16000 }, { 2, 16000 } }, L(1, 3, 4), 12 },
    { 6, 2880000, { { 0, 25000 }, { 2, 25000 } }, L(1, 3, 5), 20 },
    { 7, 6480000, { { 1, 40000 }, { 2, 40000 } }, 0, 30 },
    /* 0.2 */
    { 1, 36000, { { 0, 50 }, { 2, 50 } }, 0, 1 },
    { 2, 144000, { { 0, 300 }, { 2, 300 } }, L(1, 3, 2), 3 },
    { 3, 432000, { { 1, 5000 }, { 2, 5000 } }, L(1, 3, 3), 5 },
    { 4, 1008000, { { 0, 8000 }, { 1, 8000 } }, L(1, 3, 4), 7 },
    { 5, 2016000, { { 1, 15000 }, { 2, 15000 } }, L(1, 3, 5), 10 },
    /* 0.3 */
    { 1, 1008000, { { 3, 250 }, { 4, 250 } }, G(5), 1 },
    { 2, 2160000, { { 0, 10000 }, { 2, 10000 } }, G(10), 2 },
    { 3, 4320000, { { 1, 15000 }, { 3, 8000 } }, L(1, 3, 5), 3 },
    { 4, 7200000, { { 3, 20000 }, { 4, 10000 } }, G(15), 4 },
    { 5, 12960000, { { 3, 20000 }, { 5, 10000 } }, G(20), 5 },
    /* 0.4 a 0.7: abrem as areas II a V */
    { 1, 720000, { { 0, 400 }, { 4, 200 } }, L(0, 8, 2), 1 },
    { 1, 2880000, { { 1, 10000 }, { 3, 3000 } }, G(10), 1 },
    { 1, 5760000, { { 2, 24000 }, { 4, 5000 } }, G(15), 1 },
    { 1, 10080000, { { 3, 30000 }, { 5, 10000 } }, G(20), 1 },
    /* 0.8 a 0.11: grau das missoes das areas I a IV */
    { 1, 1000, { { 0, 80 }, { 1, 80 } }, 0, 1 },
    { 2, 432000, { { 2, 300 }, { 4, 100 } }, G(5), 2 },
    { 1, 1440000, { { 0, 400 }, { 1, 400 } }, L(1, 3, 2), 1 },
    { 2, 2160000, { { 0, 5000 }, { 2, 5000 } }, G(8), 2 },
    { 1, 3600000, { { 0, 10000 }, { 1, 10000 } }, L(1, 3, 5), 1 },
    { 2, 5040000, { { 2, 30000 }, { 3, 30000 } }, G(13), 2 },
    { 1, 7200000, { { 2, 30000 }, { 3, 30000 } }, G(16), 1 },
    { 2, 8640000, { { 0, 50000 }, { 1, 50000 } }, G(17), 2 },
    /* 0.12 */
    { 1, 144000, { { 0, 100 }, { 1, 100 } }, 0, 1 },
    { 2, 432000, { { 1, 300 }, { 2, 300 } }, L(1, 3, 1), 2 },
    { 3, 1008000, { { 1, 6000 }, { 2, 6000 } }, L(1, 3, 2), 4 },
    { 4, 2880000, { { 0, 10000 }, { 2, 10000 } }, L(1, 3, 3), 8 },
    { 5, 5040000, { { 0, 50000 }, { 1, 50000 } }, L(1, 3, 4), 14 },
    { 6, 9360000, { { 0, 60000 }, { 3, 40000 } }, L(1, 3, 5), 22 },
    { 7, 15840000, { { 3, 60000 }, { 4, 50000 } }, 0, 40 },
    /* 0.13 */
    { 1, 288000, { { 1, 120 }, { 2, 120 } }, 0, 2 },
    { 2, 864000, { { 0, 400 }, { 1, 400 } }, L(1, 3, 1), 4 },
    { 3, 2016000, { { 0, 5000 }, { 4, 1500 } }, L(1, 3, 3), 8 },
    { 4, 4320000, { { 1, 10000 }, { 4, 2000 } }, L(1, 3, 4), 14 },
    { 5, 7200000, { { 2, 35000 }, { 4, 8000 } }, L(1, 3, 5), 22 },
    { 6, 11520000, { { 0, 60000 }, { 4, 30000 } }, G(15), 35 },
    { 7, 18720000, { { 0, 100000 }, { 5, 50000 } }, 0, 50 },
    /* 0.14 */
    { 1, 432000, { { 1, 7000 }, { 3, 3000 } }, L(1, 3, 3), 1 },
    { 2, 864000, { { 1, 10000 }, { 3, 6000 } }, L(1, 3, 4), 2 },
    { 3, 2016000, { { 0, 25000 }, { 3, 25000 } }, L(1, 3, 5), 5 },
    { 4, 4320000, { { 1, 50000 }, { 2, 50000 } }, 0, 10 },
    /* 0.15 */
    { 1, 288000, { { 1, 160 }, { 3, 80 } }, 0, 1 },
    { 2, 576000, { { 0, 300 }, { 3, 150 } }, L(1, 3, 1), 2 },
    { 3, 1296000, { { 0, 5000 }, { 2, 5000 } }, L(1, 3, 3), 4 },
    { 4, 2880000, { { 1, 15000 }, { 2, 15000 } }, L(1, 3, 4), 7 },
    { 5, 6480000, { { 3, 20000 }, { 4, 10000 } }, L(1, 3, 5), 12 },
    { 6, 12960000, { { 3, 30000 }, { 5, 15000 } }, G(15), 20 },
    /* 0.16 */
    { 1, 432000, { { 2, 160 }, { 3, 80 } }, 0, 1 },
    { 2, 864000, { { 1, 300 }, { 4, 100 } }, L(1, 3, 1), 2 },
    { 3, 2016000, { { 2, 10000 }, { 5, 2000 } }, L(1, 3, 4), 5 },
    { 4, 4320000, { { 1, 80000 }, { 3, 40000 } }, G(15), 10 },
    /* 0.17 */
    { 1, 432000, { { 1, 5000 }, { 4, 1000 } }, L(1, 3, 3), 1 },
    { 2, 864000, { { 0, 8000 }, { 2, 8000 } }, L(1, 3, 5), 2 },
    { 3, 2016000, { { 3, 15000 }, { 4, 10000 } }, G(15), 5 },
    { 4, 4320000, { { 3, 60000 }, { 5, 30000 } }, G(17), 10 },
    /* 0.18 */
    { 1, 1008000, { { 0, 5000 }, { 4, 250 } }, L(1, 3, 1), 3 },
    { 2, 2880000, { { 1, 8000 }, { 4, 500 } }, L(1, 3, 3), 6 },
    { 3, 7200000, { { 2, 12000 }, { 5, 2000 } }, G(10), 12 },
    { 4, 17280000, { { 0, 40000 }, { 5, 10000 } }, L(1, 3, 5), 25 },
    { 5, 43200000, { { 0, 50000 }, { 5, 15000 } }, G(20), 50 },
    /* 0.19 */
    { 1, 2160000, { { 1, 5000 }, { 4, 250 } }, L(1, 3, 3), 3 },
    { 2, 5760000, { { 2, 8000 }, { 3, 1500 } }, L(1, 3, 4), 6 },
    { 3, 12960000, { { 0, 20000 }, { 4, 4000 } }, L(1, 3, 5), 12 },
    { 4, 30240000, { { 1, 50000 }, { 4, 20000 } }, G(14), 25 },
    { 5, 64800000, { { 2, 50000 }, { 5, 20000 } }, G(16), 50 },
    /* 0.20 */
    { 1, 432000, { { 0, 300 }, { 2, 300 } }, L(1, 3, 1), 1 },
    { 2, 864000, { { 1, 800 }, { 4, 250 } }, L(1, 3, 2), 2 },
    { 3, 2016000, { { 0, 15000 }, { 2, 15000 } }, L(1, 3, 3), 5 },
    { 4, 4320000, { { 3, 20000 }, { 4, 10000 } }, L(1, 3, 4), 10 },
    /* 0.21 */
    { 1, 432000, { { 1, 500 }, { 3, 200 } }, G(5), 1 },
    { 2, 864000, { { 3, 400 }, { 4, 250 } }, G(7), 2 },
    { 3, 2016000, { { 0, 8000 }, { 1, 8000 } }, G(9), 5 },
    { 4, 4320000, { { 3, 20000 }, { 5, 10000 } }, G(11), 10 },

    /* 1.0 */
    { 1, 18000, { { 1, 50 }, { 2, 50 } }, 0, 2 },
    { 2, 1440000, { { 0, 300 }, { 2, 300 } }, L(1, 4, 1), 4 },
    { 3, 5040000, { { 0, 6000 }, { 1, 6000 } }, L(1, 4, 3), 7 },
    { 4, 15840000, { { 1, 8000 }, { 2, 8000 } }, L(1, 4, 4), 12 },
    { 5, 50400000, { { 0, 50000 }, { 3, 30000 } }, L(1, 4, 5), 20 },
    /* 1.1 */
    { 1, 500, { { 0, 40 }, { 1, 40 } }, 0, 1 },
    { 2, 1000, { { 0, 60 }, { 2, 60 } }, 0, 2 },
    { 3, 1000, { { 1, 60 }, { 2, 60 } }, 0, 3 },
    { 4, 3000, { { 0, 60 }, { 1, 60 } }, 0, 4 },
    { 5, 3000, { { 2, 60 }, { 0, 60 } }, 0, 5 },
    { 6, 6000, { { 1, 100 }, { 2, 100 } }, 0, 6 },
    { 7, 6000, { { 0, 100 }, { 1, 100 } }, 0, 7 },
    { 8, 18000, { { 2, 100 }, { 3, 80 } }, G(2), 8 },
    { 9, 36000, { { 0, 100 }, { 3, 80 } }, 0, 9 },
    { 10, 72000, { { 1, 150 }, { 2, 150 } }, 0, 10 },
    { 11, 72000, { { 0, 150 }, { 1, 150 } }, 0, 11 },
    { 12, 1008000, { { 0, 300 }, { 2, 300 } }, G(5), 12 },
    { 13, 1008000, { { 1, 300 }, { 3, 150 } }, 0, 13 },
    { 14, 1296000, { { 1, 300 }, { 2, 300 } }, 0, 14 },
    { 15, 1296000, { { 0, 300 }, { 3, 150 } }, 0, 15 },
    { 16, 2880000, { { 0, 500 }, { 1, 500 } }, G(8), 16 },
    { 17, 2880000, { { 2, 500 }, { 4, 200 } }, G(9), 17 },
    { 18, 7200000, { { 3, 300 }, { 4, 200 } }, L(1, 4, 3), 18 },
    { 19, 7200000, { { 3, 300 }, { 4, 200 } }, 0, 19 },
    { 20, 17280000, { { 4, 500 }, { 5, 300 } }, G(10), 20 },
    { 21, 17280000, { { 1, 2000 }, { 3, 1000 } }, 0, 21 },
    { 22, 17280000, { { 0, 2000 }, { 3, 1000 } }, 0, 22 },
    { 23, 17280000, { { 2, 2000 }, { 3, 1000 } }, 0, 23 },
    { 24, 17280000, { { 1, 4000 }, { 4, 2000 } }, 0, 24 },
    { 25, 17280000, { { 0, 4000 }, { 4, 2000 } }, L(1, 4, 4), 25 },
    { 26, 19008000, { { 2, 4000 }, { 4, 2000 } }, 0, 26 },
    { 27, 19008000, { { 3, 3000 }, { 4, 2500 } }, 0, 27 },
    { 28, 19008000, { { 3, 3000 }, { 4, 2500 } }, G(12), 28 },
    { 29, 19008000, { { 3, 5000 }, { 5, 2500 } }, 0, 29 },
    { 30, 19008000, { { 3, 5000 }, { 5, 2500 } }, L(1, 4, 5), 30 },
    /* 1.2 */
    { 1, 6000, { { 0, 50 }, { 1, 50 } }, 0, 1 },
    { 2, 36000, { { 1, 100 }, { 2, 100 } }, 0, 2 },
    { 3, 72000, { { 0, 100 }, { 2, 100 } }, 0, 3 },
    { 4, 144000, { { 1, 200 }, { 3, 50 } }, G(3), 4 },
    { 5, 432000, { { 2, 200 }, { 3, 30 } }, G(5), 5 },
    { 6, 1008000, { { 2, 2000 }, { 3, 1000 } }, G(10), 6 },
    /* 1.3 */
    { 1, 144000, { { 3, 250 }, { 4, 100 } }, G(4), 1 },
    { 2, 432000, { { 0, 4000 }, { 3, 3000 } }, G(6), 2 },
    { 3, 1008000, { { 1, 5000 }, { 2, 5000 } }, G(8), 3 },
    { 4, 2016000, { { 0, 15000 }, { 3, 10000 } }, G(10), 4 },
    { 5, 3024000, { { 3, 30000 }, { 4, 15000 } }, G(12), 5 },
    /* 1.4 */
    { 1, 144000, { { 3, 300 }, { 4, 150 } }, G(5), 1 },
    { 2, 432000, { { 3, 4000 }, { 5, 500 } }, G(7), 2 },
    { 3, 1008000, { { 1, 15000 }, { 2, 15000 } }, G(9), 3 },
    { 4, 2016000, { { 0, 30000 }, { 3, 20000 } }, G(11), 4 },
    { 5, 4032000, { { 3, 40000 }, { 4, 20000 } }, G(13), 5 },
    /* 1.5 */
    { 1, 12000, { { 0, 2000 }, { 1, 1000 } }, G(5), 1 },
    { 2, 24000, { { 2, 2000 }, { 1, 1000 } }, G(8), 2 },
    { 3, 72000, { { 3, 3000 }, { 4, 1500 } }, G(10), 3 },
    { 4, 2016000, { { 3, 10000 }, { 5, 5000 } }, G(15), 4 },
    { 5, 4032000, { { 4, 20000 }, { 5, 10000 } }, G(20), 5 },
    /* 1.6 */
    { 1, 36000, { { 1, 40 }, { 2, 40 } }, L(1, 1, 1), 50 },
    { 2, 432000, { { 0, 250 }, { 2, 250 } }, L(1, 4, 1), 150 },
    { 3, 1296000, { { 0, 5000 }, { 1, 5000 } }, L(1, 4, 3), 400 },
    { 4, 2592000, { { 3, 10000 }, { 5, 5000 } }, L(1, 4, 5), 950 },
    /* 1.7 */
    { 1, 48000, { { 0, 40 }, { 1, 40 } }, L(1, 1, 2), 30 },
    { 2, 576000, { { 1, 250 }, { 2, 250 } }, L(1, 4, 1), 90 },
    { 3, 1440000, { { 0, 5000 }, { 1, 5000 } }, L(1, 4, 3), 210 },
    { 4, 2880000, { { 1, 15000 }, { 5, 8000 } }, L(1, 4, 5), 470 },
    /* 1.8 */
    { 1, 48000, { { 0, 40 }, { 2, 40 } }, L(1, 1, 3), 30 },
    { 2, 576000, { { 0, 250 }, { 2, 250 } }, L(1, 4, 1), 90 },
    { 3, 1440000, { { 1, 5000 }, { 2, 5000 } }, L(1, 4, 3), 210 },
    { 4, 3456000, { { 0, 25000 }, { 3, 15000 } }, L(1, 4, 5), 470 },
    /* 1.9 */
    { 1, 72000, { { 0, 40 }, { 1, 40 } }, L(1, 1, 4), 2 },
    { 2, 720000, { { 0, 300 }, { 1, 300 } }, L(1, 4, 1), 6 },
    { 3, 1728000, { { 0, 5000 }, { 2, 5000 } }, L(1, 4, 3), 12 },
    { 4, 3456000, { { 3, 30000 }, { 5, 5000 } }, L(1, 4, 5), 25 },
    /* 1.10 */
    { 1, 72000, { { 1, 40 }, { 2, 40 } }, L(1, 1, 5), 2 },
    { 2, 720000, { { 0, 300 }, { 2, 300 } }, L(1, 4, 1), 6 },
    { 3, 1728000, { { 1, 5000 }, { 2, 5000 } }, L(1, 4, 3), 12 },
    { 4, 3456000, { { 0, 30000 } }, L(1, 4, 5), 25 },
    /* 1.11 */
    { 1, 144000, { { 0, 40 }, { 2, 40 } }, L(1, 1, 6), 15 },
    { 2, 1008000, { { 0, 500 }, { 1, 500 } }, L(1, 4, 1), 30 },
    { 3, 3024000, { { 0, 5000 }, { 1, 5000 } }, L(1, 4, 3), 60 },
    { 4, 6048000, { { 2, 25000 }, { 5, 10000 } }, L(1, 4, 5), 115 },
    /* 1.12 */
    { 1, 144000, { { 1, 40 }, { 2, 40 } }, L(1, 1, 7), 15 },
    { 2, 1008000, { { 1, 500 }, { 2, 500 } }, L(1, 4, 1), 30 },
    { 3, 3024000, { { 0, 5000 }, { 2, 5000 } }, L(1, 4, 3), 60 },
    { 4, 6048000, { { 3, 15000 }, { 4, 10000 } }, L(1, 4, 5), 115 },
    /* 1.13 */
    { 1, 288000, { { 0, 100 }, { 3, 60 } }, L(1, 1, 8), 1 },
    { 2, 576000, { { 3, 250 }, { 4, 200 } }, L(1, 4, 2), 2 },
    { 3, 1440000, { { 3, 4000 }, { 4, 2000 } }, L(1, 4, 4), 5 },
    { 4, 3168000, { { 0, 50000 }, { 4, 10000 } }, L(1, 4, 5), 9 },
    { 5, 6480000, { { 3, 30000 }, { 4, 20000 } }, G(14), 19 },
    /* 1.14 */
    { 1, 864000, { { 1, 100 }, { 4, 60 } }, L(1, 1, 9), 1 },
    { 2, 2592000, { { 4, 2000 }, { 5, 500 } }, L(1, 4, 4), 3 },
    { 3, 7200000, { { 0, 30000 }, { 4, 10000 } }, L(1, 4, 5), 6 },
    /* 1.15 */
    { 1, 720000, { { 1, 80 }, { 2, 80 } }, L(1, 1, 10), 5 },
    { 2, 1728000, { { 1, 6000 }, { 3, 3000 } }, L(1, 4, 3), 15 },
    { 3, 3600000, { { 0, 10000 }, { 3, 6000 } }, L(1, 4, 4), 30 },
    { 4, 7920000, { { 2, 25000 }, { 4, 15000 } }, L(1, 4, 5), 65 },
    /* 1.16 */
    { 1, 720000, { { 0, 80 }, { 1, 80 } }, L(1, 1, 11), 5 },
    { 2, 1440000, { { 2, 6000 }, { 3, 3000 } }, L(1, 4, 3), 15 },
    { 3, 2880000, { { 0, 10000 }, { 3, 6000 } }, L(1, 4, 4), 30 },
    { 4, 6480000, { { 1, 30000 }, { 4, 20000 } }, L(1, 4, 5), 65 },
    /* 1.17 */
    { 1, 1296000, { { 1, 500 }, { 2, 500 } }, L(1, 1, 12), 5 },
    { 2, 3024000, { { 1, 10000 }, { 5, 500 } }, L(1, 4, 3), 15 },
    { 3, 6480000, { { 0, 30000 }, { 3, 20000 } }, L(1, 4, 4), 25 },
    { 4, 14400000, { { 2, 45000 }, { 4, 25000 } }, L(1, 4, 5), 45 },
    /* 1.18 */
    { 1, 1296000, { { 0, 500 }, { 1, 500 } }, L(1, 1, 13), 5 },
    { 2, 3024000, { { 2, 10000 }, { 5, 500 } }, L(1, 4, 3), 12 },
    { 3, 6480000, { { 1, 30000 }, { 5, 5000 } }, L(1, 4, 4), 25 },
    { 4, 14400000, { { 0, 60000 }, { 5, 15000 } }, L(1, 4, 5), 50 },
    /* 1.19 */
    { 1, 1296000, { { 0, 500 }, { 2, 500 } }, L(1, 1, 14), 7 },
    { 2, 3024000, { { 3, 3000 }, { 5, 800 } }, L(1, 4, 3), 15 },
    { 3, 6480000, { { 2, 20000 }, { 3, 10000 } }, L(1, 4, 4), 32 },
    { 4, 14400000, { { 1, 50000 }, { 4, 20000 } }, L(1, 4, 5), 65 },
    /* 1.20 */
    { 1, 1296000, { { 1, 500 }, { 2, 500 } }, L(1, 1, 15), 7 },
    { 2, 3024000, { { 3, 3000 }, { 4, 800 } }, L(1, 4, 3), 15 },
    { 3, 6480000, { { 3, 20000 }, { 4, 10000 } }, L(1, 4, 4), 32 },
    { 4, 14400000, { { 3, 40000 }, { 4, 20000 } }, L(1, 4, 5), 65 },
    /* 1.21 */
    { 1, 2160000, { { 0, 8000 }, { 1, 8000 } }, L(1, 1, 16), 1 },
    { 2, 6480000, { { 1, 12000 }, { 2, 12000 } }, L(1, 4, 4), 3 },
    { 3, 17280000, { { 5, 20000 } }, L(1, 4, 5), 9 },
    /* 1.22 */
    { 1, 2160000, { { 0, 8000 }, { 2, 8000 } }, L(1, 1, 17), 1 },
    { 2, 6480000, { { 0, 12000 }, { 1, 12000 } }, L(1, 4, 4), 3 },
    { 3, 17280000, { { 5, 20000 } }, L(1, 4, 5), 9 },
    /* 1.23 */
    { 1, 1584000, { { 3, 4000 }, { 4, 1000 } }, L(1, 1, 18), 1 },
    { 2, 3600000, { { 0, 10000 }, { 4, 3000 } }, L(1, 4, 3), 3 },
    { 3, 7920000, { { 0, 25000 }, { 4, 10000 } }, L(1, 4, 4), 9 },
    { 4, 15840000, { { 1, 45000 }, { 4, 20000 } }, L(1, 4, 5), 19 },
    /* 1.24 */
    { 1, 1584000, { { 3, 4000 }, { 4, 1000 } }, L(1, 1, 19), 1 },
    { 2, 3600000, { { 4, 3000 }, { 5, 1000 } }, L(1, 4, 3), 3 },
    { 3, 7920000, { { 1, 20000 }, { 4, 10000 } }, L(1, 4, 4), 9 },
    { 4, 15840000, { { 2, 50000 }, { 5, 25000 } }, L(1, 4, 5), 19 },
    /* 1.25 */
    { 1, 2304000, { { 0, 10000 }, { 5, 1000 } }, L(1, 1, 20), 10 },
    { 2, 5760000, { { 1, 25000 }, { 5, 5000 } }, L(1, 4, 3), 30 },
    { 3, 12960000, { { 2, 45000 }, { 4, 15000 } }, L(1, 4, 4), 70 },
    { 4, 28800000, { { 3, 50000 }, { 5, 20000 } }, L(1, 4, 5), 140 },
    /* 1.26 a 1.28 */
    { 1, 144000, { { 0, 5000 }, { 2, 5000 } }, G(8), 1 },
    { 1, 432000, { { 1, 12000 }, { 4, 5000 } }, G(12), 1 },
    { 1, 1008000, { { 3, 30000 }, { 5, 5000 } }, G(16), 1 },
    /* 1.29 */
    { 1, 2592000, { { 0, 10000 }, { 3, 6000 } }, L(1, 1, 21), 20 },
    { 2, 7200000, { { 2, 25000 }, { 5, 10000 } }, L(1, 4, 4), 50 },
    { 3, 15840000, { { 1, 50000 }, { 33558502, 5000 } }, L(1, 4, 5), 100 },
    /* 1.30 */
    { 1, 2592000, { { 1, 10000 }, { 3, 6000 } }, L(1, 1, 22), 20 },
    { 2, 7200000, { { 0, 25000 }, { 5, 10000 } }, L(1, 4, 4), 50 },
    { 3, 15840000, { { 2, 50000 }, { 33558503, 5000 } }, L(1, 4, 5), 100 },
    /* 1.31 */
    { 1, 2880000, { { 2, 12000 }, { 3, 8000 } }, L(1, 1, 23), 10 },
    { 2, 8640000, { { 1, 30000 }, { 5, 15000 } }, G(12), 25 },
    { 3, 17856000, { { 0, 60000 }, { 33558504, 5000 } }, G(15), 50 },
    /* 1.32 */
    { 1, 2880000, { { 2, 12000 }, { 4, 8000 } }, L(1, 1, 24), 15 },
    { 2, 8640000, { { 0, 30000 }, { 5, 15000 } }, G(12), 40 },
    { 3, 17856000, { { 1, 60000 }, { 33558501, 5000 } }, G(15), 80 },
    /* 1.33 */
    { 1, 3456000, { { 1, 15000 }, { 4, 10000 } }, L(1, 1, 25), 1 },
    { 2, 10368000, { { 2, 40000 }, { 5, 20000 } }, L(1, 4, 5), 3 },
    { 3, 20736000, { { 0, 80000 }, { 33558503, 10000 } }, G(16), 7 },
    /* 1.34 */
    { 1, 3456000, { { 0, 15000 }, { 4, 10000 } }, L(1, 1, 26), 5 },
    { 2, 10368000, { { 1, 40000 }, { 5, 20000 } }, L(1, 4, 5), 10 },
    { 3, 20736000, { { 2, 80000 }, { 33558504, 10000 } }, G(16), 20 },
    /* 1.35 */
    { 1, 4320000, { { 1, 20000 }, { 5, 12000 } }, L(1, 1, 27), 8 },
    { 2, 12672000, { { 3, 50000 }, { 4, 25000 } }, L(1, 4, 5), 15 },
    { 3, 24192000, { { 3, 80000 }, { 33558501, 10000 } }, G(17), 30 },
    /* 1.36 */
    { 1, 4320000, { { 0, 20000 }, { 5, 12000 } }, L(1, 1, 28), 10 },
    { 2, 12672000, { { 3, 50000 }, { 4, 25000 } }, L(1, 4, 5), 17 },
    { 3, 24192000, { { 3, 80000 }, { 33558502, 10000 } }, G(17), 25 },
    /* 1.37 */
    { 1, 5760000, { { 2, 35000 }, { 5, 20000 } }, L(1, 1, 29), 1 },
    { 2, 14400000, { { 4, 40000 }, { 5, 30000 } }, G(15), 3 },
    { 3, 28800000, { { 4, 50000 }, { 33558503, 15000 } }, G(19), 7 },
    /* 1.38 */
    { 1, 5760000, { { 1, 35000 }, { 5, 20000 } }, L(1, 1, 30), 3 },
    { 2, 14400000, { { 4, 40000 }, { 5, 30000 } }, G(15), 6 },
    { 3, 28800000, { { 5, 50000 }, { 33558504, 15000 } }, G(19), 10 },

    /* 2.0 */
    { 1, 12000, { { 0, 300 }, { 1, 300 } }, L(1, 5, 1), 1 },
    { 2, 24000, { { 1, 500 }, { 2, 500 } }, G(6), 2 },
    { 3, 36000, { { 2, 800 }, { 0, 800 } }, G(7), 3 },
    { 4, 72000, { { 3, 800 }, { 4, 500 } }, L(1, 5, 2), 4 },
    { 5, 144000, { { 4, 500 }, { 5, 300 } }, G(9), 5 },
    { 6, 288000, { { 3, 3000 }, { 4, 2000 } }, L(1, 5, 3), 6 },
    { 7, 432000, { { 3, 5000 }, { 5, 3000 } }, G(11), 7 },
    { 8, 576000, { { 4, 6000 }, { 5, 4000 } }, G(12), 8 },
    { 9, 1008000, { { 33558501, 800 }, { 33558503, 800 } }, G(13), 9 },
    { 10, 1440000, { { 33558502, 800 }, { 33558504, 800 } }, L(1, 5, 4), 10 },
    /* 2.1 */
    { 1, 1000, { { 0, 40 }, { 1, 40 } }, G(2), 1 },
    { 2, 12000, { { 1, 300 }, { 2, 300 } }, L(1, 5, 1), 2 },
    { 3, 24000, { { 2, 500 }, { 0, 500 } }, G(6), 3 },
    { 4, 36000, { { 0, 800 }, { 1, 800 } }, G(7), 4 },
    { 5, 72000, { { 3, 800 }, { 4, 500 } }, L(1, 5, 2), 5 },
    { 6, 144000, { { 4, 500 }, { 5, 300 } }, G(9), 6 },
    { 7, 288000, { { 0, 8000 }, { 1, 4000 } }, L(1, 5, 3), 7 },
    { 8, 432000, { { 2, 8000 }, { 1, 4000 } }, G(11), 8 },
    { 9, 576000, { { 3, 6000 }, { 4, 3000 } }, G(12), 9 },
    { 10, 720000, { { 3, 8000 }, { 5, 4000 } }, G(13), 10 },
    { 11, 1008000, { { 4, 10000 }, { 5, 6000 } }, G(14), 11 },
    /* 2.2 */
    { 1, 1000, { { 1, 40 }, { 2, 40 } }, G(2), 1 },
    { 2, 3000, { { 0, 60 }, { 1, 60 } }, G(3), 2 },
    { 3, 12000, { { 2, 300 }, { 0, 300 } }, L(1, 5, 1), 3 },
    { 4, 30000, { { 0, 500 }, { 1, 500 } }, G(6), 4 },
    { 5, 36000, { { 1, 800 }, { 2, 800 } }, G(7), 5 },
    { 6, 72000, { { 3, 800 }, { 4, 500 } }, L(1, 5, 2), 6 },
    { 7, 144000, { { 4, 500 }, { 5, 300 } }, G(9), 7 },
    { 8, 288000, { { 1, 8000 }, { 0, 4000 } }, L(1, 5, 3), 8 },
    { 9, 432000, { { 2, 8000 }, { 0, 4000 } }, G(11), 9 },
    { 10, 576000, { { 3, 8000 }, { 4, 4000 } }, G(12), 10 },
    { 11, 720000, { { 4, 8000 }, { 5, 4000 } }, G(13), 11 },
    { 12, 1152000, { { 33558502, 800 }, { 33558504, 800 } }, G(14), 12 },
    { 13, 1728000, { { 33558501, 800 }, { 33558503, 800 } }, L(1, 5, 4), 13 },
    /* 2.3 */
    { 1, 1000, { { 0, 40 }, { 2, 40 } }, G(2), 1 },
    { 2, 3000, { { 1, 60 }, { 2, 60 } }, G(3), 2 },
    { 3, 12000, { { 0, 300 }, { 1, 150 } }, L(1, 5, 1), 3 },
    { 4, 24000, { { 2, 500 }, { 0, 250 } }, G(6), 4 },
    { 5, 36000, { { 1, 800 }, { 2, 400 } }, G(7), 5 },
    { 6, 72000, { { 3, 800 }, { 4, 500 } }, L(1, 5, 2), 6 },
    { 7, 288000, { { 3, 5000 }, { 4, 3000 } }, L(1, 5, 3), 7 },
    { 8, 432000, { { 3, 8000 }, { 5, 4000 } }, G(11), 8 },
    { 9, 576000, { { 4, 8000 }, { 5, 4000 } }, G(12), 9 },
    { 10, 1008000, { { 4, 12000 }, { 5, 6000 } }, G(13), 10 },
    /* 2.4 */
    { 1, 3000, { { 0, 60 }, { 2, 60 } }, G(3), 1 },
    { 2, 6000, { { 3, 30 } }, G(4), 2 },
    { 3, 12000, { { 2, 300 }, { 1, 150 } }, L(1, 5, 1), 3 },
    { 4, 24000, { { 1, 500 }, { 0, 250 } }, G(6), 4 },
    { 5, 36000, { { 0, 800 }, { 2, 400 } }, G(7), 5 },
    { 6, 288000, { { 3, 8000 }, { 4, 4000 } }, L(1, 5, 4), 6 },
    { 7, 432000, { { 3, 10000 }, { 5, 5000 } }, L(1, 5, 5), 7 },
    { 8, 576000, { { 4, 12000 }, { 5, 6000 } }, L(1, 5, 5), 8 },
};
_Static_assert(sizeof(kLabLevels) / sizeof(kLabLevels[0]) == LAB_LEVEL_TOTAL, "Dispatch lab levels");

#undef G
#undef L

/* Areia de Pontos: pontos por unidade */
static const struct { UInt32 Item; Int32 Points; } kLabTimeItems[] = {
    { 33558499, 1000 }, { 67108876, 6000 }, { 67108877, 30000 }, { 67108878, 60000 },
};

static Int32 LabSlotIndex(Int32 Category, Int32 Slot) {
    if (Category < 0 || Category >= RUNTIME_DISPATCH_LAB_CATEGORY_COUNT || Slot < 0 || Slot >= kLabSlotCounts[Category]) return -1;
    for (Int32 Index = 0; Index < Category; Index++) Slot += kLabSlotCounts[Index];
    return Slot;
}

static const struct _LabLevel* LabLevel(Int32 Category, Int32 Slot, Int32 Level) {
    const Int32 SlotIndex = LabSlotIndex(Category, Slot);
    if (SlotIndex < 0 || Level < 1 || Level > kLabSlots[SlotIndex].LevelMax) return NULL;
    Int32 First = 0;
    for (Int32 Index = 0; Index < SlotIndex; Index++) First += kLabSlots[Index].LevelMax;
    const struct _LabLevel* Row = &kLabLevels[First + Level - 1];
    return Row->Level == Level ? Row : NULL;
}

/* Valor do nivel atual da pesquisa que da esse bonus; o nivel novo substitui o anterior (0x14012177C) */
static Int32 LabReward(const struct _RTDispatchInfo* Info, UInt8 Kind, Int32 RewardIndex) {
    Int32 SlotIndex = 0;
    for (Int32 Category = 0; Category < RUNTIME_DISPATCH_LAB_CATEGORY_COUNT; Category++) {
        for (Int32 Slot = 0; Slot < kLabSlotCounts[Category]; Slot++, SlotIndex++) {
            if (kLabSlots[SlotIndex].Kind != Kind || kLabSlots[SlotIndex].Index != RewardIndex) continue;
            const struct _LabLevel* Row = LabLevel(Category, Slot, Info->LabLevels[Category][Slot]);
            return Row ? Row->Value : 0;
        }
    }
    return 0;
}

Int32 RTDispatchLabForceCode(const struct _RTDispatchInfo* Info, Int32 ForceCode) {
    return LabReward(Info, LAB_REWARD_FORCE_CODE, ForceCode);
}

Int32 RTDispatchLabService(const struct _RTDispatchInfo* Info, Int32 Service) {
    return LabReward(Info, LAB_REWARD_SERVICE, Service);
}

/* PetAssistant: 1 pesquisa, 2 com 6 pets de apoio, 3 com 12 e 4 com 18 */
static Int32 LabResearchLimit(const struct _RTDispatchInfo* Info) {
    return 1 + Info->SupportPetCount / RUNTIME_DISPATCH_SUPPORT_PETS_PER_CATEGORY;
}

/* Pontos por minuto (0x140119A84): 100 + FCode 242 do grau (a partir do 11), da pesquisa 1.0 e de 1% por pet de apoio */
static Int64 LabTimePoints(const struct _RTDispatchInfo* Info) {
    const Int32 Percent = MAX(0, MIN(Info->Grade - 10, 10)) + RTDispatchLabForceCode(Info, LAB_FORCE_CODE_TIME_POINTS) + Info->SupportPetCount;
    return (Int64)LAB_TIME_POINTS * (100 + Percent) / 100;
}

static Int32 LabFindResearch(const struct _RTDispatchInfo* Info, Int32 Category, Int32 Slot) {
    for (Int32 Index = 0; Index < Info->ResearchCount; Index++) {
        if (Info->Researches[Index].Category == Category && Info->Researches[Index].Slot == Slot) return Index;
    }
    return -1;
}

static Void LabRemoveResearch(struct _RTDispatchInfo* Info, Int32 Index) {
    Info->ResearchCount--;
    memmove(&Info->Researches[Index], &Info->Researches[Index + 1], sizeof(Info->Researches[0]) * (Info->ResearchCount - Index));
    memset(&Info->Researches[Info->ResearchCount], 0, sizeof(Info->Researches[0]));
}

Int64 RTDispatchResearchCost(const struct _RTDispatchInfo* Info, Int32 Index) {
    const struct _RTDispatchResearch* Research = &Info->Researches[Index];
    const Int32 SlotIndex = LabSlotIndex(Research->Category, Research->Slot);
    const struct _LabLevel* Row = SlotIndex < 0 ? NULL
        : LabLevel(Research->Category, Research->Slot, Info->LabLevels[Research->Category][Research->Slot] + 1);
    return Row ? Row->Points : 0;
}

static Int64 LabProgress(const struct _RTDispatchInfo* Info, Int32 Index, Int64 NowSeconds) {
    const struct _RTDispatchResearch* Research = &Info->Researches[Index];
    const Int64 Total = RTDispatchResearchCost(Info, Index) * RUNTIME_DISPATCH_RESEARCH_SCALE;
    const Int64 Rate = LabTimePoints(Info), Elapsed = NowSeconds - Research->UpdateTime;
    if (Elapsed <= 0 || Research->Progress >= Total) return MIN(Research->Progress, Total);
    /* Compara antes de multiplicar, para um tempo muito longo nao estourar */
    return Elapsed >= (Total - Research->Progress + Rate - 1) / Rate ? Total : Research->Progress + Elapsed * Rate;
}

Int64 RTDispatchResearchPoints(const struct _RTDispatchInfo* Info, Int32 Index, Int64 NowSeconds) {
    return LabProgress(Info, Index, NowSeconds) / RUNTIME_DISPATCH_RESEARCH_SCALE;
}

Bool RTDispatchLabValidate(const struct _RTDispatchInfo* Info) {
    for (Int32 Category = 0; Category < RUNTIME_DISPATCH_LAB_CATEGORY_COUNT; Category++) {
        for (Int32 Slot = 0; Slot < RUNTIME_DISPATCH_LAB_SLOT_COUNT; Slot++) {
            const Int32 SlotIndex = LabSlotIndex(Category, Slot);
            if (Info->LabLevels[Category][Slot] > (SlotIndex < 0 ? 0 : kLabSlots[SlotIndex].LevelMax)) return false;
        }
    }
    if (Info->ResearchCount < 0 || Info->ResearchCount > RUNTIME_DISPATCH_MAX_RESEARCHES) return false;
    for (Int32 Index = 0; Index < Info->ResearchCount; Index++) {
        const struct _RTDispatchResearch* Research = &Info->Researches[Index];
        const Int64 Cost = RTDispatchResearchCost(Info, Index);
        if (!Cost || LabFindResearch(Info, Research->Category, Research->Slot) != Index || Research->UpdateTime <= 0 ||
            Research->Progress < 0 || Research->Progress > Cost * RUNTIME_DISPATCH_RESEARCH_SCALE) return false;
    }
    if (Info->SupportPetCount < 0 || Info->SupportPetCount > RUNTIME_DISPATCH_MAX_SUPPORT_PETS) return false;
    Int32 Counts[RUNTIME_DISPATCH_LAB_CATEGORY_COUNT] = { 0 };
    for (Int32 Index = 0; Index < Info->SupportPetCount; Index++) {
        const struct _RTDispatchSupportPet* Support = &Info->SupportPets[Index];
        if (!Support->Pet || Support->Category >= RUNTIME_DISPATCH_LAB_CATEGORY_COUNT ||
            ++Counts[Support->Category] > RUNTIME_DISPATCH_SUPPORT_PETS_PER_CATEGORY) return false;
        for (Int32 Other = 0; Other < Index; Other++) if (Info->SupportPets[Other].Pet == Support->Pet) return false;
    }
    return true;
}

Void RTDispatchLabUpdateTime(struct _RTDispatchInfo* Info, Int64 NowSeconds) {
    for (Int32 Index = 0; Index < Info->ResearchCount; Index++) {
        if (NowSeconds <= Info->Researches[Index].UpdateTime) continue;
        Info->Researches[Index].Progress = LabProgress(Info, Index, NowSeconds);
        Info->Researches[Index].UpdateTime = NowSeconds;
    }
}

static Bool LabConditionIsMet(const struct _RTDispatchInfo* Info, Int32 Condition) {
    if (Condition >= 0) return Info->Grade >= Condition;
    Condition = -Condition;
    return Info->LabLevels[Condition / 10000][Condition / 100 % 100] >= Condition % 100;
}

/* Gasta Count unidades do item nos slots pedidos, na ordem em que o cliente mandou, porque ele gasta sozinho nessa ordem */
Bool RTDispatchTakeItems(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory, UInt32 ItemID, Int64 Count,
    const UInt16* InventorySlots, Int32 InventorySlotCount) {
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (Int32)ItemID);
    if (!Data) return false;
    for (Int32 Index = 0; Index < InventorySlotCount && Count > 0; Index++) {
        if (InventorySlots[Index] >= RUNTIME_INVENTORY_TOTAL_SIZE) return false;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, InventorySlots[Index]);
        if (!Slot || (Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != ItemID) continue;
        const Int64 Stack = (Int64)MAX(1, RTItemGetStackCount(Data->ItemType, Slot->ItemOptions));
        if (Stack > Count) {
            Slot->ItemOptions = RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, (UInt64)(Stack - Count));
            Count = 0;
        } else {
            if (!RTInventoryClearSlot(Runtime, Inventory, InventorySlots[Index])) return false;
            Count -= Stack;
        }
    }
    return Count == 0;
}

UInt32 RTDispatchResearchStart(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Category, Int32 Slot, const UInt16* InventorySlots, Int32 InventorySlotCount, Int64 NowSeconds, Bool* UsedItems) {
    *UsedItems = false;
    if (LabSlotIndex(Category, Slot) < 0) return RUNTIME_DISPATCH_INVALID;
    const struct _LabLevel* Row = LabLevel(Category, Slot, Info->LabLevels[Category][Slot] + 1);
    if (!Row || LabFindResearch(Info, Category, Slot) >= 0) return RUNTIME_DISPATCH_INVALID;
    if (Info->ResearchCount >= MIN(LabResearchLimit(Info), RUNTIME_DISPATCH_MAX_RESEARCHES)) return RUNTIME_DISPATCH_FAILED;
    if (!LabConditionIsMet(Info, Row->Condition)) return RUNTIME_DISPATCH_CONDITIONS;

    for (Int32 Index = 0; Index < LAB_COST_COUNT; Index++) {
        const struct _LabCost* Cost = &Row->Costs[Index];
        if (!Cost->Count) continue;
        if (Cost->Type < RUNTIME_DISPATCH_CRYSTAL_COUNT) {
            if (Info->Crystals[Cost->Type] < Cost->Count) return RUNTIME_DISPATCH_FAILED;
            Info->Crystals[Cost->Type] -= Cost->Count;
        } else {
            if (!RTDispatchTakeItems(Runtime, Inventory, Cost->Type, Cost->Count, InventorySlots, InventorySlotCount)) return RUNTIME_DISPATCH_FAILED;
            *UsedItems = true;
        }
    }

    struct _RTDispatchResearch* Research = &Info->Researches[Info->ResearchCount++];
    memset(Research, 0, sizeof(*Research));
    Research->Category = (UInt8)Category;
    Research->Slot = (UInt8)Slot;
    Research->UpdateTime = NowSeconds;
    return RUNTIME_DISPATCH_SUCCESS;
}

UInt32 RTDispatchResearchCancel(struct _RTDispatchInfo* Info, Int32 Category, Int32 Slot) {
    const Int32 Found = LabFindResearch(Info, Category, Slot);
    if (Found < 0) return RUNTIME_DISPATCH_INVALID;
    LabRemoveResearch(Info, Found);
    return RUNTIME_DISPATCH_SUCCESS;
}

UInt32 RTDispatchResearchComplete(struct _RTDispatchInfo* Info, Int32 Category, Int32 Slot, Int64 NowSeconds,
    const struct _RTDispatchSource* Source) {
    const Int32 Found = LabFindResearch(Info, Category, Slot);
    if (Found < 0) return RUNTIME_DISPATCH_INVALID;
    if (RTDispatchResearchPoints(Info, Found, NowSeconds) < RTDispatchResearchCost(Info, Found)) return RUNTIME_DISPATCH_NOT_FINISHED;
    /* As outras pesquisas contam ate agora com o bonus antigo */
    RTDispatchLabUpdateTime(Info, NowSeconds);
    LabRemoveResearch(Info, Found);
    Info->LabLevels[Category][Slot]++;
    return RTDispatchFill(Info, Source) ? RUNTIME_DISPATCH_SUCCESS : RUNTIME_DISPATCH_FAILED;
}

Int32 RTDispatchTimeItemPoints(UInt32 ItemID) {
    for (UInt32 Index = 0; Index < sizeof(kLabTimeItems) / sizeof(kLabTimeItems[0]); Index++) {
        if (kLabTimeItems[Index].Item == (ItemID & RUNTIME_ITEM_MASK_INDEX)) return kLabTimeItems[Index].Points;
    }
    return 0;
}

UInt32 RTDispatchResearchAddItems(RTRuntimeRef Runtime, struct _RTDispatchInfo* Info, RTCharacterInventoryInfoRef Inventory,
    Int32 Category, Int32 Slot, UInt32 ItemID, Int32 Quantity, const UInt16* InventorySlots, Int32 InventorySlotCount, Int64 NowSeconds) {
    const Int32 Found = LabFindResearch(Info, Category, Slot);
    const Int64 Points = RTDispatchTimeItemPoints(ItemID);
    if (Found < 0 || !Points || Quantity < 1) return RUNTIME_DISPATCH_INVALID;
    RTDispatchLabUpdateTime(Info, NowSeconds);
    const Int64 Total = RTDispatchResearchCost(Info, Found) * RUNTIME_DISPATCH_RESEARCH_SCALE;
    struct _RTDispatchResearch* Research = &Info->Researches[Found];
    if (Research->Progress >= Total) return RUNTIME_DISPATCH_FAILED;
    if (!RTDispatchTakeItems(Runtime, Inventory, ItemID & RUNTIME_ITEM_MASK_INDEX, Quantity, InventorySlots, InventorySlotCount)) return RUNTIME_DISPATCH_FAILED;
    Research->Progress = MIN(Total, Research->Progress + Points * Quantity * RUNTIME_DISPATCH_RESEARCH_SCALE);
    /* O cliente soma os pontos e marca como pronta sozinho */
    if (Research->Progress >= Total) Research->ReadyNotified = true;
    return RUNTIME_DISPATCH_SUCCESS;
}

Bool RTDispatchIsSupportPet(const struct _RTDispatchInfo* Info, UInt32 Pet) {
    for (Int32 Index = 0; Index < Info->SupportPetCount; Index++) if (Info->SupportPets[Index].Pet == Pet) return true;
    return false;
}

UInt32 RTDispatchSupportPetAdd(struct _RTDispatchInfo* Info, Int32 Category, UInt32 Pet, Int64 NowSeconds) {
    if (Category < 0 || Category >= RUNTIME_DISPATCH_LAB_CATEGORY_COUNT || !Pet) return RUNTIME_DISPATCH_INVALID;
    if (!RTDispatchPetIsFree(Info, Pet, NowSeconds)) return RUNTIME_DISPATCH_PET_UNAVAILABLE;
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Info->SupportPetCount; Index++) if (Info->SupportPets[Index].Category == Category) Count++;
    if (Count >= RUNTIME_DISPATCH_SUPPORT_PETS_PER_CATEGORY) return RUNTIME_DISPATCH_FAILED;
    RTDispatchLabUpdateTime(Info, NowSeconds);
    Info->SupportPets[Info->SupportPetCount].Category = (UInt8)Category;
    Info->SupportPets[Info->SupportPetCount].Pet = Pet;
    Info->SupportPetCount++;
    return RUNTIME_DISPATCH_SUCCESS;
}

UInt32 RTDispatchSupportPetRemove(struct _RTDispatchInfo* Info, Int32 Category, UInt32 Pet, Int64 NowSeconds) {
    Int32 Found = 0;
    while (Found < Info->SupportPetCount && (Info->SupportPets[Found].Category != Category || Info->SupportPets[Found].Pet != Pet)) Found++;
    if (Found == Info->SupportPetCount) return RUNTIME_DISPATCH_INVALID;
    RTDispatchLabUpdateTime(Info, NowSeconds);
    Info->SupportPetCount--;
    memmove(&Info->SupportPets[Found], &Info->SupportPets[Found + 1], sizeof(Info->SupportPets[0]) * (Info->SupportPetCount - Found));
    memset(&Info->SupportPets[Info->SupportPetCount], 0, sizeof(Info->SupportPets[0]));
    return RUNTIME_DISPATCH_SUCCESS;
}
