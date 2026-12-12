#include "CoreLib/ServerDataArchive.h"
#include "CoreLib/FileIO.h"

static Bool SameString(ArchiveString* Left, ArchiveString* Right) {
    return Left->Length == Right->Length && memcmp(Left->Data, Right->Data, Left->Length) == 0;
}

static Bool SameSection(Archive* Data, Int32 Previous, Int32 Index) {
    if (Previous < 0 || !SameString(ArchiveNodeGetName(Data, Previous), ArchiveNodeGetName(Data, Index))) return false;
    ArchiveNode* Left = (ArchiveNode*)ArrayGetElementAtIndex(&Data->Nodes, Previous);
    ArchiveNode* Right = (ArchiveNode*)ArrayGetElementAtIndex(&Data->Nodes, Index);
    if (Left->AttributeIndices.Count != Right->AttributeIndices.Count) return false;
    for (Int32 Column = 0; Column < Left->AttributeIndices.Count; Column++) {
        Int32 A = *(Int32*)ArrayGetElementAtIndex(&Left->AttributeIndices, Column);
        Int32 B = *(Int32*)ArrayGetElementAtIndex(&Right->AttributeIndices, Column);
        if (!SameString(ArchiveAttributeGetName(Data, A), ArchiveAttributeGetName(Data, B))) return false;
    }
    return true;
}

static Void WriteEscaped(FILE* Output, ArchiveString* Text) {
    for (Int32 Index = 0; Index < Text->Length - 1; Index++) {
        switch (Text->Data[Index]) {
        case '\\': fputs("\\\\", Output); break;
        case '\t': fputs("\\t", Output); break;
        case '\r': fputs("\\r", Output); break;
        case '\n': fputs("\\n", Output); break;
        default: fputc((unsigned char)Text->Data[Index], Output); break;
        }
    }
}

static Bool WriteScp(CString Path, Archive* Data, CString SourceDigest) {
    FILE* Output = fopen(Path, "w+b");
    if (!Output) return false;
    fprintf(Output, SERVER_DATA_SCP_HEADER "%s\t%064d\n", SourceDigest, 0);
    long BodyStart = ftell(Output);
    Int32 Previous = -1;
    for (Int32 Index = 0; Index < Data->Nodes.Count; Index++) {
        ArchiveNode* Node = (ArchiveNode*)ArrayGetElementAtIndex(&Data->Nodes, Index);
        if (!SameSection(Data, Previous, Index)) {
            ArchiveString* Name = ArchiveNodeGetName(Data, Index);
            fprintf(Output, "[%.*s]\tparent", Name->Length, Name->Data);
            for (Int32 Column = 0; Column < Node->AttributeIndices.Count; Column++) {
                Int32 Attribute = *(Int32*)ArrayGetElementAtIndex(&Node->AttributeIndices, Column);
                ArchiveString* Key = ArchiveAttributeGetName(Data, Attribute);
                fprintf(Output, "\t%.*s", Key->Length, Key->Data);
            }
            fputc('\n', Output);
        }
        fprintf(Output, "%d\t%d", Index, Node->ParentIndex);
        for (Int32 Column = 0; Column < Node->AttributeIndices.Count; Column++) {
            Int32 Attribute = *(Int32*)ArrayGetElementAtIndex(&Node->AttributeIndices, Column);
            fputc('\t', Output);
            WriteEscaped(Output, ArchiveAttributeGetData(Data, Attribute));
        }
        fputc('\n', Output);
        Previous = Index;
    }

    long End = ftell(Output);
    Bool Success = !ferror(Output) && BodyStart >= 0 && End > BodyStart && fseek(Output, BodyStart, SEEK_SET) == 0;
    if (Success) {
        size_t Length = (size_t)(End - BodyStart);
        UInt8* Body = malloc(Length);
        Char Digest[SERVER_DATA_DIGEST_LENGTH + 1];
        Success = Body && fread(Body, 1, Length, Output) == Length &&
            ServerDataDigest(Body, Length, Digest) &&
            fseek(Output, BodyStart - SERVER_DATA_DIGEST_LENGTH - 1, SEEK_SET) == 0 &&
            fwrite(Digest, 1, SERVER_DATA_DIGEST_LENGTH, Output) == SERVER_DATA_DIGEST_LENGTH;
        free(Body);
    }
    return fclose(Output) == 0 && Success;
}

static Bool SameArchive(Archive* Xml, Archive* Scp) {
    if (Xml->Nodes.Count != Scp->Nodes.Count || Xml->Attributes.Count != Scp->Attributes.Count) return false;
    for (Int32 Index = 0; Index < Xml->Nodes.Count; Index++) {
        ArchiveNode* A = (ArchiveNode*)ArrayGetElementAtIndex(&Xml->Nodes, Index);
        ArchiveNode* B = (ArchiveNode*)ArrayGetElementAtIndex(&Scp->Nodes, Index);
        if (A->ParentIndex != B->ParentIndex || A->AttributeIndices.Count != B->AttributeIndices.Count ||
            !SameString(ArchiveNodeGetName(Xml, Index), ArchiveNodeGetName(Scp, Index))) return false;
        for (Int32 Column = 0; Column < A->AttributeIndices.Count; Column++) {
            Int32 Left = *(Int32*)ArrayGetElementAtIndex(&A->AttributeIndices, Column);
            Int32 Right = *(Int32*)ArrayGetElementAtIndex(&B->AttributeIndices, Column);
            if (!SameString(ArchiveAttributeGetName(Xml, Left), ArchiveAttributeGetName(Scp, Right)) ||
                !SameString(ArchiveAttributeGetData(Xml, Left), ArchiveAttributeGetData(Scp, Right))) return false;
        }
    }
    return true;
}

int main(int argc, char** argv) {
    Bool Export = argc == 4 && strcmp(argv[1], "export") == 0;
    if (!Export && (argc != 4 || strcmp(argv[1], "verify") != 0)) {
        fprintf(stderr, "Usage: ServerDataScp export|verify SOURCE.xml DESTINATION.scp\n");
        return 2;
    }
    size_t SourceLength = strlen(argv[2]);
    size_t DestinationLength = strlen(argv[3]);
    if (SourceLength < 4 || DestinationLength < 4 ||
        strcmp(argv[2] + SourceLength - 4, ".xml") != 0 ||
        strcmp(argv[3] + DestinationLength - 4, ".scp") != 0) return 2;
    FileRef Source = FileOpen(argv[2]);
    UInt8* Buffer = NULL;
    Int32 Length = 0;
    Bool Read = Source && FileRead(Source, &Buffer, &Length);
    if (Source) FileClose(Source);
    if (!Read) return 1;

    Archive Xml, Scp;
    ArchiveLoadEmpty(&Xml);
    Char Digest[SERVER_DATA_DIGEST_LENGTH + 1];
    Bool Success = ServerDataDigest(Buffer, Length, Digest) &&
        ArchiveParseFromSource(&Xml, (CString)Buffer, Length, false);
    free(Buffer);
    if (Success && Export) Success = WriteScp(argv[3], &Xml, Digest);
    if (Success) {
        Success = ServerDataLoadScp(&Scp, argv[3], Digest);
        if (Success) {
            Success = SameArchive(&Xml, &Scp);
            ArchiveUnload(&Scp);
        }
    }
    if (!Success) fprintf(stderr, "ServerData conversion or verification failed: %s\n", argv[2]);
    ArchiveUnload(&Xml);
    return Success ? 0 : 1;
}
