#include "EventLog.h"
#include <stdio.h>
#include <string.h>

static FILE* EventLogFile = NULL;
static Char EventLogDirectoryPath[1024] = "";

Bool RTEventLogOpen(const Char* Path) {
    RTEventLogClose();
    if (!Path || !Path[0]) return false;

    EventLogFile = fopen(Path, "ab");
    if (!EventLogFile) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Test bot event log could not be opened: %s", Path);
        return false;
    }

    snprintf(EventLogDirectoryPath, sizeof(EventLogDirectoryPath), "%s", Path);
    Char* Separator = strrchr(EventLogDirectoryPath, '/');
    if (Separator) *Separator = '\0';
    else snprintf(EventLogDirectoryPath, sizeof(EventLogDirectoryPath), ".");
    LogMessageFormat(LOG_LEVEL_INFO, "Test bot event log: %s", Path);
    return true;
}

Void RTEventLogClose(Void) {
    if (EventLogFile) fclose(EventLogFile);
    EventLogFile = NULL;
    EventLogDirectoryPath[0] = '\0';
}

Bool RTEventLogEnabled(Void) {
    return EventLogFile != NULL;
}

Void RTEventLogWrite(CString Type, Int32 DungeonID, Int32 WorldInstance, CString FieldsJson) {
    if (!EventLogFile) return;

    fprintf(EventLogFile, "{\"ts\":%llu,\"type\":\"%s\",\"dungeon\":%d,\"inst\":%d%s%s}\n",
        (unsigned long long)GetMonotonicMilliseconds(), Type, DungeonID, WorldInstance,
        (FieldsJson && FieldsJson[0]) ? "," : "", (FieldsJson && FieldsJson[0]) ? FieldsJson : "");
    fflush(EventLogFile);
}

CString RTEventLogDirectory(Void) {
    return EventLogDirectoryPath;
}
