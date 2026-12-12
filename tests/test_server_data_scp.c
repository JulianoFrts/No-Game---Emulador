#include "CoreLib/ServerDataArchive.h"
#include <unistd.h>

static void WriteXml(CString Path, CString Source) {
    FILE* File = fopen(Path, "wb");
    assert(File && fputs(Source, File) >= 0 && fclose(File) == 0);
}

static void WriteScp(CString Path, CString Source, CString Body) {
    Char SourceDigest[SERVER_DATA_DIGEST_LENGTH + 1];
    Char BodyDigest[SERVER_DATA_DIGEST_LENGTH + 1];
    assert(ServerDataDigest(Source, strlen(Source), SourceDigest));
    assert(ServerDataDigest(Body, strlen(Body), BodyDigest));
    FILE* File = fopen(Path, "wb");
    assert(File && fprintf(File, SERVER_DATA_SCP_HEADER "%s\t%s\n%s", SourceDigest, BodyDigest, Body) > 0);
    assert(fclose(File) == 0);
}

static void ExpectFormat(CString Path, CString Child) {
    Archive Data;
    assert(ServerDataLoadArchive(&Data, Path, false));
    assert(ArchiveNodeGetChildByPath(&Data, -1, Child) >= 0);
    ArchiveUnload(&Data);
}

int main(void) {
    Char Temp[] = "/tmp/cabal-server-data.XXXXXX";
    assert(mkdtemp(Temp));
    Char Xml[128], Scp[128];
    snprintf(Xml, sizeof(Xml), "%s/data.xml", Temp);
    snprintf(Scp, sizeof(Scp), "%s/data.scp", Temp);
    CString Source = "<root><xml/></root>";
    CString Body = "[root]\tparent\n0\t-1\n[scp]\tparent\tempty\tattr.path\n1\t0\t\tD:\\\\Data\n[leaf]\tparent\n2\t1\n";
    WriteXml(Xml, Source);
    ExpectFormat(Xml, "root.xml");
    WriteScp(Scp, Source, Body);
    ExpectFormat(Xml, "root.scp.leaf");

    Archive Data;
    assert(ServerDataLoadArchive(&Data, Xml, false));
    Int32 Node = ArchiveNodeGetChildByPath(&Data, -1, "root.scp");
    assert(ArchiveAttributeGetData(&Data, ArchiveNodeGetAttributeByName(&Data, Node, "empty"))->Length == 1);
    ArchiveString* Path = ArchiveAttributeGetData(&Data, ArchiveNodeGetAttributeByName(&Data, Node, "attr.path"));
    assert(Path->Length == sizeof("D:\\Data") && strcmp(Path->Data, "D:\\Data") == 0);
    ArchiveUnload(&Data);

    FILE* Tail = fopen(Scp, "ab");
    assert(Tail && fputs("corrupt", Tail) >= 0 && fclose(Tail) == 0);
    ExpectFormat(Xml, "root.xml");
    WriteScp(Scp, Source, "[root]\tparent\n0\t-1\n[bad]\tparent\n1\t9\n");
    ExpectFormat(Xml, "root.xml");
    WriteScp(Scp, Source, Body);
    WriteXml(Xml, "<root><updated/></root>");
    ExpectFormat(Xml, "root.updated");
    assert(unlink(Xml) == 0);
    assert(ServerDataArchiveExists(Xml));
    ExpectFormat(Xml, "root.scp.leaf");
    WriteScp(Scp, Source, "[root]\tparent\n0\t-1\n[bad]\tparent\n1\t9\n");
    assert(!ServerDataLoadArchive(&Data, Xml, true));
    assert(unlink(Scp) == 0 && !ServerDataArchiveExists(Xml) && rmdir(Temp) == 0);
    return 0;
}
