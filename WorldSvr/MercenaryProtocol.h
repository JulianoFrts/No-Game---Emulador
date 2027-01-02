#pragma once
#include "RuntimeLib/Mercenary.h"
#include "RuntimeLib/MercenaryBattle.h"
#include "RuntimeLib/MercenaryProgression.h"
#include <string.h>

static inline UInt16 MercenaryRead16(const UInt8* b) { return (UInt16)b[0]|(UInt16)b[1]<<8; }
static inline UInt32 MercenaryRead32(const UInt8* b) { return (UInt32)b[0]|(UInt32)b[1]<<8|(UInt32)b[2]<<16|(UInt32)b[3]<<24; }
static inline Void MercenaryWrite16(UInt8* b,UInt16 v) { b[0]=(UInt8)v;b[1]=(UInt8)(v>>8); }
static inline Void MercenaryWrite32(UInt8* b,UInt32 v) { for (unsigned i=0;i<4;i++) b[i]=(UInt8)(v>>(8*i)); }
static inline Void MercenaryEncodeOwned(UInt8* b,const struct _RTMercenaryOwnedSlot* s) {
    MercenaryWrite32(b,s->ID);b[4]=s->Grade;b[5]=s->Level;
}
static inline Void MercenaryDecodeOwned(const UInt8* b,struct _RTMercenaryOwnedSlot* s) {
    s->ID=MercenaryRead32(b);s->Grade=b[4];s->Level=b[5];
}
static inline int MercenaryRequestHeader(const UInt8* b,size_t length,UInt16 command,size_t required) {
    return b && length==required && MercenaryRead16(b)==0xb7e2 && MercenaryRead16(b+2)==length && MercenaryRead16(b+8)==command;
}
static inline int MercenaryParseRegister(const Void* data,size_t length,UInt16* slot) {
    const UInt8* b=data;if (!slot || !MercenaryRequestHeader(b,length,2142,12)) return 0;
    UInt16 index=MercenaryRead16(b+10);if (index>=RUNTIME_INVENTORY_TOTAL_SIZE) return 0;*slot=index;return 1;
}
static inline int MercenaryParseSummon(const Void* data,size_t length,UInt32* id,UInt16* slot) {
    const UInt8* b=data;if (!id || !slot || !MercenaryRequestHeader(b,length,2143,16)) return 0;
    UInt32 key=MercenaryRead32(b+10);UInt16 index=MercenaryRead16(b+14);
    if (!key || index>=RUNTIME_INVENTORY_TOTAL_SIZE) return 0;*id=key;*slot=index;return 1;
}
static inline int MercenaryParseDismiss(const Void* data,size_t length,UInt32* id) {
    const UInt8* b=data;if (!id || !MercenaryRequestHeader(b,length,2145,14)) return 0;
    UInt32 key=MercenaryRead32(b+10);if (!key) return 0;*id=key;return 1;
}
static inline int MercenaryParseProgress(const Void* data,size_t length,struct _RTMercenaryProgressRequest* result) {
    if (!data || !result || length<13) return 0;
    const UInt8* b=data;UInt16 command=MercenaryRead16(b+8);
    if (command<2750 || command>2752 || !MercenaryRequestHeader(b,length,command,length)) return 0;
    UInt32 prefix=command==2750 ? 15 : 13;if (length<prefix) return 0;
    UInt16 count=MercenaryRead16(b+prefix-2);
    if (!b[10] || !count || count>RUNTIME_INVENTORY_TOTAL_SIZE || length!=prefix+2u*count) return 0;
    struct _RTMercenaryProgressRequest request={.Command=command,.ID=b[10],.Count=count};
    if (command==2750) { request.Destination=MercenaryRead16(b+11);if (request.Destination>=RUNTIME_INVENTORY_TOTAL_SIZE) return 0; }
    for (UInt32 i=0;i<count;i++) {
        request.Slots[i]=MercenaryRead16(b+prefix+2*i);if (request.Slots[i]>=RUNTIME_INVENTORY_TOTAL_SIZE) return 0;
        for (UInt32 j=0;j<i;j++) if (request.Slots[j]==request.Slots[i]) return 0;
    }
    *result=request;return 1;
}
static inline Void MercenaryHeader(UInt8* b,UInt16 length,UInt16 command) {
    MercenaryWrite16(b,0xb7e2);MercenaryWrite16(b+2,length);MercenaryWrite16(b+4,command);
}
static inline size_t MercenaryBuildRegister(Void* data,size_t capacity,UInt32 result,UInt8 grade,UInt8 level) {
    if (!data || capacity<12) return 0;UInt8* b=data;MercenaryHeader(b,12,2142);MercenaryWrite32(b+6,result);b[10]=grade;b[11]=level;return 12;
}
static inline size_t MercenaryBuildResult(Void* data,size_t capacity,UInt16 command,UInt32 result) {
    if (!data || capacity<10 || (command!=2143 && command!=2145)) return 0;
    UInt8* b=data;MercenaryHeader(b,10,command);MercenaryWrite32(b+6,result);return 10;
}
static inline size_t MercenaryBuildProgressResult(Void* data,size_t capacity,UInt16 command,UInt16 result,const struct _RTItemSlot* item) {
    if (!data || command<2750 || command>2752 || capacity<(command==2750 ? 38u : 8u) || (!result && command==2750 && !item)) return 0;
    UInt8* b=data;UInt16 length=command==2750 ? 38 : 8;memset(b,0,length);MercenaryHeader(b,length,command);MercenaryWrite16(b+6,result);
    if (command==2750 && item && !result) {
        const UInt64 words[]={item->Item.Serial,item->Unknown1,item->ItemOptions};
        for (unsigned i=0;i<3;i++) for (unsigned j=0;j<8;j++) b[8+8*i+j]=(UInt8)(words[i]>>(8*j));
        MercenaryWrite16(b+32,item->SlotIndex);MercenaryWrite32(b+34,item->ItemDuration.Serial);
    }
    return length;
}
/* S2C 2149 com varios alvos (receptor 0x140898E28): {u32 personagem, u32 estado} a partir de +21; estado 1 inserido,
   2 renovado (nao repete a animacao), 3 trocado. Quem esta na lista poe o icone em si. */
