#include "CoreLib/Diagnostic.h"
#include "OptionsFixture.h"
#include <assert.h>
#include <stdlib.h>

static int counts[8];
static Void Capture(Int32 level, CString message, Void *context) {
    (void)message; (void)context;
    assert(level >= 0 && level < 8);
    counts[level]++;
}
int main(void) {
    DiagnosticSetDefaultHandler(Capture, NULL);
    LoadOptionsFixture("[Logging]\nMode=all\n");
    LogMessage(LOG_LEVEL_INFO,"info");
    LogMessage(LOG_LEVEL_WARNING,"warning");
    LogMessage(LOG_LEVEL_ERROR,"error");
    assert(counts[1]==1 && counts[2]==1 && counts[3]==1);
    LoadOptionsFixture("[Logging]\nMode=errors-connections\n");
    LogMessage(LOG_LEVEL_INFO,"packet dump");
    LogMessageFormat(LOG_LEVEL_WARNING,"warning %d",1);
    LogMessageFormat(LOG_LEVEL_ERROR,"error %d",1);
    LogMessageFormat(LOG_LEVEL_CONNECTION,"connection %d",1);
    assert(counts[1]==1 && counts[2]==1 && counts[3]==2 && counts[4]==1);
    LoadOptionsFixture("[Logging]\nMode=all\n");
    return 0;
}
