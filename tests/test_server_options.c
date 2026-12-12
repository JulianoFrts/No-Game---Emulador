#include "CoreLib/ServerOptions.h"
#include "CoreLib/Diagnostic.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char path[160];
static char packet_log[192];
static void capture_packet_log(Int32 level, CString message, Void* context) {
    (void)level;
    (void)context;
    snprintf(packet_log, sizeof(packet_log), "%s", message);
}
static void write_config(const char* text) {
    FILE* f=fopen(path,"wb"); assert(f); fputs(text,f); assert(fclose(f)==0);
}
int main(void) {
    snprintf(path,sizeof(path),"/tmp/cabal-options-%ld.ini",(long)getpid());
    assert(ServerOptionsGet()->PartyAbsenceTimeoutMs==900000);
    assert(ServerOptionsGet()->DropOwnershipTimeoutMs==60000);
    assert(ServerOptionsGet()->AuthPacketTrace==0);
    assert(ServerOptionsGet()->DungeonTestGrantAccountIDs[0]=='\0');
    UInt8 packet[44] = {0};
    packet[10] = 0x53;
    packet[33] = 0x7a;
    packet[34] = 0xff;
    DiagnosticSetDefaultHandler(capture_packet_log, NULL);
    LogPacketSample("chat", 410, 1, packet, sizeof(packet), 10);
    assert(!packet_log[0]);
    write_config("[AuthSvr]\nPacketTrace=1\n[DungeonTesting]\nGrantTicketAccountIDs=4,5\n[Logging]\nMode=errors-connections\nPacketSamples=1\n");
    assert(ServerOptionsLoad(path));
    assert(ServerOptionsGet()->AuthPacketTrace==1);
    assert(strcmp(ServerOptionsGet()->DungeonTestGrantAccountIDs,"4,5")==0);
    LogPacketSample("chat", 410, 1, packet, sizeof(packet), 10);
    assert(strstr(packet_log, "sampled=24 sample=53"));
    assert(strcmp(packet_log + strlen(packet_log) - 2, "7a") == 0);
    assert(ServerOptionsGet()->ChatPacketTrace==0);
    write_config("[ChatSvr]\nPort=38170\nPacketTrace=1\n");
    assert(ServerOptionsLoad(path));
    assert(ServerOptionsGet()->ChatPacketTrace==1);
    UInt8 traced[6] = { 0xe2, 0xb7, 0x06, 0x00, 0xa1, 0x01 };
    LogPacketTrace("chat", "s2c", 417, 3, 1, traced, sizeof(traced));
    assert(strstr(packet_log, "dir=s2c command=417 connection=3 character=1 length=6 traced=6 data=e2b70600a101"));
    DiagnosticSetDefaultHandler(NULL, NULL);
    write_config("[Party]\nAbsenceTimeoutMs=120000\n[Database]\nHost=localhost\nPort=5544\nPassword=\"a;b#c=1\"\n[Features]\nCharacterSpawn=1\n[Logging]\nMode=errors-connections\n[Bot]\nRoute=1,2;3,4\n[Economy]\nMaxAlz=99999999999\n[UnknownExistingSection]\nUnused=42\n");
    assert(ServerOptionsLoad(path));
    assert(ServerOptionsGet()->AuthPacketTrace==0);
    assert(ServerOptionsGet()->DungeonTestGrantAccountIDs[0]=='\0');
    assert(ServerOptionsGet()->PartyAbsenceTimeoutMs==120000);
    assert(ServerOptionsGet()->DatabasePort==5544);
    assert(strcmp(ServerOptionsGet()->DatabasePassword,"a;b#c=1")==0);
    assert(strcmp(ServerOptionsGet()->BotRoute,"1,2;3,4")==0);
    assert(ServerOptionsGet()->CharacterSpawn==1);
    write_config("[Party]\nAbsenceTimeoutMs=-1\n");
    assert(!ServerOptionsLoad(path));
    assert(ServerOptionsGet()->PartyAbsenceTimeoutMs==120000); // failed load is atomic
    write_config("[Features]\nCharacterSpawn=maybe\n"); assert(!ServerOptionsLoad(path));
    write_config("[Inventory]\nPages=999\n"); assert(!ServerOptionsLoad(path));
    write_config("[Database]\nPort=65536\n"); assert(!ServerOptionsLoad(path));
    write_config("[Economy]\nMaxAlz=18446744073709551616\n"); assert(!ServerOptionsLoad(path));
    write_config("[Party]\nAbsenceTimeoutMs=900000junk\n"); assert(!ServerOptionsLoad(path));
    write_config("[Party]\nAbsenceTimeoutMs=1\nAbsenceTimeoutMs=2\n"); assert(!ServerOptionsLoad(path));
    write_config("[Logging]\nMode=typo\n"); assert(!ServerOptionsLoad(path));
    write_config("[Features]\nCharacterSpawn=0\n"); assert(ServerOptionsLoad(path));
    assert(ServerOptionsGet()->CharacterSpawn==0);
    assert(ServerOptionsGet()->PartyAbsenceTimeoutMs==900000); // no stale previous keys
    unlink(path); assert(!ServerOptionsLoad(path));
    assert(ServerOptionsGet()->CharacterSpawn==0);
    return 0;
}
