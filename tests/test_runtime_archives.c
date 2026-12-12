#include "WorldSvr/Server.h"
#include <assert.h>
int main(void) {
    RuntimeDataRef data = calloc(1, sizeof(*data)); assert(data);
    ArchiveLoadEmpty(&data->Main);
    ArchiveLoadEmpty(&data->Dungeon1);
    ArchiveLoadEmpty(&data->Temporary);
    data->CharacterTemplate[0].BattleStyleIndex = 7;
    ServerUnloadRuntimeArchives(data);
    assert(!data->Main.NameTable.Memory && !data->Dungeon1.Nodes.Memory && !data->Temporary.Attributes.Memory);
    assert(data->CharacterTemplate[0].BattleStyleIndex == 7);
    ServerUnloadRuntimeArchives(data); // Already-unloaded temporary files are safe.
    free(data); return 0;
}
