#include "WorldSvr/AuraMode.h"
#include "WorldSvr/BattleMode.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Modo Aura (skills 333..338, grupo astral, slot 70). Captura oficial 20261107-023431: ~91 s depois da ativacao um S2C 287
 * tipo 11 encerra a Aura. A barra (5000) sai na hora da ativacao (regra do usuario). skill.enc: cost sp="111" (por 2 s) e
 * intensity 4 (bit 0x08 do estilo estendido). Bonus = (a * nivel + b) / 10 do skill_value 333 (tooltip da Aura de Terra Nv.19:
 * Ataque +79, Ataque Magico +144, Defesa +252, Precisao +2000, Evasao +190, Dano/Taxa Critica +22%, Recuperar HP +2). */
static unsigned refreshes, notifies;
static Int32 lastType = -1;
/* Ligar/desligar mantem o HP atual (RTCharacterRefreshEquipmentAttributes), sem ganhar nem perder o bonus de HP de uma vez */
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef r, RTCharacterRef c) { (void)r; (void)c; refreshes++; }
Void __wrap_RTCharacterNotifyData(RTRuntimeRef r, RTCharacterRef c, Int32 t) { (void)r; (void)c; notifies++; lastType = t; }

static struct _RTCharacterSkillData Earth, Water;
static void Value(struct _RTCharacterSkillData* s, Int32 force, Int32 a, Int32 b, Int32 type) {
    struct _RTSkillValueData* v = &s->Values[s->ValueCount++];
    v->ForceID = force; v->Value[0] = a; v->Value[1] = b; v->ValueType = type;
}
static Int32 Effect(struct _RTBuff* buff, Int32 code) {
    for (Int32 i = 0; i < buff->EffectCount; i++) if (buff->Effects[i].Code == code) return buff->Effects[i].Value;
    return -1;
}
static Int32 SP(RTCharacterRef c) { return (Int32)c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]; }

int main(void) {
    Earth.SkillID = 333; Earth.SkillGroup = 31;
    Value(&Earth, 3, 24, 336, 1); Value(&Earth, 6, 1000, 1000, 1); Value(&Earth, 5, 120, 240, 1); Value(&Earth, 7, 100, 0, 1);
    Value(&Earth, 4, 60, 300, 1); Value(&Earth, 37, 0, 20, 1); Value(&Earth, 9, 12, 0, 2); Value(&Earth, 8, 12, 0, 2);
    Water.SkillID = 334; Water.SkillGroup = 31; Value(&Water, 5, 10, 0, 1);
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef c = calloc(1, sizeof(*c));
    c->Info.Style.BattleRank = 20;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX] = 35000;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 25761;

    assert(AuraModeIsAuraSkill(333) && AuraModeIsAuraSkill(338) && !AuraModeIsAuraSkill(332) && !AuraModeIsAuraSkill(339));
    assert(AURA_MODE_DURATION_MS == 90000);

    /* 2. Ativar desconta a barra na hora (regra do usuario) com o 287 de SP; buff de ~90 s com os bonus do tooltip */
    assert(AuraModeActivate(runtime, c, &Earth, 19, 1000) == AURA_MODE_OK);
    assert(SP(c) == 20761 && notifies == 1 && lastType == RUNTIME_CHARACTER_DATA_TYPE_SP);
    assert(c->Info.Resource.DiffSP == 20761 && (c->SyncMask & RUNTIME_CHARACTER_SYNC_INFO));
    struct _RTBuff* buff = RTBuffListFind(&c->BuffList, 333);
    assert(buff && buff->ExpireTimestamp == 1000 + AURA_MODE_DURATION_MS);
    assert(AuraModeActiveExpire(c) == 1000 + AURA_MODE_DURATION_MS);
    assert(Effect(buff, 3) == 79 && Effect(buff, 4) == 144 && Effect(buff, 5) == 252 && Effect(buff, 6) == 2000);
    assert(Effect(buff, 7) == 190 && Effect(buff, 8) == 22 && Effect(buff, 9) == 22 && Effect(buff, 37) == 2);
    assert(AuraModeActiveSkill(c) == 333 && refreshes == 1);

    /* 3. Fim natural (servidor ja removeu o buff vencido): nao cobra de novo, so manda o 287 tipo 11 que encerra a Aura no
       cliente (captura oficial 20261107-023431) */
    RTBuffListRemove(&c->BuffList, 333);
    AuraModeFinish(runtime, c);
    assert(SP(c) == 20761 && notifies == 2 && lastType == RUNTIME_CHARACTER_DATA_TYPE_SP_CONSUMED);

    /* 4. Outra Aura substitui a anterior: cobra so a nova */
    assert(AuraModeActivate(runtime, c, &Earth, 19, 200000) == AURA_MODE_OK);
    assert(AuraModeActivate(runtime, c, &Water, 10, 210000) == AURA_MODE_OK);
    assert(!RTBuffListHas(&c->BuffList, 333) && RTBuffListHas(&c->BuffList, 334));
    assert(SP(c) == 10761 && AuraModeActiveSkill(c) == 334 && notifies == 4);

    /* 5. Desligar (clique) remove o buff sem cobrar nem mandar 287: no cancelamento oficial (20261107-103531, 10:38:52) so vem
       o 175 e o 221; um 287 no meio congelava o personagem */
    assert(AuraModeDeactivate(runtime, c, 230000) == true && AuraModeActiveSkill(c) == 0);
    assert(SP(c) == 10761 && notifies == 4);
    assert(AuraModeDeactivate(runtime, c, 231000) == false && AuraModeActiveExpire(c) == 0);

    /* 6. Precisa de uma barra para ativar; recusa sem gastar nada */
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 4999;
    assert(AuraModeActivate(runtime, c, &Earth, 19, 300000) == AURA_MODE_NO_SP);
    assert(SP(c) == 4999 && AuraModeActiveSkill(c) == 0 && notifies == 4);

    /* 8. Skill que nao e Aura: recusa */
    struct _RTCharacterSkillData other = { 0 }; other.SkillID = 331;
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 30000;
    assert(AuraModeActivate(runtime, c, &other, 1, 500000) == AURA_MODE_NOT_AURA);

    /* 9. Aura e BM terminam juntos, dentro de 90 segundos desde o primeiro modo. */
    struct _RTCharacterSkillData bm = { 0 }; bm.SkillID = 342; bm.SkillGroup = 32; Value(&bm, 3, 30, 170, 1);
    c->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = 30000;
    assert(BattleModeActivate(runtime, c, &bm, 1, 600000) == BATTLE_MODE_OK);
    assert(AuraModeActivate(runtime, c, &Earth, 19, 610000) == AURA_MODE_OK);
    assert(RTBuffListFind(&c->BuffList, 342)->ExpireTimestamp == 690000);
    assert(AuraModeActiveExpire(c) == RTBuffListFind(&c->BuffList, 342)->ExpireTimestamp);

    printf("PASS aura mode\n");
    return 0;
}
