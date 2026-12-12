#include "ServerOptions.h"
#include "Diagnostic.h"

Void _DefaultDiagnosticHandler(
    Int32 Level,
    CString Message,
    Void* Context
) {
    switch (Level) {
        case LOG_LEVEL_INFO:     fprintf(stdout, "\033[92m[INFO] %s\033[0m\n", Message); return;
        case LOG_LEVEL_WARNING:  fprintf(stdout, "\033[33m[WARNING] %s\033[0m\n", Message); return;
        case LOG_LEVEL_ERROR:    fprintf(stderr, "\033[31m[ERROR] %s\033[0m\n", Message); return;
        case LOG_LEVEL_CONNECTION: fprintf(stdout, "[CONNECTION] %s\n", Message); return;
        default:                 fprintf(stdout, "\033[37m%s\033[0m\n", Message); return;
    }
}

static struct {
    DiagnosticHandler Handler;
    Void* Context;
    Char FormatBuffer[0xFFFF];
} kDiagnosticEngine = { &_DefaultDiagnosticHandler, NULL, 0 };

Void DiagnosticSetDefaultHandler(
    DiagnosticHandler Handler,
    Void* Context
) {
    if (Handler) {
        kDiagnosticEngine.Handler = Handler;
        kDiagnosticEngine.Context = NULL;
    } else {
        kDiagnosticEngine.Handler = &_DefaultDiagnosticHandler;
        kDiagnosticEngine.Context = Context;
    }
}

Void LogMessage(
    Int32 Level,
    CString Message
) {
    CString Mode = ServerOptionsGet()->LogMode;
    if (Mode && strcmp(Mode, "errors-connections") == 0 &&
        Level != LOG_LEVEL_ERROR && Level != LOG_LEVEL_CONNECTION) return;
    kDiagnosticEngine.Handler(Level, Message, kDiagnosticEngine.Context);
}

Void LogMessageFormat(
    Int32 Level,
    CString Format,
    ...
) {
    va_list ArgumentPointer;
    va_start(ArgumentPointer, Format);
    vsnprintf(kDiagnosticEngine.FormatBuffer, sizeof(kDiagnosticEngine.FormatBuffer), Format, ArgumentPointer);
    va_end(ArgumentPointer);

    LogMessage(Level, kDiagnosticEngine.FormatBuffer);
}

Void LogPacketSample(CString Service, UInt32 Command, Int32 ConnectionID,
    const UInt8* Data, UInt32 Length, UInt32 HeaderLength) {
    if (!ServerOptionsGet()->LogPacketSamples || Length <= HeaderLength) return;

    enum { SampleLimit = 24 };
    Char hex[SampleLimit * 2 + 1] = { 0 };
    UInt32 count = MIN(Length - HeaderLength, SampleLimit);
    for (UInt32 i = 0; i < count; i++) snprintf(hex + i * 2, 3, "%02x", Data[HeaderLength + i]);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "event=protocol.sample service=%s command=%u connection=%d length=%u sampled=%u sample=%s",
        Service, Command, ConnectionID, Length, count, hex);
}

Void LogPacketTrace(CString Service, CString Direction, UInt32 Command, Int32 ConnectionID,
    Int32 CharacterID, const UInt8* Data, UInt32 Length) {
    if (!Data) return;

    enum { TraceLimit = 8192 };
    static Char hex[TraceLimit * 2 + 1];
    UInt32 count = MIN(Length, TraceLimit);
    for (UInt32 i = 0; i < count; i++) snprintf(hex + i * 2, 3, "%02x", Data[i]);
    hex[count * 2] = 0;
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "event=protocol.trace service=%s dir=%s command=%u connection=%d character=%d length=%u traced=%u data=%s",
        Service, Direction, Command, ConnectionID, CharacterID, Length, count, hex);
}

Void FatalError(
    CString Message
) {
    kDiagnosticEngine.Handler(LOG_LEVEL_ERROR, Message, kDiagnosticEngine.Context);
    exit(EXIT_FAILURE);
}

Void FatalErrorFormat(
    CString Format,
    ...
) {
    va_list ArgumentPointer;
    va_start(ArgumentPointer, Format);
    vsnprintf(kDiagnosticEngine.FormatBuffer, sizeof(kDiagnosticEngine.FormatBuffer), Format, ArgumentPointer);
    va_end(ArgumentPointer);

    FatalError(kDiagnosticEngine.FormatBuffer);
}

ATTRIBUTE_NORETURN void __unreachable(const char *message, const char *file, size_t line) {
    FatalErrorFormat("%s at %s:%zu", message, file, line);
    abort();
}
