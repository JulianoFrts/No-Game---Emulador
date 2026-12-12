#include "CoreLib/CoreLib.h"
#include <assert.h>
Bool EncryptionDecryptFile(CString path, UInt8** destination, Int32* length) {
    const char xml[] = "<root value=\"123\" />";
    *length = sizeof(xml) - 1;
    *destination = malloc(sizeof(xml)); assert(*destination);
    memcpy(*destination, xml, sizeof(xml)); return true;
}
int main(void) {
    Archive archive; ArchiveLoadEmpty(&archive);
    UInt8* names = archive.NameTable.Memory;
    UInt8* values = archive.DataTable.Memory;
    UInt8* nodes = archive.Nodes.Memory;
    for (int i = 0; i < 10; i++) {
        assert(ArchiveLoadFromFileEncryptedNoAlloc(&archive, "fixture", false));
        assert(ArchiveNodeGetChildByPath(&archive, -1, "root") >= 0);
        assert(archive.NameTable.Memory == names && archive.DataTable.Memory == values && archive.Nodes.Memory == nodes);
        ArchiveClear(&archive, true);
    }
    ArchiveUnload(&archive);
    return 0;
}
