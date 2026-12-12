#pragma once
#include "RuntimeLib/StellarLink.h"
#include "RuntimeLib/Character.h"
#include "RuntimeLib/Runtime.h"

static RTRuntimeRef StellarTestRuntime(void) {
    RTRuntimeRef rt=calloc(1,sizeof(*rt));
    RTRuntimeDataContextRef d=RTRuntimeDataContextCreate();rt->Context=d;
    d->StellarGroupCount=1; d->StellarGroupList[0].ID=1;
    d->StellarGroupList[0].StellarLineCount=1;
    RTDataStellarLineRef line=&d->StellarGroupList[0].StellarLineList[0];line->ID=1;line->StellarGradeCount=1;
    line->StellarGradeList[0]=(struct _RTDataStellarGrade){1,201,33557332,4,0,4};
    d->StellarSetGroupCount=1;d->StellarSetGroupList[0].ID=1;d->StellarSetGroupList[0].StellarSetLineCount=1;
    RTDataStellarSetLineRef set=&d->StellarSetGroupList[0].StellarSetLineList[0];set->ID=1;set->StellarSetGradeCount=1;
    set->StellarSetGradeList[0]=(struct _RTDataStellarSetGrade){3,4,1,10,1,0,0,0};
    d->StellarRateRuleCount=1;d->StellarRateRuleList[0]=(struct _RTDataStellarRateRule){1,1,4,101,201};
    d->StellarGradePoolCount=1;d->StellarGradePoolList[0].ID=101;d->StellarGradePoolList[0].StellarGradeDrawCount=1;
    d->StellarGradePoolList[0].StellarGradeDrawList[0]=(struct _RTDataStellarGradeDraw){3,100};
    d->StellarOptionPoolCount=1;d->StellarOptionPoolList[0].ID=201;d->StellarOptionPoolList[0].StellarOptionDrawCount=1;
    d->StellarOptionPoolList[0].StellarOptionDrawList[0]=(struct _RTDataStellarOptionDraw){156,1,906,100};
    d->StellarValuePoolCount=1;d->StellarValuePoolList[0].ID=906;d->StellarValuePoolList[0].StellarValueDrawCount=1;
    d->StellarValuePoolList[0].StellarValueDrawList[0]=(struct _RTDataStellarValueDraw){3,1,100};
    return rt;
}
