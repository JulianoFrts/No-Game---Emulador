#include "WorldSvr/MobSpawn.h"
#include <assert.h>
#include <stdlib.h>
#include <stddef.h>

static UInt8 sent[1024];
static UInt32 sent_length;
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    sent_length=((PacketRef)packet)->Length;
    assert(sent_length<=sizeof(sent)); memcpy(sent,packet,sent_length);
}
Void SocketDisconnect(SocketRef socket,SocketConnectionRef connection) {
    (void)socket; (void)connection; abort();
}

static void TestMobPatternAttack(void) {
    UInt8 source[77] = {0};
    S2C_DATA_NFY_MOB_ATTACK_AOE* hit = (Void*)source;
    hit->Signature.Magic = 0xb7e2;
    hit->Signature.Length = sizeof(source);
    hit->Command = S2C_NFY_MOB_ATTACK_AOE;
    hit->Entity.Serial = 0x027f0002;
    hit->MobHP = 0x01020304;
    hit->TargetCount = 1;
    hit->Data[0].CharacterIndex = 0x010203ab;
    hit->Data[0].Result = 2;
    hit->Data[0].AppliedDamage = 206;
    hit->Data[0].TargetHP = 10581;
    const UInt8 expected[141] = {
        0xe2, 0xb7, 141, 0, 0xaa, 3,
        [6]=2, [8]=127, [9]=2, [10]=0x7f, [11]=4, [14]=15, [18]=225,
        [23]=4, [24]=3, [25]=2, [26]=1, [39]=1, [47]=1, [49]=1,
        [53]=0xab, [54]=3, [55]=2, [56]=1, [58]=2, [59]=206, [63]=0x55, [64]=0x29,
    };
    UInt8 encoded[sizeof(expected)];
    memset(encoded, 0xff, sizeof(encoded));
    assert(Ep42EncodeMobPatternAttack(hit, 1151, 15, 225, encoded, sizeof(encoded)) == sizeof(encoded));
    assert(memcmp(encoded, expected, sizeof(expected)) == 0);
    assert(hit->Signature.Length == 77 && hit->Command == S2C_NFY_MOB_ATTACK_AOE);
    assert(!Ep42EncodeMobPatternAttack(hit, 0, 15, 225, encoded, sizeof(encoded)));
    assert(!Ep42EncodeMobPatternAttack(hit, 1151, 15, 225, encoded, sizeof(encoded)-1));
    hit->TargetCount = 2;
    assert(!Ep42EncodeMobPatternAttack(hit, 1151, 15, 225, encoded, sizeof(encoded)));
}