static inline size_t MercenaryBuildBuffTargets(Void* data,size_t capacity,UInt32 owner,UInt32 id,UInt8 grade,UInt8 level,
    UInt32 buff,const UInt32* targets,const UInt32* states,UInt32 count) {
    if (!data || !owner || !id || !grade || !level || !buff || !targets || !states || !count || count>8 || capacity<21+8u*count) return 0;
    for (UInt32 i=0;i<count;i++) if (!targets[i] || states[i]<1 || states[i]>3) return 0;
    UInt8* b=data;UInt16 length=(UInt16)(21+8*count);MercenaryHeader(b,length,2149);MercenaryWrite32(b+6,owner);MercenaryWrite32(b+10,id);
    b[14]=grade;b[15]=level;MercenaryWrite32(b+16,buff);b[20]=(UInt8)count;
    for (UInt32 i=0;i<count;i++) { MercenaryWrite32(b+21+8*i,targets[i]);MercenaryWrite32(b+25+8*i,states[i]); }
    return length;
}
/* C2S 2777 (emissor 0x140899F1C, 16 B): {u32 mercenario, u16 slot livre}. S2C 40 B (receptor 0x140899644): u32 result @6 (0 ok),
   item igual ao 2750 deslocado 2 bytes: serial @10, Unknown1 @18, opcoes @26, slot @34, duracao @36 */
static inline int MercenaryParseUnbind(const Void* data,size_t length,UInt32* id,UInt16* slot) {
    const UInt8* b=data;if (!id || !slot || !MercenaryRequestHeader(b,length,2777,16)) return 0;
    UInt32 key=MercenaryRead32(b+10);UInt16 index=MercenaryRead16(b+14);
    if (!key || index>=RUNTIME_INVENTORY_TOTAL_SIZE) return 0;*id=key;*slot=index;return 1;
}
static inline size_t MercenaryBuildUnbindResult(Void* data,size_t capacity,UInt32 result,const struct _RTItemSlot* item) {
    if (!data || capacity<40 || (!result && !item)) return 0;
    UInt8* b=data;memset(b,0,40);MercenaryHeader(b,40,2777);MercenaryWrite32(b+6,result);
    if (!result) {
        const UInt64 words[]={item->Item.Serial,item->Unknown1,item->ItemOptions};
        for (unsigned i=0;i<3;i++) for (unsigned j=0;j<8;j++) b[10+8*i+j]=(UInt8)(words[i]>>(8*j));
        MercenaryWrite16(b+34,item->SlotIndex);MercenaryWrite32(b+36,item->ItemDuration.Serial);
    }
    return 40;
}
/* C2S 2778 (emissor 0x140899E94, 18 B): {u32 slot da carta, u32 slot do kit ou 0}. S2C 18 B (receptor 0x14089945C):
   u32 result @6 (0 ok), u64 serial novo da carta @10 */
