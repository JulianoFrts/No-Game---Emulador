#include "RuntimeLib/MercenaryEffects.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef Context,Archive* Archive);

int main(void) {
    RTRuntimeDataContextRef data=RTRuntimeDataContextCreate();Archive archive;
    CString source="<assistant><main><assistant_id id=\"7\" card_item=\"33555575\" category=\"2\" order=\"1\" duration=\"600000\" req_lv=\"100\" attack_use=\"1\" move_speed=\"390\" ani_speed=\"34\" social_id=\"376\" Familiarity_Group=\"3\"/></main>"
        "<buff><assistant_buff id=\"37\" buff_group=\"13\" skill_type=\"1\" trigger_type=\"0\" trigger_value=\"0\">"
        "<skill_value order=\"0\" forcecode_id=\"8\" value=\"4,0.1\" limit_value=\"0\" duration_time=\"8000\" cool_time=\"2000\"/>"
        "</assistant_buff></buff></assistant>";
    ArchiveLoadEmpty(&archive);assert(ArchiveParseFromSource(&archive,source,(Int32)strlen(source),false));
    assert(RTRuntimeDataContextLoadArchive(data,&archive));ArchiveUnload(&archive);
    assert(data->MercenaryBuffCount==1);
    assert(data->AssistantBuffCount==0);
    RTDataMercenaryBuffRef buff=RTRuntimeDataMercenaryBuffGet(data,37);
    assert(buff && buff->MercenaryBuffForceCount==1 && fabsf(buff->MercenaryBuffForceList[0].Value[1]-0.1f)<0.00001f);
    Float32 pair[]={3.1f,0.1f};assert(RTMercenaryEffectValue(pair,10)==4); /* no float rounding loss */
    struct _RTMercenaryActiveInfo active={.Count=1};active.Slots[0].ID=7;active.Slots[0].Grade=1;active.Slots[0].Level=1;
    active.Slots[0].ExpiresAt=10000;
    active.Slots[0].Effects[0]=(struct _RTMercenaryActiveEffect){.BuffID=37,.ExpiresAt=9000};
    Int32 values[RUNTIME_ATTRIBUTE_COUNT]={0};
    RTMercenaryApplyAttributes(data,&active,values,1000);assert(values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]==4);
    memset(values,0,sizeof values);RTMercenaryApplyAttributes(data,&active,values,9000);assert(!values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]);
    active.Count=0;RTMercenaryApplyAttributes(data,&active,values,1000);assert(!values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]);
    /* Strict pair parsing: never silently accept partial, NaN or an extra value. */
    const CString invalid[]={"4,","nan,0.1","4,0.1,1","4,x"};
    for (unsigned i=0;i<4;i++) {
        Char xml[80];snprintf(xml,sizeof xml,"<pair value=\"%s\"/>",invalid[i]);ArchiveLoadEmpty(&archive);
        assert(ArchiveParseFromSource(&archive,xml,(Int32)strlen(xml),false));Float32 pairValue[2]={123,456};
        assert(!ParseAttributeFloat32Array(&archive,0,"value",pairValue,2,','));ArchiveUnload(&archive);
        assert(pairValue[0]==123 && pairValue[1]==456);
    }
    RTRuntimeRef rt=calloc(1,sizeof(*rt));rt->Context=data;rt->WorldCount=1;
    struct _RTCharacter owner={0};owner.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]=owner.Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]=100;
    owner.Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX]=100;owner.Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX]=100;
    owner.Attributes.Values[RUNTIME_ATTRIBUTE_AUTO_HEAL_MP]=7;owner.Attributes.Values[RUNTIME_ATTRIBUTE_AUTO_HEAL_SP]=50;
    RTCharacterUpdateRegeneration(rt,&owner,1000);
    assert(owner.Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]==9 && owner.Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]==50);
    RTCharacterUpdateRegeneration(rt,&owner,1100);assert(owner.Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]==50);
    RTCharacterUpdateRegeneration(rt,&owner,5000);assert(owner.Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]==100);
    free(rt);RTRuntimeDataContextDestroy(data);puts("mercenary buff pairs, scaling, expiry, removal and resource regeneration: OK");return 0;
}
