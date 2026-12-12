#include "WorldSvr/ServerDataLoader.c"
#include <sys/stat.h>
#include <unistd.h>

static int TestWorld30MclMaskOnlyAppliesToWorld30(void) {
    char Dir[] = "/tmp/cabal-world30-mask-XXXXXX";
    if (!mkdtemp(Dir)) return 1;

    char MapDir[MAX_PATH];
    snprintf(MapDir, sizeof(MapDir), "%s/Map", Dir);
    if (mkdir(MapDir, 0755) != 0) return 1;

    char FilePath[MAX_PATH];
    snprintf(FilePath, sizeof(FilePath), "%s/world_30.mcl", MapDir);
    size_t HeaderSize = 132 + 4 + 4 + 12 + (size_t)257 * 257 * sizeof(UInt32);
    size_t AttrSize = (size_t)256 * 256 * sizeof(UInt32);
    size_t TotalSize = HeaderSize + AttrSize;
    UInt8* Buffer = calloc(1, TotalSize);
    if (!Buffer) return 1;
    UInt32 Magic = 1005;
    memcpy(Buffer, &Magic, sizeof(Magic));

    FILE* File = fopen(FilePath, "wb");
    if (!File) { free(Buffer); return 1; }
    size_t Written = fwrite(Buffer, 1, TotalSize, File);
    fclose(File);
    free(Buffer);
    if (Written != TotalSize) return 1;

    struct _RTWorld World30 = { 0 };
    World30.WorldIndex = 30;
    World30.Tiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    World30.TownTiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));

    struct _RTWorld World69 = { 0 };
    World69.WorldIndex = 69;
    World69.Tiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));
    World69.TownTiles = calloc((size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE, sizeof(UInt32));

    Bool Ok30 = ServerLoadWorldMapTiles(&World30, Dir, "world_30.mcl");
    Bool Ok69 = ServerLoadWorldMapTiles(&World69, Dir, "world_30.mcl");
    int Failed = (!Ok30 || !Ok69 ||
        (World30.Tiles[202 + 236 * RUNTIME_WORLD_SIZE] & RUNTIME_WORLD_TILE_WALL) == 0 ||
        (World30.Tiles[140 + 240 * RUNTIME_WORLD_SIZE] & RUNTIME_WORLD_TILE_WALL) != 0 ||
        (World69.Tiles[202 + 236 * RUNTIME_WORLD_SIZE] & RUNTIME_WORLD_TILE_WALL) != 0);

    free(World30.Tiles);
    free(World30.TownTiles);
    free(World69.Tiles);
    free(World69.TownTiles);
    unlink(FilePath);
    rmdir(MapDir);
    rmdir(Dir);
    if (Failed) {
        fprintf(stderr, "world_30.mcl mask leaked outside World 30\n");
        return 1;
    }
    return 0;
}

int main(void) {
    char directory[] = "/tmp/cabal-map-layout-XXXXXX";
    if (!mkdtemp(directory)) return 1;

    char mapDirectory[256], path[256];
    snprintf(mapDirectory, sizeof(mapDirectory), "%s/Map", directory);
    snprintf(path, sizeof(path), "%s/Map/world_08.mcl", directory);
    if (mkdir(mapDirectory, 0700) != 0) return 1;

    enum { tileOffset = 136 + 4 + 4 + 12 + 257 * 257 * sizeof(UInt32) };
    static UInt8 fixture[tileOffset + 256 * 256 * sizeof(UInt32)];
    UInt32 version = 1007;
    UInt32 wall = RUNTIME_WORLD_TILE_WALL;
    memcpy(fixture, &version, sizeof(version));
    memcpy(fixture + tileOffset + (67 + 45 * 256) * sizeof(wall), &wall, sizeof(wall));

    FILE* file = fopen(path, "wb");
    if (!file) return 1;
    if (fwrite(fixture, 1, sizeof(fixture), file) != sizeof(fixture) || fclose(file) != 0) return 1;

    static struct _RTWorld world;
    static UInt32 tiles[256 * 256], townTiles[256 * 256];
    world.WorldIndex = 8;
    world.Tiles = tiles;
    world.TownTiles = townTiles;
    Bool loaded = ServerLoadWorldMapTiles(&world, directory, "world_08.mcl");
    unlink(path);
    rmdir(mapDirectory);
    rmdir(directory);

    if (!loaded || tiles[45 + 67 * 256] != wall || tiles[67 + 45 * 256] != 0 ||
        townTiles[45 + 67 * 256] != wall) {
        fprintf(stderr, "MCL wall at (45,67) was not loaded in runtime coordinates\n");
        return 1;
    }
    return TestWorld30MclMaskOnlyAppliesToWorld30();
}
