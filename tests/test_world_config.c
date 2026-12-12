#include "WorldSvr/Config.h"
#include <assert.h>
#include <unistd.h>
static char path[160];
static void write_config(const char* text) { FILE* f=fopen(path,"wb"); assert(f); fputs(text,f); assert(fclose(f)==0); }
int main(void) {
    snprintf(path,sizeof(path),"/tmp/cabal-world-config-%ld.ini",(long)getpid());
    struct _Config config={0};
    write_config("[WorldSvr]\nPort=38123\nWorldID=3\nWorldType=0x0400\n[Party]\nAbsenceTimeoutMs=900000\n");
    assert(LoadConfig(&config,path));
    assert(config.WorldSvr.WorldType==1024 && config.WorldSvr.Port==38123);
    write_config("[WorldSvr]\nPort=65536\n"); assert(!LoadConfig(&config,path));
    assert(config.WorldSvr.Port==38123);
    write_config("[WorldSvr]\nWorldID=-1\n"); assert(!LoadConfig(&config,path));
    write_config("[Environment]\nMaxLevel=200junk\n"); assert(!LoadConfig(&config,path));
    unlink(path); return 0;
}
