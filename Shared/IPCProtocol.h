#pragma once

#include <NetLib/NetLib.h>
#include <RuntimeLib/RuntimeLib.h>
#include "Constants.h"
#include "GameProtocol.h"
#include "PartyService.h"
#include "AnnouncementProtocol.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

enum {
#define IPC_COMMAND(__NAME__, __VALUE__) \
	__NAME__ = __VALUE__,
#include "IPCCommands.h"
};

/* --- AUTH <> MASTER --- */

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 ServerID;
} IPC_DATA_AUTH_REQCONNECT;

typedef struct {
	IPC_DATA_SIGNATURE;
	Bool Success;
} IPC_DATA_AUTH_ACKCONNECT;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 WorldCount;
	UInt8 Data[0];
	/* IPC_DATA_AUTH_WORLD[WorldCount] */
} IPC_DATA_AUTH_NFYWORLDLIST;

typedef struct {
	UInt8 WorldID;
	UInt16 PlayerCount;
	UInt16 MaxPlayerCount;
	Char WorldHost[65];
	UInt16 WorldPort;
	UInt32 WorldType;
	UInt8 MinLevel;
	UInt8 LevelRange;
	UInt8 WarMapID;
} IPC_DATA_AUTH_WORLD;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 ServerID;
	UInt8 WorldID;
	Int32 AccountID;
	UInt32 AuthKey;
	UInt16 EntityID;
	Char SessionIP[MAX_ADDRESSIP_LENGTH];
    UInt32 ClientVersion;
    Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
} IPC_DATA_AUTH_VERIFYLINKS;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 ServerID;
	UInt8 WorldID;
	UInt8 Status;
} IPC_DATA_AUTH_VERIFYRESULT;

/* Select Server: the account left the world and its client reconnects to the Auth without credentials */
typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
} IPC_DATA_AUTH_NFYRETURNING;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
} IPC_DATA_AUTH_NFYLOGOUT;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char Credentials[MAX_CREDENTIALS_LENGTH + 1];
} IPC_DATA_AUTH_REQVERIFYPASSWORD;

typedef struct {
	IPC_DATA_SIGNATURE;
	Bool Success;
} IPC_DATA_AUTH_ACKVERIFYPASSWORD;

/* --- WORLD <> MASTER --- */

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 WorldID;
	Char WorldHost[65];
	UInt16 WorldPort;
	UInt32 WorldType;
	UInt16 MaxPlayerCount;
	/* Canal de Missao de Guerra (WorldSvr/NationWar.c): faixa de nivel e warmap_id; 0 nos canais comuns */
	UInt8 MinLevel;
	UInt8 LevelRange;
	UInt8 WarMapID;
	/* 1 = conectado mas fora da lista de canais (canal de Missao de Guerra fora do horario) */
	UInt8 Hidden;
} IPC_DATA_WORLD_REQCONNECT;

enum {
	IPC_NATION_WAR_STATE = 1,   /* World -> Master: Hidden = canal fora/dentro da lista */
	IPC_NATION_WAR_COMMAND = 2, /* World -> Master -> todos os World: Action (!war start/stop) */
	IPC_NATION_WAR_NOTICE = 3,  /* World (canal de guerra) -> Master -> todos os World: Action = fase nova, Remaining = segundos */
};

enum {
	IPC_NATION_WAR_ACTION_START = 1,
	IPC_NATION_WAR_ACTION_STOP = 2,
	IPC_NATION_WAR_ACTION_BOTS_ON = 3,  /* !war bots on/off (WorldSvr/NationWarBots.c) */
	IPC_NATION_WAR_ACTION_BOTS_OFF = 4,
};

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 Type;
	UInt8 Action;
	UInt8 Hidden;
	UInt8 SourceWorldID;
	Int32 Remaining;
} IPC_DATA_WORLD_NATION_WAR;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 ServerID;
	Bool Success;
} IPC_DATA_WORLD_ACKCONNECT;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt16 PlayerCount;
	UInt16 MaxPlayerCount;
} IPC_DATA_WORLD_NFYUSERLIST;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 WorldCount;
	UInt8 Data[0];
	/* IPC_DATA_AUTH_WORLD[WorldCount] */
} IPC_DATA_WORLD_NFYWORLDLIST;

/* Select Channel: the WorldSvr the character leaves announces the switch to the MasterSvr */
typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Int32 CharacterID;
	UInt8 WorldID;
	Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
    UInt32 ClientVersion;
    Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
    UInt8 GMFlags;
    Bool HasPendingGMTP;
    UInt8 TargetMapWorldID;
    UInt16 TargetX;
    UInt16 TargetY;
    Int32 TargetCharacterDatabaseID;
    Bool HasGMReturn;
    UInt8 GMReturnChannelID;
    UInt8 GMReturnWorldID;
    UInt16 GMReturnX;
    UInt16 GMReturnY;
} IPC_DATA_WORLD_NFYTRANSFER;