static inline int MercenaryParseSeal(const Void* data,size_t length,UInt16* card,UInt16* kit) {
    const UInt8* b=data;if (!card || !kit || !MercenaryRequestHeader(b,length,2778,18)) return 0;
    UInt32 c=MercenaryRead32(b+10),k=MercenaryRead32(b+14);
    if (c>=RUNTIME_INVENTORY_TOTAL_SIZE || k>=RUNTIME_INVENTORY_TOTAL_SIZE) return 0;*card=(UInt16)c;*kit=(UInt16)k;return 1;
}
static inline size_t MercenaryBuildSealResult(Void* data,size_t capacity,UInt32 result,UInt64 serial) {
    if (!data || capacity<18) return 0;UInt8* b=data;memset(b,0,18);MercenaryHeader(b,18,2778);MercenaryWrite32(b+6,result);
    if (!result) for (unsigned j=0;j<8;j++) b[10+j]=(UInt8)(serial>>(8*j));
    return 18;
}
/* S2C 2148 (receptor 0x140898CC4): RUNTIME_MERCENARY_ACTIVE_BUFF_* */
static inline size_t MercenaryBuildActiveBuffResult(Void* data,size_t capacity,UInt32 result) {
    if (!data || capacity<10) return 0;UInt8* b=data;MercenaryHeader(b,10,2148);MercenaryWrite32(b+6,result);return 10;
}
/* S2C 2146 (receptor 0x140898C4C): so para o dono; tipo RUNTIME_MERCENARY_CANCEL_* (1 silencioso, 2 msg 1498, 3 1499, outro 1500).
   Captura oficial 20261120-203229: 14 bytes {u32 tipo, u32 mercenario}, um por mercenario (morte do dono = tipo 1 para os tres). */
static inline size_t MercenaryBuildCancelNotice(Void* data,size_t capacity,UInt32 type,UInt32 id) {
    if (!data || capacity<14 || !id || type<RUNTIME_MERCENARY_CANCEL_DEAD || type>RUNTIME_MERCENARY_CANCEL_OTHER) return 0;
    UInt8* b=data;MercenaryHeader(b,14,2146);MercenaryWrite32(b+6,type);MercenaryWrite32(b+10,id);return 14;
}
/* Registro de status do membro de grupo (S2C 2028, 163 bytes; captura oficial 20261120-203229): +55 ate 6 entradas
   {u32 mercenario, u8 grau, u8 nivel} e +139 ate 6 u32 com os segundos restantes, na posicao fixa de cada invocacao (EP7
   PartyMemberTotalData.assistantExpiredReminSec). Primeiro valor 599 para a duracao de 600000 ms. */
#define MERCENARY_PARTY_ENTRY_OFFSET 55
#define MERCENARY_PARTY_TIME_OFFSET  139
#define MERCENARY_PARTY_SLOTS        6
static inline Void MercenaryWritePartyStatus(UInt8* record,size_t capacity,const struct _RTMercenaryActiveInfo* active,Timestamp now) {
    if (!record || capacity<MERCENARY_PARTY_TIME_OFFSET+4*MERCENARY_PARTY_SLOTS) return;
    memset(record+MERCENARY_PARTY_ENTRY_OFFSET,0,6*MERCENARY_PARTY_SLOTS);
    memset(record+MERCENARY_PARTY_TIME_OFFSET,0,4*MERCENARY_PARTY_SLOTS);
    if (!active) return;
    for (Int32 i=0;i<active->Count && i<RUNTIME_MERCENARY_MAX_ACTIVE;i++) {
        const struct _RTMercenaryActiveSlot* slot=&active->Slots[i];
        if (!slot->ID || slot->PartySlot>=MERCENARY_PARTY_SLOTS) continue;
        UInt8* entry=record+MERCENARY_PARTY_ENTRY_OFFSET+6*slot->PartySlot;
        MercenaryWrite32(entry,slot->ID);entry[4]=slot->Grade;entry[5]=slot->Level;
        UInt32 seconds=slot->ExpiresAt>now ? (UInt32)((slot->ExpiresAt-now)/1000) : 0;
        MercenaryWrite32(record+MERCENARY_PARTY_TIME_OFFSET+4*slot->PartySlot,seconds);
    }
}
static inline size_t MercenaryBuildSpawn(Void* data,size_t capacity,UInt32 owner,const struct _RTMercenaryActiveSlot* active) {
    if (!data || !active || !owner || !active->ID || !active->Grade || !active->Level || capacity<20) return 0;
    UInt8* b=data;MercenaryHeader(b,20,2150);MercenaryWrite32(b+6,owner);MercenaryWrite32(b+10,active->ID);
    b[14]=active->Grade;b[15]=active->Level;MercenaryWrite16(b+16,active->X);MercenaryWrite16(b+18,active->Y);return 20;
}
static inline size_t MercenaryBuildRemove(Void* data,size_t capacity,UInt32 owner,UInt32 id) {
    if (!data || !owner || !id || capacity<14) return 0;UInt8* b=data;MercenaryHeader(b,14,2151);
    MercenaryWrite32(b+6,owner);MercenaryWrite32(b+10,id);return 14;
}

