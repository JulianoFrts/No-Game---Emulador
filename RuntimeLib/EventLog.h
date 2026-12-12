#pragma once

#include "Base.h"

EXTERN_C_BEGIN

/* Structured dungeon event log for the test bot ([TestBot] EventLog in WorldSvr.ini).
   One JSON object per line; closed (the default) means every write is a no-op. */
Bool RTEventLogOpen(const Char* Path);

Void RTEventLogClose(Void);

Bool RTEventLogEnabled(Void);

/* FieldsJson: extra members without braces, e.g. "\"mob\":4,\"cells\":12", or NULL. */
Void RTEventLogWrite(CString Type, Int32 DungeonID, Int32 WorldInstance, CString FieldsJson);

/* Directory of the open log ("" when closed), used for side files such as tile dumps. */
CString RTEventLogDirectory(Void);

EXTERN_C_END