/* The target WorldSvr claims the announced switch, the client skips the AuthSvr verification there */
typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 CharacterID;
	UInt32 CharacterIndex;
	Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
} IPC_DATA_WORLD_REQTRANSFER;

typedef struct {
	IPC_DATA_SIGNATURE;
	Bool Success;
	UInt32 CharacterIndex;
	GAME_DATA_ACCOUNT Account;
    UInt32 ClientVersion;
    Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
    UInt8 GMFlags;
    Bool HasPendingGMTP;
    UInt8 TargetMapWorldID;
    UInt16 TargetX;
    UInt16 TargetY;
    Int32 TargetCharacterDatabaseID;
    Bool HasGMReturn;
    UInt8 GMReturnChannelID;
    UInt8 GMReturnWorldID;
    UInt16 GMReturnX;
    UInt16 GMReturnY;
} IPC_DATA_WORLD_ACKTRANSFER;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 ServerID;
	UInt8 WorldID;
	UInt32 AuthKey;
	UInt16 EntityID;
	Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
	GAME_DATA_ACCOUNT Account;
    UInt32 ClientVersion;
    Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
} IPC_DATA_WORLD_VERIFYLINKS;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 ServerID;
	UInt8 WorldID;
	Int32 AccountID;
	UInt8 Status;
} IPC_DATA_WORLD_VERIFYRESULT;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
} IPC_DATA_WORLD_NFYRETURNING;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
} IPC_DATA_WORLD_NFYLOGOUT;

/* AuthSvr outage/restart invalidates every WorldSvr client session. */
typedef struct {
	IPC_DATA_SIGNATURE;
} IPC_DATA_WORLD_KICKALL;

typedef struct {
    IPC_DATA_SIGNATURE;
    UInt64 RequestID;
    Int32 AccountID;
    Char SessionKey[MAX_SESSIONKEY_LENGTH + 1];
} IPC_DATA_AUTH_EVICT_SESSION;
typedef IPC_DATA_AUTH_EVICT_SESSION IPC_DATA_WORLD_EVICT_SESSION;
typedef struct {
    IPC_DATA_SIGNATURE;
    UInt64 RequestID;
    Int32 AccountID;
    Bool Success;
} IPC_DATA_WORLD_EVICT_SESSION_ACK;

/* Internal protocol only. Source channel is taken from the initialized IPC
   connection, and deliveries are fenced by the character's World session. */
typedef struct {
    IPC_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt64 Session;
    UInt8 Mode;
    UInt8 Status[PARTY_MEMBER_STATUS_SIZE];
    UInt8 Mercenaries; /* mercenarios invocados: cada um ocupa uma vaga do grupo (Mr. Wormy; cliente 2143 codigo 6) */
} IPC_DATA_WORLD_PARTY_PRESENCE;
typedef struct {
    IPC_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt64 Session;
    UInt16 PacketLength;
    UInt8 Data[PARTY_REQUEST_MAX];
} IPC_DATA_WORLD_PARTY_REQUEST;

/* Only trusted World loot handlers produce this server-side notification. */
typedef IPC_DATA_WORLD_PARTY_REQUEST IPC_DATA_WORLD_PARTY_LOOT_NOTICE;
typedef struct {
    IPC_DATA_SIGNATURE;
    UInt32 CharacterIndex;
    UInt64 Session;
    UInt16 PacketLength;
    UInt8 Data[PARTY_DELIVERY_MAX];
} IPC_DATA_WORLD_PARTY_DELIVERY;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
} IPC_DATA_WORLD_REQGETCHARACTERS;

typedef struct {
	IPC_DATA_SIGNATURE;
	GAME_DATA_CHARACTER_INDEX Characters[MAX_CHARACTER_COUNT];
} IPC_DATA_WORLD_ACKGETCHARACTERS;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
} IPC_DATA_WORLD_REQPREMIUMSERVICE;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Bool HasService;
	UInt32 ServiceType;
	Timestamp StartedAt;
	Timestamp ExpiredAt;
} IPC_DATA_WORLD_ACKPREMIUMSERVICE;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	UInt8 SlotIndex;
	UInt8 NameLength;
	Char Name[MAX_CHARACTER_NAME_LENGTH + 1];
	struct _RTCharacterInfo CharacterData;
    struct _RTCharacterEquipmentInfo CharacterEquipment;
	struct _RTCharacterInventoryInfo CharacterInventory;
	struct _RTCharacterSkillSlotInfo CharacterSkillSlots;
	struct _RTCharacterQuickSlotInfo CharacterQuickSlots;
} IPC_DATA_WORLD_REQCREATECHARACTER;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 Status;
	UInt8 SlotIndex;
	GAME_DATA_CHARACTER_INDEX Character;
} IPC_DATA_WORLD_ACKCREATECHARACTER;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Int32 CharacterID;
	UInt8 SlotIndex;
} IPC_DATA_WORLD_REQDELETECHARACTER;

