#pragma once

#include "Archive.h"

#define SERVER_DATA_SCP_HEADER "# cabal-server-data-scp-v1\t"
#define SERVER_DATA_DIGEST_LENGTH 64
#define SERVER_DATA_SCP_MAX_COLUMNS 128

Bool ServerDataDigest(const Void* Data, size_t Length, Char Hex[SERVER_DATA_DIGEST_LENGTH + 1]);
Bool ServerDataLoadScp(Archive* Archive, CString ScpPath, CString XmlDigest);
Bool ServerDataArchiveExists(CString XmlPath);
Bool ServerDataLoadArchive(Archive* Archive, CString XmlPath, Bool IgnoreErrors);
Void ServerDataLogScpLoads(Void);
