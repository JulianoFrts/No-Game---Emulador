#include <signal.h>
#include <CoreLib/Shutdown.h>

int main(int argc, char **argv) {
    assert(argc == 2);
    int sig = strcmp(argv[1], "sigint") == 0 ? SIGINT : SIGTERM;
    ShutdownInstallHandler();
    assert(!ShutdownRequested());
    assert(raise(sig) == 0);
    assert(ShutdownRequested());
    /* The handler stays installed: a second signal must not terminate the process */
    assert(raise(sig) == 0);
    assert(ShutdownRequested());
    return 0;
}