typedef enum {
	IPC_CHARACTER_DELETE_FAILED = 0,
	IPC_CHARACTER_DELETE_SUCCESS = 1,
	IPC_CHARACTER_DELETE_GUILD_MASTER = 2,
} IPCCharacterDeleteResult;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt8 Result;
	UInt8 SlotIndex;
} IPC_DATA_WORLD_ACKDELETECHARACTER;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char SessionIP[MAX_ADDRESSIP_LENGTH + 1];
	Timestamp SessionTimeout;
} IPC_DATA_WORLD_UPDATE_ACCOUNT_SESSION_DATA;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Int32 CharacterSlotID;
	UInt64 CharacterSlotOrder;
	UInt32 CharacterSlotFlags;
} IPC_DATA_WORLD_UPDATE_ACCOUNT_CHARACTER_DATA;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char CharacterPassword[MAX_SUBPASSWORD_LENGTH + 1];
	UInt32 CharacterQuestion;
	Char CharacterAnswer[MAX_SUBPASSWORD_ANSWER_LENGTH + 1];
} IPC_DATA_WORLD_UPDATE_ACCOUNT_SUBPASSWORD_DATA;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Int32 CharacterID;
	UInt32 CharacterIndex;
} IPC_DATA_WORLD_REQGETCHARACTER;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt32 CharacterIndex;
	Bool Success;
	GAME_DATA_CHARACTER Character;
} IPC_DATA_WORLD_ACKGETCHARACTER;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Int32 CharacterID;
	UInt32 DBSyncSequence;
	UInt32 DBSyncMask;
    UInt32 DBSyncPriority;
	UInt8 Data[0];
} IPC_DATA_WORLD_REQDBSYNC;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Int32 CharacterID;
	UInt32 DBSyncSequence;
	UInt32 DBSyncMaskFailure;
    UInt32 DBSyncPriority;
} IPC_DATA_WORLD_ACKDBSYNC;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	Char Credentials[MAX_CREDENTIALS_LENGTH + 1];
} IPC_DATA_WORLD_REQVERIFYPASSWORD;

typedef struct {
	IPC_DATA_SIGNATURE;
	Bool Success;
} IPC_DATA_WORLD_ACKVERIFYPASSWORD;

typedef struct {
	IPC_DATA_SIGNATURE;
	Int32 AccountID;
	struct _RTCharacterWarehouseInfo WarehouseData;
} IPC_DATA_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt32 RequestID;
	UInt8 SourceChannelWorldID;
	Int32 GMCharacterDatabaseID;
	Char TargetName[MAX_CHARACTER_NAME_LENGTH + 1];
} IPC_DATA_WORLD_GM_FIND_PLAYER_REQ;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt32 RequestID;
	UInt8 SourceChannelWorldID;
	Int32 GMCharacterDatabaseID;
	Char TargetName[MAX_CHARACTER_NAME_LENGTH + 1];
} IPC_DATA_WORLD_GM_FIND_PLAYER_QUERY;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt32 RequestID;
	Bool Found;
	UInt8 ChannelWorldID;
	Char HostIP[MAX_HOSTNAME_LENGTH + 1];
	UInt16 Port;
	UInt8 MapWorldID;
	Int32 DungeonID;
	UInt16 X;
	UInt16 Y;
	Int32 TargetCharacterDatabaseID;
	Char ExactName[MAX_CHARACTER_NAME_LENGTH + 1];
} IPC_DATA_WORLD_GM_FIND_PLAYER_RSP;

typedef struct {
	IPC_DATA_SIGNATURE;
	UInt32 RequestID;
	Bool Found;
	Int32 GMCharacterDatabaseID;
	UInt8 ChannelWorldID;
	Char HostIP[MAX_HOSTNAME_LENGTH + 1];
	UInt16 Port;
	UInt8 MapWorldID;
	Int32 DungeonID;
	UInt16 X;
	UInt16 Y;
	Int32 TargetCharacterDatabaseID;
	Char ExactName[MAX_CHARACTER_NAME_LENGTH + 1];
} IPC_DATA_WORLD_GM_FIND_PLAYER_ACK;

#pragma pack(pop)

EXTERN_C_END
