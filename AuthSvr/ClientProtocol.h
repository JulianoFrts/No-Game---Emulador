#pragma once

#include <NetLib/NetLib.h>
#include "Constants.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

enum {
#define  C2S_COMMAND(__NAME__, __VALUE__) \
	__NAME__ = __VALUE__,
#include "ClientCommands.h"
};

enum {
#define S2C_COMMAND(__NAME__, __VALUE__) \
	__NAME__ = __VALUE__,
#include "ClientCommands.h"
};

typedef struct {
	C2S_DATA_SIGNATURE;
	UInt32 AuthKey;
} C2S_DATA_CONNECT;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt32 XorKey;
	UInt32 AuthKey;
	UInt16 ConnectionID;
	UInt16 XorKeyIndex;
	UInt32 Unknown1;
	UInt32 Unknown2;
} S2C_DATA_CONNECT;

typedef struct {
	C2S_DATA_SIGNATURE;
	UInt32 AuthKey;
	UInt16 EntityID;
	UInt8 WorldID;
	UInt8 ServerID;
	UInt32 ClientMagicKey;
} C2S_DATA_VERIFYLINKS;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 WorldID;
	UInt8 ServerID;
	UInt8 Status;
} S2C_DATA_VERIFYLINKS;

typedef struct {
	C2S_DATA_SIGNATURE;
	UInt32 Unknown1;
} C2S_DATA_AUTHACCOUNT;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt32 ServerStatus;
	UInt32 Unknown1;
	UInt32 Unknown2;
} S2C_DATA_AUTHACCOUNT;

typedef struct {
	C2S_DATA_SIGNATURE;
} C2S_DATA_DISCONNECT;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 Message;
	UInt8 Unknown1;
	UInt8 Unknown2;
} S2C_DATA_SYSTEMMESSAGE;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 ServerCount;
	/* S2C_DATA_SERVER[ServerCount] */
} S2C_DATA_SERVERLIST;

typedef struct {
	UInt32 ServerID;
	UInt32 Unknown1;
	UInt8 WorldCount;
	/* S2C_DATA_WORLD[WorldCount] */
} S2C_DATA_SERVER;

typedef struct {
	UInt8 ServerID;
	UInt8 WorldID;
	UInt16 PlayerCount;
	UInt8 Unknown1[18];
	/* +22/+23: nivel minimo e quantos niveis a faixa cobre (o cliente mostra "Lv. min-(min+range)"); +24/+25: rank minimo e faixa.
	   +100: warmap_id do War.enc (nome e grupo do canal de Missao de Guerra). Receptor EP42 sub_1405C1864. */
	UInt8 MinLevel;
	UInt8 LevelRange;
	UInt8 MinRank;
	UInt8 RankRange;
	UInt16 MaxPlayerCount;
	Char WorldHost[65];
	UInt16 WorldPort;
	UInt32 WorldType;
	UInt8 Unknown2;
	UInt8 WarMapID;
	UInt16 Unknown3;
} S2C_DATA_WORLD;

typedef struct {
	C2S_DATA_SIGNATURE;
	UInt32 ClientVersion;
	UInt32 DebugVersion;
	UInt32 Reserved[2];
} C2S_DATA_CHECKVERSION;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt32 ClientVersion;
	UInt32 ServerMagicKey;
	UInt32 Reserved[2];
} S2C_DATA_CHECKVERSION;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 Unknown1;
	UInt32 Unknown2[4];
	UInt8 Unknown3;
	UInt32 Unknown4[4];
} S2C_DATA_UNKNOWN124;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt16 PayloadLength[2];
	/* S2C_DATA_URL[] */
} S2C_DATA_URLLIST;

typedef struct {
	UInt32 Length;
	/* Char[Length] */
} S2C_DATA_URL;

typedef struct {
	C2S_DATA_SIGNATURE;
} C2S_DATA_PUBLICKEY;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 Unknown1;
	UInt16 PublicKeyLength;
	/* UInt8[PublicKeyLength] */
} S2C_DATA_PUBLICKEY;

typedef struct {
	C2S_DATA_SIGNATURE;
	Char Username[129];
} C2S_DATA_SERVERENV;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 AuthCaptcha[4108];
} S2C_DATA_SERVERENV;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt64 Timeout;
	UInt8 Unknown1;
} S2C_DATA_DCTIMER;

typedef struct {
	C2S_DATA_SIGNATURE;
	UInt32 Padding0;
	UInt8 Payload[0];
} C2S_DATA_AUTHENTICATE;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 KeepAlive;
	UInt32 Unknown1;
	UInt32 Unknown2;
	Int32 LoginStatus;
	UInt32 Extended;
	Int32 AccountStatus;
	/* S2C_DATA_AUTHENTICATE_EXTENSION */
} S2C_DATA_AUTHENTICATE;

typedef struct {
	UInt8 Unknown1[55];
	Char AuthKey[32];
	UInt8 Unknown2[3];

	struct {
		UInt8 ServerID;
		UInt8 Count;
	} Characters[MAX_SERVER_COUNT];

} S2C_DATA_AUTHENTICATE_EXTENSION;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt32 Timeout;
} S2C_DATA_AUTHTIMER;

// Sent after the world list when a client returns to the server selection (official capture 20261030-125800):
// 2010 is 44 bytes and 2012 is 55 bytes. The official 2012 carries event data that is not modelled, zeros are sent.
typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 Data[38];
} S2C_DATA_UNKNOWN2010;

/* Evento Queima (Shared/BurnEvent.h): u8 quantidade + registros de 48 bytes. Oficial: 55 bytes com 1 registro. */
typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 Count;
	UInt8 Data[48];
} S2C_DATA_UNKNOWN2012;

/* Pacote de 10 bytes (sem payload) enviado pelo cliente EP42 duas vezes apos o 5383 no login. */
typedef struct {
	C2S_DATA_SIGNATURE;
} C2S_DATA_UNKNOWN2011;

typedef struct {
	C2S_DATA_SIGNATURE;
} C2S_DATA_UNKNOWN3383;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 Unknown1[8];
} S2C_DATA_UNKNOWN3383;

typedef struct {
	C2S_DATA_SIGNATURE;
} C2S_DATA_UNKNOWN5383;

typedef struct {
	S2C_DATA_SIGNATURE;
	UInt8 Unknown1[8];
} S2C_DATA_UNKNOWN5383;

#pragma pack(pop)

EXTERN_C_END