#pragma once
#include "Base.h"

typedef struct {
#define OPTION_TEXT(Name, Section, Key, Default) char Name[1024];
#define OPTION_INT(Name, Section, Key, Default, Min, Max) Int64 Name;
#define OPTION_UINT(Name, Section, Key, Default, Min, Max) UInt64 Name;
#include "ServerOptionsDefinition.h"
#undef OPTION_TEXT
#undef OPTION_INT
#undef OPTION_UINT
} ServerOptions;

const ServerOptions* ServerOptionsGet(void);
/* Failed reads/validation retain the previous complete configuration. */
Bool ServerOptionsLoad(const char* FilePath);
