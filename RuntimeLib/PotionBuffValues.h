#pragma once

/* Pocoes de buff tipo 27 (opcao 0 = codigo do atributo, 8 = duracao em ms). O item.enc EP42 nao traz o valor (o tooltip mostra +0)
   e o multibuff.enc nao cobre estes itens: valores escolhidos pelo nivel (Nv/LV 1-3), calibrados nas pocoes oficiais do
   multibuff.enc (gen_potion27.py, 15/11). value_type 1 = fixo, 2 = %. Ajustar aqui. */

struct _RTPotionBuffValue { int ItemID; int ForceCode; int ForceValue; int ValueType; };

static const struct _RTPotionBuffValue kRTPotionBuffValues[] = {
    { 646, 43, 30, 2 }, /* Poção da Boa Sorte [ALZ] (LV 3) */
    { 647, 43, 10, 2 }, /* Poção da Boa Sorte [ALZ] (LV 1) */
    { 657, 6, 200, 1 }, /* Poção de Concentração (LV 1) */
    { 658, 7, 100, 1 }, /* Poção de Reflexo (LV 1) */
    { 659, 1, 300, 1 }, /* Poção da Vitalidade (LV 1) */
    { 660, 3, 40, 1 }, /* Poção para Aguçar (LV 1) */
    { 661, 4, 40, 1 }, /* Poção Condensadora de Mana (LV 1) */
    { 662, 37, 8, 1 }, /* Poção Regeneradora Vital (LV 1) */
    { 664, 5, 30, 1 }, /* Poção de Rigidez (LV 1) */
    { 665, 39, 50, 1 }, /* Poção de Investida (LV 1) */
    { 669, 43, 20, 2 }, /* Poção da Boa Sorte [ALZ] (LV 2) */
    { 672, 30, 5, 2 }, /* Poção de Mestre em Espada */
    { 673, 32, 5, 2 }, /* Poção de Mestre em Magia */
    { 674, 36, 100, 1 }, /* Poção de Esquiva */
    { 848, 6, 600, 1 }, /* Poção de Concentração (LV 2) */
    { 849, 7, 300, 1 }, /* Poção de Reflexo (LV 2) */
    { 850, 1, 500, 1 }, /* Poção da Vitalidade (LV 2) */
    { 851, 3, 60, 1 }, /* Poção para Aguçar (LV 2) */
    { 852, 4, 60, 1 }, /* Poção Condensadora de Mana (LV 2) */
    { 853, 37, 12, 1 }, /* Poção Regeneradora Vital (LV 2) */
    { 855, 5, 45, 1 }, /* Poção de Rigidez (LV 2) */
    { 856, 39, 75, 1 }, /* Poção de Investida (LV 2) */
    { 858, 8, 15, 2 }, /* Poção Esmagadora (LV 2) */
    { 859, 41, 7, 2 }, /* Poção de Técnica (LV 2) */
    { 860, 6, 1200, 1 }, /* Poção de Concentração (LV 3) */
    { 861, 7, 600, 1 }, /* Poção de Reflexo (LV 3) */
    { 862, 1, 800, 1 }, /* Poção da Vitalidade (LV 3) */
    { 863, 3, 80, 1 }, /* Poção para Aguçar (LV 3) */
    { 864, 4, 80, 1 }, /* Poção Condensadora de Mana (LV 3) */
    { 865, 37, 16, 1 }, /* Poção Regeneradora Vital (LV 3) */
    { 866, 38, 16, 1 }, /* Poção de Regeneração de Força Arcana (LV 3) */
    { 867, 5, 60, 1 }, /* Poção de Rigidez (LV 3) */
    { 868, 39, 100, 1 }, /* Poção de Investida (LV 3) */
    { 869, 9, 7, 2 }, /* Poção Crítica (LV 3) */
    { 870, 8, 20, 2 }, /* Poção Esmagadora (LV 3) */
    { 871, 41, 10, 2 }, /* Poção de Técnica (LV 3) */
    { 1228, 5, 30, 1 }, /* Sopa de Arroz */
    { 1229, 1, 300, 1 }, /* Sopa de Arroz Natural */
    { 1240, 1, 300, 1 }, /* Folha de bambu */
    { 1241, 5, 30, 1 }, /* Dose de bambu */
    { 1385, 5, 30, 1 }, /* Broto de bambu macio */
    { 1386, 1, 300, 1 }, /* Broto de bambu saboroso */
    { 1387, 9, 3, 2 }, /* Folha de bambu de primavera (Pequena) */
    { 1388, 9, 7, 2 }, /* Folha de bambu de primavera (Grande) */
    { 1736, 1, 800, 1 }, /* Poção Vital (Nv. 3 / M.Guerra) */
    { 1737, 3, 40, 1 }, /* Poção para Aguçar */
    { 1738, 4, 40, 1 }, /* Poção Condensadora de Mana */
    { 1739, 5, 30, 1 }, /* Poção de Rigidez */
    { 1740, 30, 5, 2 }, /* Poção do Mestre em Espada */
    { 1741, 32, 5, 2 }, /* Poção do Mestre em Magia */
    { 2177, 3, 40, 1 }, /* Poção de Força (Iniciante) */
    { 2178, 4, 40, 1 }, /* Poção de Mágica (Iniciante) */
    { 2839, 103, 10, 2 }, /* Poção de Destruição de Aprimoramento */
    { 3499, 32, 30, 2 }, /* Elixir Mágico (Nv. 1): 30 = loja oficial 17/11 (opcoes 3845 = 30 << 7 | 5) */
    { 3500, 32, 7, 2 }, /* Elixir Mágico (Nv. 2) */
    { 3501, 32, 10, 2 }, /* Elixir Mágico (Nv. 3) */
    { 3502, 4, 40, 1 }, /* Elixir do Ataque Mágico (Nv. 1) */
    { 3503, 4, 60, 1 }, /* Elixir do Ataque Mágico (Nv. 2) */
    { 3504, 4, 80, 1 }, /* Elixir do Ataque Mágico (Nv. 3) */
    { 3505, 30, 30, 2 }, /* Elixir Físico (Nv. 1): 30 = loja oficial 17/11 (opcoes 3845 = 30 << 7 | 5) */
    { 3506, 30, 7, 2 }, /* Elixir Físico (Nv. 2) */
    { 3507, 30, 10, 2 }, /* Elixir Físico (Nv. 3) */
    { 3508, 3, 40, 1 }, /* Elixir do Ataque Físico (Nv. 1) */
    { 3509, 3, 60, 1 }, /* Elixir do Ataque Físico (Nv. 2) */
    { 3510, 3, 80, 1 }, /* Elixir do Ataque Físico (Nv. 3) */
    { 3511, 4, 40, 1 }, /* Cápsula do Ataque Mágico (Nv. 1) */
    { 3512, 4, 60, 1 }, /* Cápsula do Ataque Mágico (Nv. 2) */
    { 3513, 4, 80, 1 }, /* Cápsula do Ataque Mágico (Nv. 3) */
    { 3514, 3, 40, 1 }, /* Cápsula do Ataque Físico (Nv. 1) */
    { 3515, 3, 60, 1 }, /* Cápsula do Ataque Físico (Nv. 2) */
    { 3516, 3, 80, 1 }, /* Cápsula do Ataque Físico (Nv. 3) */
    { 3517, 8, 10, 2 }, /* Elixir Crítico (Nv. 1) */
    { 3518, 8, 15, 2 }, /* Elixir Crítico (Nv. 2) */
    { 3519, 8, 20, 2 }, /* Elixir Crítico (Nv. 3) */
    { 3520, 9, 3, 2 }, /* Elixir da Ira (Nv. 1) */
    { 3521, 9, 5, 2 }, /* Elixir da Ira (Nv. 2) */
    { 3522, 9, 7, 2 }, /* Elixir da Ira (Nv. 3) */
    { 3523, 117, 150, 1 }, /* Elixir do Vento (Nv. 1) */
    { 3524, 117, 300, 1 }, /* Elixir do Vento (Nv. 2) */
    { 3525, 117, 450, 1 }, /* Elixir do Vento (Nv. 3) */
    { 3526, 5, 30, 1 }, /* Elixir da Defesa (Nv. 1) */
    { 3527, 5, 45, 1 }, /* Elixir da Defesa (Nv. 2) */
    { 3528, 5, 60, 1 }, /* Elixir da Defesa (Nv. 3) */
    { 3529, 1, 300, 1 }, /* Elixir Psíquico (Nv. 1) */
    { 3530, 1, 500, 1 }, /* Elixir Psíquico (Nv. 2) */
    { 3531, 1, 800, 1 }, /* Elixir Psíquico (Nv. 3) */
    { 33554569, 78, 30, 1 }, /* Poção de Redução de Dano */
    { 33554570, 79, 100, 1 }, /* Poção de Acerto */
    { 33554571, 80, 30, 1 }, /* Poção de Perfurar */
    { 33555160, 80, 30, 1 }, /* Ovo Frito com Ketchup */
    { 33555161, 79, 100, 1 }, /* Ovo Frito */
    { 33558497, 114, 5, 2 }, /* Poção Mestre de Amplificação */
};
