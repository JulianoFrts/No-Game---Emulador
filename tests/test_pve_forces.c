#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "RuntimeLib/RuntimeLib.h"

/* Forcas 180-217 (Dominio Mitico/Asa): so valem contra monstros. Nomes do cliente EP42 (msg.enc word = codigo + 2091). */
struct _PveCase { Int32 Code; Int32 Base; Bool Defender; };

static const struct _PveCase kCases[] = {
    { 180, RUNTIME_ATTRIBUTE_ATTACK, false },                         /* PVE Ataque */
    { 183, RUNTIME_ATTRIBUTE_ATTACK_RATE, false },                    /* PVE Precisao */
    { 185, RUNTIME_ATTRIBUTE_CRITICAL_RATE, false },                  /* PVE Taxa Critica */
    { 187, RUNTIME_ATTRIBUTE_ACCURACY, false },                       /* PVE Acerto */
    { 193, RUNTIME_ATTRIBUTE_EVASION, true },                         /* PVE Bloqueio */
    { 197, RUNTIME_ATTRIBUTE_FINAL_DAMAGE_DECREASED, true },          /* PVE Dano Reduzido Final */
    { 201, RUNTIME_ATTRIBUTE_FINAL_DAMAGE_INCREASED, false },         /* PVE Dano Final UP */
    { 205, RUNTIME_ATTRIBUTE_CANCEL_IGNORE_DAMAGE_REDUCTION, true },  /* PVE Canc. Ig. Red Dano */
    { 207, RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_DAMAGE, false },  /* PVE Ignorar Resist Dano Critico */
    { 209, RUNTIME_ATTRIBUTE_CANCEL_IGNORE_PENETRATION, true },       /* PVE Cancelar Ignorar Perfuracao */
    { 211, RUNTIME_ATTRIBUTE_IGNORE_ACCURACY, true },                 /* PVE Ignorar Acerto */
    { 213, RUNTIME_ATTRIBUTE_IGNORE_EVASION, false },                 /* PVE Ignorar Bloqueio */
    { 215, RUNTIME_ATTRIBUTE_IGNORE_RESIST_SKILL_AMP, false },        /* PVE Ignorar Resist Tecnica Amp */
    { 217, RUNTIME_ATTRIBUTE_IGNORE_DAMAGE_REDUCTION, false },        /* PVE Ignorar Reducao de Dano */
    { 181, RUNTIME_ATTRIBUTE_MAGIC_ATTACK, false },                   /* PVE Todos os Ataques (ja existia) */
    { 191, RUNTIME_ATTRIBUTE_DEFENSE_RATE, true },                    /* PVE Evasao (ja existia) */
};

int main(void) {
    for (Int32 Index = 0; Index < (Int32)(sizeof(kCases) / sizeof(kCases[0])); Index++) {
        const struct _PveCase* Case = &kCases[Index];
        struct _RTBattleAttributes Character;
        memset(&Character, 0, sizeof(Character));
        RTApplyForceEffect(Character.Values, Case->Code, 7);

        /* Fora do PvE (PvP/base) o atributo nao muda */
        assert(Character.Values[Case->Base] == 0);

        struct _RTBattleAttributes Attacker = RTBattlePveAttacker(&Character);
        struct _RTBattleAttributes Defender = RTBattlePveDefender(&Character);
        if (Case->Defender) {
            assert(Defender.Values[Case->Base] == 7);
            assert(Attacker.Values[Case->Base] == 0);
        } else {
            assert(Attacker.Values[Case->Base] == 7);
            assert(Defender.Values[Case->Base] == 0);
        }
    }

    /* 180 so ataque fisico; 181 (Todos os Ataques) fisico e magico */
    struct _RTBattleAttributes Character;
    memset(&Character, 0, sizeof(Character));
    RTApplyForceEffect(Character.Values, 180, 5);
    struct _RTBattleAttributes Attacker = RTBattlePveAttacker(&Character);
    assert(Attacker.Values[RUNTIME_ATTRIBUTE_ATTACK] == 5 && Attacker.Values[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] == 0);

    printf("[PASS] PVE forces 180-217 only apply against monsters, on the right side (attacker/defender)\n");
    return 0;
}
