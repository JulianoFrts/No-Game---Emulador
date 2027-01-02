#include "ServerDataArchive.h"
#include "FileIO.h"
#include "Diagnostic.h"
#include <openssl/evp.h>

static Int32 ScpLoads;
static Int32 ScpFallbacks;

Void ServerDataLogScpLoads(Void) {
    LogMessageFormat(LOG_LEVEL_CONNECTION, "ServerData archive formats: scp=%d xml_fallback=%d", ScpLoads, ScpFallbacks);
}

Bool ServerDataDigest(const Void* Data, size_t Length, Char Hex[SERVER_DATA_DIGEST_LENGTH + 1]) {
    UInt8 Digest[SERVER_DATA_DIGEST_LENGTH / 2];
    unsigned int DigestLength = 0;
    if (EVP_Digest(Data, Length, Digest, &DigestLength, EVP_sha256(), NULL) != 1 ||
        DigestLength != sizeof(Digest)) return false;
    for (size_t Index = 0; Index < sizeof(Digest); Index++) {
        snprintf(Hex + Index * 2, 3, "%02x", (unsigned int)Digest[Index]);
    }
    return true;
}

static CString TakeField(CString* Row) {
    CString Field = *Row;
    if (!Field) return NULL;
    CString Tab = strchr(Field, '\t');
    if (Tab) *Tab++ = '\0';
    *Row = Tab;
    return Field;
}

