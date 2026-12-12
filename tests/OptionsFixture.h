#pragma once
#include <CoreLib/ServerOptions.h>
#include <assert.h>
#include <unistd.h>
static inline void LoadOptionsFixture(const char* Text) {
    char Path[160];
    snprintf(Path,sizeof(Path),"/tmp/cabal-options-fixture-%ld.ini",(long)getpid());
    FILE* F=fopen(Path,"wb"); assert(F); fputs(Text,F); assert(fclose(F)==0);
    assert(ServerOptionsLoad(Path)); assert(unlink(Path)==0);
}
