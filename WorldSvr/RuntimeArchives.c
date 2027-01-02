#include "Server.h"

Void ServerUnloadRuntimeArchives(RuntimeDataRef Data) {
    // These archives have been converted to owned runtime values. Character
    // templates are retained: CREATE_CHARACTER still consumes them in game.
    Archive* archives[] = { &Data->Main, &Data->Level, &Data->Quest, &Data->Rank, &Data->Skill,
        &Data->Dungeon1, &Data->Dungeon2, &Data->Dungeon3,
        &Data->ServerCharacterInit, &Data->Temporary };
    for (size_t i = 0; i < sizeof(archives) / sizeof(archives[0]); i++) {
        ArchiveUnload(archives[i]);
    }
}
