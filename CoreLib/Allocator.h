#pragma once

#include "Base.h"

EXTERN_C_BEGIN

typedef enum {
    AllocatorModeAllocate,
    AllocatorModeReallocate,
    AllocatorModeDeallocate,
    AllocatorModeDestroy,
} AllocatorMode;

typedef void *(*AllocatorCallback)(
    AllocatorMode Mode, 
    Int32 Capacity, 
    Void* Memory, 
    Void* Context
);

typedef struct _Allocator *AllocatorRef;

AllocatorRef AllocatorGetDefault();
AllocatorRef AllocatorGetSystemDefault();
AllocatorRef AllocatorGetMalloc();
AllocatorRef AllocatorGetNull();

Void AllocatorSetCurrentDefault(
    AllocatorRef Allocator
);

AllocatorRef AllocatorGetCurrentDefault();

AllocatorRef AllocatorCreate(
    AllocatorRef Allocator, 
    AllocatorCallback Callback, 
    Void* Context
);

Void AllocatorDestroy(
    AllocatorRef Allocator
);

Void* AllocatorAllocate(
    AllocatorRef Allocator, 
    Int32 Capacity
);

Void* AllocatorReallocate(
    AllocatorRef Allocator, 
    Void* Memory,
    Int32 Capacity
);

Void* AllocatorDeallocate(
    AllocatorRef Allocator, 
    Void* Memory
);

EXTERN_C_END