static Bool IsArchiveName(CString Name) {
    if (!Name || !*Name || strspn(Name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_") == 0) return false;
    return Name[strspn(Name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.")] == '\0';
}

static Bool ReadIndex(CString Field, Int32* Index) {
    if (!Field || !*Field) return false;
    if (strcmp(Field, "-1") == 0) {
        *Index = -1;
        return true;
    }
    if (Field[strspn(Field, "0123456789")]) return false;
    Int64 Number = strtoll(Field, NULL, 10);
    if (Number > INT32_MAX) return false;
    *Index = (Int32)Number;
    return true;
}

static Bool UnescapeField(CString Field) {
    CString Source = Field;
    CString Target = Field;
    while (*Source) {
        Char Byte = *Source++;
        if (Byte == '\\') {
            switch (*Source++) {
            case 't': Byte = '\t'; break;
            case 'n': Byte = '\n'; break;
            case 'r': Byte = '\r'; break;
            case '\\': break;
            default: return false;
            }
        }
        *Target++ = Byte;
    }
    *Target = '\0';
    return true;
}

static Bool ParseScpRows(Archive* Archive, CString Rows) {
    CString Name = NULL;
    CString Columns[SERVER_DATA_SCP_MAX_COLUMNS];
    Int32 ColumnCount = 0;
    while (*Rows) {
        CString Row = Rows;
        CString End = strchr(Rows, '\n');
        if (!End) return false;
        Rows = End + 1;
        if (End > Row && End[-1] == '\r') End--;
        *End = '\0';
        if (!*Row) continue;

        if (*Row == '[') {
            Name = TakeField(&Row) + 1;
            size_t Length = strlen(Name);
            if (Length < 2 || Name[Length - 1] != ']') return false;
            Name[Length - 1] = '\0';
            CString Parent = TakeField(&Row);
            if (!IsArchiveName(Name) || !Parent || strcmp(Parent, "parent") != 0) return false;
            ColumnCount = 0;
            while (Row) {
                CString Column = TakeField(&Row);
                if (ColumnCount == SERVER_DATA_SCP_MAX_COLUMNS || !IsArchiveName(Column)) return false;
                Columns[ColumnCount++] = Column;
            }
            continue;
        }

        Int32 Index, Parent;
        CString IndexField = TakeField(&Row);
        CString ParentField = TakeField(&Row);
        if (!Name || !ReadIndex(IndexField, &Index) || Index != Archive->Nodes.Count ||
            !ReadIndex(ParentField, &Parent) || (Index == 0 ? Parent != -1 : Parent < 0 || Parent >= Index)) return false;
        Int32 Node = ArchiveAddNode(Archive, Parent, Name, (Int32)strlen(Name));
        for (Int32 Column = 0; Column < ColumnCount; Column++) {
            CString Value = TakeField(&Row);
            if (!Value || !UnescapeField(Value)) return false;
            CString Title = Columns[Column];
            ArchiveNodeAddAttribute(Archive, Node, Title, (Int32)strlen(Title), Value, (Int32)strlen(Value));
        }
        if (Row) return false;
    }
    return Archive->Nodes.Count > 0;
}

Bool ServerDataLoadScp(Archive* Archive, CString ScpPath, CString XmlDigest) {
    FileRef File = FileOpen(ScpPath);
    if (!File) return false;
    UInt8* Raw = NULL;
    Int32 Length = 0;
    Bool Read = FileRead(File, &Raw, &Length);
    FileClose(File);
    if (!Read) return false;

    const size_t PrefixLength = sizeof(SERVER_DATA_SCP_HEADER) - 1;
    const size_t HeaderLength = PrefixLength + SERVER_DATA_DIGEST_LENGTH * 2 + 2;
    Bool Valid = false;
    if ((size_t)Length > HeaderLength && !memchr(Raw, '\0', Length) &&
        memcmp(Raw, SERVER_DATA_SCP_HEADER, PrefixLength) == 0 &&
        Raw[PrefixLength + SERVER_DATA_DIGEST_LENGTH] == '\t' && Raw[HeaderLength - 1] == '\n' &&
        strspn((CString)Raw + PrefixLength, "0123456789abcdef") == SERVER_DATA_DIGEST_LENGTH &&
        (!XmlDigest || memcmp(Raw + PrefixLength, XmlDigest, SERVER_DATA_DIGEST_LENGTH) == 0)) {
        Char Digest[SERVER_DATA_DIGEST_LENGTH + 1];
        if (ServerDataDigest(Raw + HeaderLength, Length - HeaderLength, Digest) &&
            memcmp(Raw + PrefixLength + SERVER_DATA_DIGEST_LENGTH + 1, Digest, SERVER_DATA_DIGEST_LENGTH) == 0) {
            CString Buffer = realloc(Raw, (size_t)Length + 1);
            if (Buffer) {
                Raw = (UInt8*)Buffer;
                Buffer[Length] = '\0';
                ArchiveLoadEmpty(Archive);
                Valid = ParseScpRows(Archive, Buffer + HeaderLength);
                if (!Valid) ArchiveUnload(Archive);
            }
        }
    }
    free(Raw);
    return Valid;
}

static Bool ServerDataScpPath(CString XmlPath, Char ScpPath[MAX_PATH]) {
    size_t Length = strlen(XmlPath);
    if (Length < 4 || Length >= MAX_PATH || strcmp(XmlPath + Length - 4, ".xml") != 0) return false;
    memcpy(ScpPath, XmlPath, Length - 3);
    memcpy(ScpPath + Length - 3, "scp", 4);
    return true;
}

Bool ServerDataArchiveExists(CString XmlPath) {
    Char ScpPath[MAX_PATH];
    return FileExists(XmlPath) || (ServerDataScpPath(XmlPath, ScpPath) && FileExists(ScpPath));
}

Bool ServerDataLoadArchive(Archive* Archive, CString XmlPath, Bool IgnoreErrors) {
    Char ScpPath[MAX_PATH];
    if (!ServerDataScpPath(XmlPath, ScpPath) || !FileExists(ScpPath)) {
        return ArchiveLoadFromFile(Archive, XmlPath, IgnoreErrors);
    }

    Char Digest[SERVER_DATA_DIGEST_LENGTH + 1];
    Bool HasXml = FileExists(XmlPath);
    Bool VerifiedSource = !HasXml;
    if (HasXml) {
        FileRef File = FileOpen(XmlPath);
        UInt8* Source = NULL;
        Int32 SourceLength = 0;
        VerifiedSource = File && FileRead(File, &Source, &SourceLength) &&
            ServerDataDigest(Source, SourceLength, Digest);
        if (File) FileClose(File);
        free(Source);
    }
    Bool Matching = VerifiedSource && ServerDataLoadScp(Archive, ScpPath, HasXml ? Digest : NULL);
    if (Matching) {
        ScpLoads++;
        LogMessageFormat(LOG_LEVEL_INFO, "ServerData SCP loaded: %s", ScpPath);
        return true;
    }
    if (!HasXml) {
        LogMessageFormat(LOG_LEVEL_WARNING, "ServerData SCP invalid: %s", ScpPath);
        return false;
    }
    ScpFallbacks++;
    LogMessageFormat(LOG_LEVEL_WARNING, "ServerData SCP invalid or stale; loading XML: %s", XmlPath);
    return ArchiveLoadFromFile(Archive, XmlPath, IgnoreErrors);
}
