#include "CoreLib/ServerOptions.h"
#include <assert.h>
int main(int argc, char** argv) {
    assert(argc>1);
    for(int i=1;i<argc;i++) assert(ServerOptionsLoad(argv[i]));
    return 0;
}
