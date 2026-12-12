#include "RuntimeLib/MercenaryFamiliarity.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    RTRuntimeDataContextRef data=RTRuntimeDataContextCreate();data->MercenaryDefinitionCount=2;
    struct _RTMercenaryInfo state={.Loaded=true,.Count=2};
    struct _RTMercenaryActiveInfo active={.Count=2};
    RTWorldRef world=calloc(1,sizeof(*world));
    for (unsigned i=0;i<2;i++) {
        RTDataMercenaryDefinitionRef def=&data->MercenaryDefinitionList[i];def->ID=7+i;def->FamiliarityGroup=0;
        def->MercenaryGradeCount=1;def->MercenaryGradeList[0].Grade=1;def->MercenaryGradeList[0].MercenaryLevelCount=1;def->MercenaryGradeList[0].MercenaryLevelList[0].Level=1;
        state.Slots[i]=(struct _RTMercenaryOwnedSlot){7+i,1,1};
        active.Slots[i]=(struct _RTMercenaryActiveSlot){.ID=7+i,.Grade=1,.Level=1,.World=world,.SummonedAt=1000,.ExpiresAt=61000};
    }
    data->MercenaryFamiliarityCount=1;RTDataMercenaryFamiliarityRef group=&data->MercenaryFamiliarityList[0];group->ID=0;
    group->MercenaryFamiliarityLevelCount=6;
    const Int32 requirements[]={3,6,12,24,42,0};
    for (Int32 i=0;i<6;i++) group->MercenaryFamiliarityLevelList[i]=(struct _RTDataMercenaryFamiliarityLevel){.Level=i,.ExpMax=requirements[i],.RewardID=i};
    struct _RTMercenaryChange change={0};Bool changed=false;
    assert(RTMercenaryPrepareFamiliarity(data,&state,&active,world,10999,&change,&changed) && !changed);
    assert(RTMercenaryPrepareFamiliarity(data,&state,&active,world,11000,&change,&changed) && changed);
    assert(change.State.Familiarity[0].Exp==1 && !state.Familiarity[0].Exp); /* overlapping summons count once per group */
    state=change.State;active=change.Active;
    assert(RTMercenaryPrepareFamiliarity(data,&state,&active,world,31000,&change,&changed) && changed);
    assert(change.State.Familiarity[0].Grade==1 && !change.State.Familiarity[0].Exp);
    state=change.State;active=change.Active;
    assert(RTMercenaryPrepareFamiliarity(data,&state,&active,world,31000,&change,&changed) && !changed);
    assert(RTMercenaryPrepareFamiliarity(data,&state,&active,world,121000,&change,&changed) && changed);
    assert(change.State.Familiarity[0].Exp==3); /* capped at the summon expiry, no offline farming */
    assert(!RTMercenaryPrepareFamiliarity(data,&state,&active,world,30000,&change,&changed));
    data->MercenaryFamiliarityRewardCount=1;RTDataMercenaryFamiliarityRewardRef reward=&data->MercenaryFamiliarityRewardList[0];
    reward->ID=1;reward->MercenaryFamiliarityForceCount=1;
    reward->MercenaryFamiliarityForceList[0]=(struct _RTDataMercenaryFamiliarityForce){.ForceID=6,.Value=10,.ValueType=1};
    Int32 values[RUNTIME_ATTRIBUTE_COUNT]={0};
    RTMercenaryApplyFamiliarityAttributes(data,&state,values);assert(values[RUNTIME_ATTRIBUTE_ATTACK_RATE]==10); /* remains without active summons */
    state.Familiarity[0].Grade=4;state.Familiarity[0].Exp=41;active.FamiliarityLastAt=1000;
    assert(RTMercenaryPrepareFamiliarity(data,&state,&active,world,21000,&change,&changed) && changed);
    assert(change.State.Familiarity[0].Grade==5 && !change.State.Familiarity[0].Exp);
    free(world);RTRuntimeDataContextDestroy(data);puts("mercenary familiarity time, overlap, expiry, grades and permanent rewards: OK");return 0;
}