int main(void) {
    assert(CombatDamageActuallyApplied(172932, 100000) == 100000);
    assert(CombatDamageActuallyApplied(172932, 200000) == 172932);
    assert(CombatDamageActuallyApplied(172932, 0) == 0);
    assert(CombatDamageActuallyApplied(0, 100000) == 0);
    assert(CombatMobKilledByAppliedDamage(100000, 100000));
    assert(!CombatMobKilledByAppliedDamage(100000, 99999));
    assert(!CombatMobKilledByAppliedDamage(0, 0));
    TestMobPatternAttack();
    UInt8 source[98+39*2]={0}, before[sizeof(source)], output[103+39*2];
    S2C_DATA_SKILL_TO_MOB *p=(void*)source;
    p->Signature.Magic=0xb7e2; p->Signature.Length=sizeof(source); p->Command=174;
    p->SkillIndex=2; p->CharacterHP=0x100000001ULL; p->CharacterMaxHP=0x200000002ULL;
    p->Unknown4=-1; p->Unknown5=7; p->Unknown6=123; p->TargetCount=2;
    p->Data[0].MobAppliedDamage=20; p->Data[0].MobHP=0x300000003ULL;
    p->Data[1].MobAppliedDamage=33; p->Data[1].MobHP=44;
    memcpy(before,source,sizeof(source));
    assert(Ep42TranslateSkillToMob(p,sizeof(source),output,sizeof(output))==sizeof(output));
    assert(((PacketRef)output)->Length==sizeof(output));
    assert(memcmp(output+4,source+4,56)==0);
    /* EP42 = legacy +4 from Unknown4 to Unknown6, one more byte before the count. */
    assert(output[102]==2 && output[88]==7 && output[101]==0);
    assert(memcmp(output+84,source+80,4)==0);
    assert(memcmp(output+89,&p->CharacterMaxHP,8)==0);
    assert(memcmp(output+97,&p->Unknown6,4)==0);
    assert(memcmp(output+84,source+80,17)==0);
    assert(memcmp(output+103,p->Data,78)==0);
    assert(memcmp(source,before,sizeof(source))==0);
    assert(!Ep42TranslateSkillToMob(p,sizeof(source)-1,output,sizeof(output)));
    assert(!Ep42TranslateSkillToMob(p,sizeof(source),output,sizeof(output)-1));
    struct _ServerContext server={0}; struct _ClientContext client={0};
    client.ClientVersion=681; ServerSendProfiledNotification(&server,&client,p);
    assert(sent_length==sizeof(output) && memcmp(sent,output,sizeof(output))==0);
    client.ClientVersion=275; ServerSendProfiledNotification(&server,&client,p);
    assert(sent_length==sizeof(source) && memcmp(sent,before,sizeof(source))==0);

    /* BM3: ids das sinergias soltas pelo Fatal em +72/+76/+80, lidos pelo receptor 0x140979A70 (sub_1404BB560 mostra a
     * mensagem azul e aplica os atributos). Oficial 20261107-103531, Fatal 488 as 10:39:12: 6, 6, 0. */
    p->Bm3Synergy[0]=6; p->Bm3Synergy[1]=6; p->Bm3SynergyThird=4;
    assert(Ep42TranslateSkillToMob(p,sizeof(source),output,sizeof(output))==sizeof(output));
    Int32 s68,s72,s76,s80; memcpy(&s68,output+68,4); memcpy(&s72,output+72,4); memcpy(&s76,output+76,4); memcpy(&s80,output+80,4);
    assert(s72==6 && s76==6 && s80==4 && s68==0);
    p->Bm3Synergy[0]=p->Bm3Synergy[1]=p->Bm3SynergyThird=0;

    /* OnSkillToMob appends a MISS record for a target it cannot find without counting it:
     * the EP42 response must carry every appended record instead of disconnecting. */
    UInt8 miss[98+39]={0}, missOutput[103+39];
    S2C_DATA_SKILL_TO_MOB *m=(void*)miss;
    m->Signature.Magic=0xb7e2; m->Signature.Length=sizeof(miss); m->Command=174;
    m->SkillIndex=1; m->TargetCount=0; m->Data[0].AttackType=4;
    assert(Ep42TranslateSkillToMob(m,sizeof(miss),missOutput,sizeof(missOutput))==sizeof(missOutput));
    assert(missOutput[102]==1 && missOutput[103+offsetof(S2C_DATA_SKILL_TO_MOB_TARGET,AttackType)]==4);
    /* More records counted than appended stays invalid. */
    m->TargetCount=2;
    assert(!Ep42TranslateSkillToMob(m,sizeof(miss),missOutput,sizeof(missOutput)));
    /* A length that is not a whole number of records stays invalid. */
    m->TargetCount=0; m->Signature.Length=sizeof(miss)-1;
    assert(!Ep42TranslateSkillToMob(m,sizeof(miss)-1,missOutput,sizeof(missOutput)));

    /* C2S174 captured from the EP42 client attacking a mob in world 3 (log 28/10/2026). */
    UInt8 request[45]={0xE2,0xB7,0x2D,0x00,0x00,0x00,0x00,0x00,0xAE,0x00,0xA8,0x01,0x20,0x00,0x00,
        0x00,0x00,0x7B,0x00,0x35,0x00,0xFF,0x01,0x00,0x00,0x00,0x01,0x7B,0x00,0x35,0x00,0x79,0x00,
        0x33,0x00,0x00,0x00,0x00,0x87,0x00,0x03,0x02,0x02,0x01,0x00};
    C2S_DATA_SKILL_TO_MOB *r=(void*)request;
    assert(r->TargetCount==1 && r->PositionTarget.X==121 && r->PositionTarget.Y==51);
    C2S_DATA_SKILL_TO_MOB_TARGET *t=Ep42SkillToMobTargets(r,681);
    assert(t && t->Entity.EntityIndex==135 && t->Entity.WorldIndex==3 && t->Entity.EntityType==2);
    /* The EP35 layout keeps the list right after PositionTarget. */
    assert(Ep42SkillToMobTargets(r,275)==r->Data);
    /* A request shorter than its target list is refused. */
    r->TargetCount=2;
    assert(!Ep42SkillToMobTargets(r,681));

    /* Astral weapon (group 31), offsets read by the EP42 receivers 0x14097b6e4 (S2C175)
     * and 0x140978504 (S2C221); the C2S175 from the client is 10 bytes after the slot. */
    assert(sizeof(C2S_DATA_SKILL_GROUP_ASTRAL)==10);
    assert(sizeof(S2C_DATA_SKILL_TO_CHARACTER)==8 && offsetof(S2C_DATA_SKILL_GROUP_ASTRAL,CurrentMP)==0);
    assert(sizeof(S2C_DATA_NFY_SKILL_TO_CHARACTER)==8 && sizeof(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON)==19);
    assert(sizeof(S2C_DATA_NFY_SKILL_GROUP_MOVEMENT)==12);
    assert(offsetof(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON,CharacterStyle)==4);
    assert(offsetof(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON,CharacterLiveStyle)==8);
    assert(offsetof(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON,CharacterExtendedStyle)==12);
    assert(offsetof(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON,IsActivation)==13);
    assert(offsetof(S2C_DATA_NFY_SKILL_GROUP_ASTRAL_WEAPON,Unknown2)==15);
    assert(RUNTIME_CHARACTER_EXTENDED_STYLE_ASTRAL_WEAPON==0x02);

    /* S2C220 captured from the official EP42 server (20261028-112517, world-220-0883db2637db):
     * caster HP 8891 at +18 after a zero byte at +17, as in the legacy layout. It goes unchanged. */
    UInt8 nfy[64]={0xE2,0xB7,0x40,0x00,0xDC,0x00,0x44,0x00,0x01,0x65,0xB7,0x66,0x03,0x4D,0x00,0x20,
        0x00,0x00,0xBB,0x22,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x22,0x00,0x01,0x02,
        0x02,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00,0x00,0x00,0xD0,
        0x07,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00};
    S2C_DATA_NFY_SKILL_TO_MOB *n=(void*)nfy;
    assert(sizeof(S2C_DATA_NFY_SKILL_TO_MOB)==30 && sizeof(S2C_DATA_NFY_SKILL_TO_MOB_TARGET)==34);
    assert(n->TargetCount==1 && n->CharacterHP==8891 && n->Data[0].AttackType==1);
    client.ClientVersion=681; ServerSendProfiledNotification(&server,&client,n);
    assert(sent_length==sizeof(nfy) && memcmp(sent,nfy,sizeof(nfy))==0);
    return 0;
}