static inline size_t MercenaryBuildMove(Void* data,size_t capacity,UInt32 owner,UInt32 id,UInt16 x,UInt16 y,UInt16 endX,UInt16 endY) {
    if (!data || capacity<22 || !owner || !id) return 0;
    UInt8* b=data;MercenaryHeader(b,22,2152);MercenaryWrite32(b+6,owner);MercenaryWrite32(b+10,id);
    MercenaryWrite16(b+14,x);MercenaryWrite16(b+16,y);MercenaryWrite16(b+18,endX);MercenaryWrite16(b+20,endY);return 22;
}
static inline size_t MercenaryBuildStop(Void* data,size_t capacity,UInt32 owner,UInt32 id,UInt16 x,UInt16 y) {
    if (!data || capacity<18 || !owner || !id) return 0;
    UInt8* b=data;MercenaryHeader(b,18,2153);MercenaryWrite32(b+6,owner);MercenaryWrite32(b+10,id);
    MercenaryWrite16(b+14,x);MercenaryWrite16(b+16,y);return 18;
}
static inline size_t MercenaryBuildAttack(Void* data,size_t capacity,UInt32 owner,UInt32 id,UInt32 attackID,UInt8 attack,
    const struct _RTMercenaryTargetHit* hits,UInt32 count) {
    if (!data || !owner || !id || !attackID || attack>1 || !hits || !count || count>RUNTIME_MERCENARY_MAX_HIT_TARGETS || capacity<23+17u*count) return 0;
    for (UInt32 i=0;i<count;i++) if (!hits[i].Entity || hits[i].Type<1 || hits[i].Type>5) return 0;
    UInt8* b=data;UInt16 length=(UInt16)(23+17u*count);MercenaryHeader(b,length,2154);
    MercenaryWrite32(b+6,owner);MercenaryWrite32(b+10,id);MercenaryWrite32(b+14,attackID);b[18]=attack;MercenaryWrite32(b+19,count);
    for (UInt32 i=0;i<count;i++) {
        UInt8* t=b+23+17*i;MercenaryWrite32(t,hits[i].Entity);t[4]=hits[i].Type;MercenaryWrite32(t+5,hits[i].Damage);
        for (unsigned j=0;j<8;j++) t[9+j]=(UInt8)(hits[i].HP>>(8*j));
    }
    return length;
}
static inline size_t MercenaryBuildBuff(Void* data,size_t capacity,UInt32 owner,UInt32 id,UInt8 grade,UInt8 level,
    UInt32 buff,UInt32 target,UInt32 state) {
    if (!data || capacity<29 || !owner || !id || !grade || !level || !buff || !target || state<1 || state>3) return 0;
    UInt8* b=data;MercenaryHeader(b,29,2149);MercenaryWrite32(b+6,owner);MercenaryWrite32(b+10,id);
    b[14]=grade;b[15]=level;MercenaryWrite32(b+16,buff);b[20]=1;MercenaryWrite32(b+21,target);MercenaryWrite32(b+25,state);return 29;
}

/* EP42 0x14088D5A8: count u32 +871, six-byte owned records after quests,
 * familiarity fixed at +875 (16 x {u8 grade,u32 EXP}). Never move later blocks
 * without using the caller's cursor after all preceding variable records. */
static inline UInt32 MercenaryWriteInitialize(UInt8* frame,UInt32 length,UInt32 capacity,UInt32 cursor,
    const struct _RTMercenaryInfo* state) {
    if (!frame || !state || length<0x34c3 || length>65535 || capacity<length || cursor<0x34c3 || cursor>length ||
        MercenaryRead16(frame+2)!=length || MercenaryRead32(frame+871) || state->Count>RUNTIME_MERCENARY_MAX_OWNED ||
        6u*state->Count>capacity-length || 6u*state->Count>65535-length) return 0;
    for (UInt32 i=0;i<state->Count;i++) {
        const struct _RTMercenaryOwnedSlot* s=&state->Slots[i];
        if (!s->ID || !s->Grade || s->Grade>5 || !s->Level || s->Level>10) return 0;
        for (UInt32 j=0;j<i;j++) if (state->Slots[j].ID==s->ID) return 0;
    }
    for (unsigned i=0;i<RUNTIME_MERCENARY_FAMILIARITY_GROUPS;i++) if (state->Familiarity[i].Grade>5) return 0;
    memmove(frame+cursor+6*state->Count,frame+cursor,length-cursor);
    for (UInt32 i=0;i<state->Count;i++) MercenaryEncodeOwned(frame+cursor+6*i,&state->Slots[i]);
    MercenaryWrite32(frame+871,state->Count);
    for (unsigned i=0;i<RUNTIME_MERCENARY_FAMILIARITY_GROUPS;i++) {
        frame[875+5*i]=state->Familiarity[i].Grade;MercenaryWrite32(frame+876+5*i,state->Familiarity[i].Exp);
    }
    MercenaryWrite16(frame+2,(UInt16)(length+6*state->Count));return length+6*state->Count;
}
