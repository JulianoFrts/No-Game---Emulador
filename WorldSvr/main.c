#include "Context.h"
#include "Server.h"

#if defined(__linux__)
#include <execinfo.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

/* Writes the crash backtrace to stderr (docker logs) so SIGSEGVs can be resolved with addr2line. */
static void WorldSvrCrashHandler(int Signal) {
    static const char Header[] = "\n[CRASH] WorldSvr fatal signal, backtrace:\n";
    void* Frames[64];
    int Count = backtrace(Frames, 64);
    (void)!write(STDERR_FILENO, Header, sizeof(Header) - 1);
    backtrace_symbols_fd(Frames, Count, STDERR_FILENO);
    signal(Signal, SIG_DFL);
    raise(Signal);
}

static void WorldSvrInstallCrashHandler(void) {
    void* Warmup[1];
    backtrace(Warmup, 1); /* loads libgcc before any crash */
    /* Own stack so a stack overflow still reaches the handler. */
    static char AlternateStack[256 * 1024];
    stack_t Stack = { 0 };
    Stack.ss_sp = AlternateStack;
    Stack.ss_size = sizeof(AlternateStack);
    sigaltstack(&Stack, NULL);
    struct sigaction Action;
    memset(&Action, 0, sizeof(Action));
    Action.sa_handler = WorldSvrCrashHandler;
    Action.sa_flags = SA_ONSTACK;
    sigemptyset(&Action.sa_mask);
    int Signals[] = { SIGSEGV, SIGBUS, SIGFPE, SIGABRT, SIGILL };
    for (int Index = 0; Index < (int)(sizeof(Signals) / sizeof(Signals[0])); Index++) sigaction(Signals[Index], &Action, NULL);
}
#endif

Int32 main(Int32 argc, CString* argv) {
#if defined(__linux__)
    WorldSvrInstallCrashHandler();
#endif
    if (!EncryptionLoadLibrary()) {
        FatalError("Error loading library...\n");
    }

    Char Buffer[MAX_PATH] = { 0 };
    CString WorkingDirectory = PathGetCurrentDirectory(Buffer, MAX_PATH);
    CString ConfigFilePath = PathCombineNoAlloc(WorkingDirectory, "WorldSvr.ini");

    ServerContextRef Server = malloc(sizeof(struct _ServerContext));
    if (!Server) FatalError("Memory allocation failed!");

    Server->Config = &Server->Memory.ConfigMemory;
    Server->ClientSocket = &Server->Memory.ClientSocketMemory;
    Server->MasterSocket = &Server->Memory.MasterSocketMemory;
    Server->Runtime = NULL;
    Server->RuntimeData = &Server->Memory.RuntimeDataMemory;
    Server->RuntimeContext = &Server->Memory.RuntimeContextMemory;
    Server->Flags = 0;
    Server->Timestamp = GetTimestamp();
    Server->UserListBroadcastTimestamp = 0;
    Server->UserListUpdateTimestamp = 0;
    Server->PartyPublishTimestamp = 0;
    Server->SessionEvictions = NULL;
    Server->CharacterSaveCount = 0;
    Server->WorldListCount = 0;
    Server->WorldListServerID = 0;

    ServerRun(Server, ConfigFilePath);
    
    free(Server);
    return EXIT_SUCCESS;
}
