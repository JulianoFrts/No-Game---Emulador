#include "Server.h"
#include "IPCProcs.h"
#include "MasterDB.h"
#include "Notification.h"

IPC_PROCEDURE_BINDING(OnWorldUpdateAccountWarehouseData, IPC_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA, IPC_DATA_WORLD_UPDATE_ACCOUNT_WAREHOUSE_DATA) {
	MASTERDB_DATA_ACCOUNT Account = { 0 };
	Account.AccountID = Packet->AccountID;
	if (!MasterDBGetOrCreateAccount(Server->Database, &Account)) return;

	memcpy(&Account.WarehouseData, &Packet->WarehouseData, sizeof(MASTERDB_DATA_ACCOUNT_WAREHOUSE_DATA));

	MasterDBUpdateAccountWarehouseData(Server->Database, &Account);
}
