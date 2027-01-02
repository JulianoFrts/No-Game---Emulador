#pragma once

#include "Base.h"
#include "Definitions.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

struct _RTRuntimeDataContext {
#define RUNTIME_DATA_TYPE_BEGIN(__NAME__, __QUERY__, __COUNT__) \
	Int32 CONCAT(__NAME__, Count);									\
	struct CONCAT(_RTData, __NAME__) CONCAT(__NAME__, List)[__COUNT__];

#include "Macro.h"
};
typedef struct _RTRuntimeDataContext* RTRuntimeDataContextRef;

#pragma pack(pop)

RTRuntimeDataContextRef RTRuntimeDataContextCreate();
Bool RTRuntimeDataParseLimitUpgrade(Archive* Archive, CString Source, Int32 Length);
Bool RTRuntimeDataParseStellarForce(Archive* Archive, CString Source, Int32 Length);

Void RTRuntimeDataContextDestroy(
	RTRuntimeDataContextRef Context
);

Bool RTRuntimeDataContextLoad(
	RTRuntimeDataContextRef Context,
	CString Directory
);

#define RUNTIME_DATA_TYPE_INDEX(__NAME__, __TYPE__, __FIELD__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	RTRuntimeDataContextRef Context, \
	__TYPE__ __FIELD__ \
);

#define RUNTIME_DATA_TYPE_INDEX_PAIR(__NAME__, __TYPE_1__, __FIELD_1__, __TYPE_2__, __FIELD_2__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	RTRuntimeDataContextRef Context, \
	__TYPE_1__ __FIELD_1__, \
	__TYPE_2__ __FIELD_2__ \
);

#define RUNTIME_DATA_TYPE_INDEX_RANGE(__NAME__, __TYPE__, __MIN__, __MAX__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	RTRuntimeDataContextRef Context, \
	__TYPE__ Value \
);

#define RUNTIME_DATA_TYPE_INDEX_CHILD(__PARENT__, __NAME__, __TYPE__, __FIELD__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	CONCAT3(RTData, __PARENT__, Ref) Parent, \
	__TYPE__ __FIELD__ \
);

#define RUNTIME_DATA_TYPE_INDEX_CHILD_PAIR(__PARENT__, __NAME__, __TYPE_1__, __FIELD_1__, __TYPE_2__, __FIELD_2__) \
CONCAT3(RTData, __NAME__, Ref) CONCAT3(RTRuntimeData, __NAME__, Get)( \
	CONCAT3(RTData, __PARENT__, Ref) Parent, \
	__TYPE_1__ __FIELD_1__, \
	__TYPE_2__ __FIELD_2__ \
);

#include "Macro.h"

Int32 RTRuntimeDataCharacterRankUpConditionGet(
	RTRuntimeDataContextRef Context,
	Int32 Rank,
	Int32 BattleStyleIndex
);

EXTERN_C_END
