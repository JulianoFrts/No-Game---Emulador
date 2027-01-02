#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "Server.h"

// Category pairs of the official S2C 102 (73 + 42), sent as they are: their meaning is not identified yet
static const S2C_DATA_AUTHENTICATE_CATEGORY kAuctionCategories1[] = {
    { 30, 289 }, { 31, 101 }, { 33, 96 }, { 42, 302 }, { 44, 170 }, { 50, 170 }, { 53, 555 }, { 58, 235 }, { 59, 476 },
    { 61, 283 }, { 62, 359 }, { 63, 285 }, { 69, 250 }, { 70, 252 }, { 73, 1111 }, { 74, 200 }, { 75, 276 }, { 75, 326 },
    { 75, 426 }, { 76, 276 }, { 77, 414 }, { 77, 415 }, { 77, 418 }, { 77, 419 }, { 77, 420 }, { 88, 170 }, { 89, 170 },
    { 106, 638 }, { 107, 638 }, { 108, 638 }, { 109, 638 }, { 123, 171 }, { 123, 172 }, { 123, 173 }, { 123, 174 },
    { 124, 175 }, { 124, 176 }, { 124, 177 }, { 124, 178 }, { 124, 179 }, { 124, 180 }, { 125, 181 }, { 125, 182 },
    { 125, 183 }, { 125, 184 }, { 125, 185 }, { 125, 186 }, { 125, 187 }, { 125, 188 }, { 125, 189 }, { 125, 190 },
    { 126, 195 }, { 126, 196 }, { 127, 192 }, { 128, 193 }, { 133, 561 }, { 133, 563 }, { 133, 564 }, { 133, 565 },
    { 149, 622 }, { 161, 656 }, { 161, 657 }, { 176, 880 }, { 201, 832 }, { 204, 170 }, { 206, 874 }, { 206, 875 },
    { 206, 876 }, { 206, 877 }, { 206, 878 }, { 221, 1066 }, { 221, 1067 }, { 221, 1068 },
};

static const S2C_DATA_AUTHENTICATE_CATEGORY kAuctionCategories2[] = {
    { 20, 76 }, { 21, 61 }, { 21, 63 }, { 21, 64 }, { 21, 65 }, { 21, 66 }, { 21, 67 }, { 21, 68 }, { 21, 69 }, { 21, 70 },
    { 21, 62 }, { 22, 87 }, { 22, 168 }, { 22, 210 }, { 22, 211 }, { 22, 212 }, { 23, 76 }, { 24, 35 }, { 24, 36 }, { 24, 74 },
    { 24, 75 }, { 24, 71 }, { 24, 80 }, { 25, 76 }, { 26, 87 }, { 26, 81 }, { 26, 168 }, { 28, 72 }, { 29, 71 }, { 30, 86 },
    { 30, 168 }, { 32, 81 }, { 32, 168 }, { 32, 210 }, { 32, 211 }, { 32, 212 }, { 39, 58 }, { 43, 76 }, { 44, 76 }, { 45, 76 },
    { 64, 92 }, { 65, 168 },
};

Void AuctionSendEnvironment(ServerContextRef Server, SocketRef Socket, SocketConnectionRef Connection) {
    static const Int16 kUnknown2[16] = { 3, 3, 15, 1000, 100, 1000, 100, 0, 500, 100, 500, 5, 5, 0, 0, 0 };

    S2C_DATA_ENVIRONMENT* Response = PacketInit(S2C_DATA_ENVIRONMENT);
    Response->Command = S2C_ENVIRONMENT;
    Response->MaxSearchResultCount = (Int16)Server->Config->Auction.MaxSearchResultCount;
    Response->BuyListCooldown = 1;
    Response->SellListCooldown = 1;
    Response->CancelSlotCooldown = 0;
    Response->NoCancelCommissionTimeout = 300;
    Response->NoServerResponseTimeout = 20;
    Response->UseForceGem = 0;
    Response->CommissionRateForSell = (Int16)Server->Config->Auction.CommissionRate;
    Response->CommissionRateForSellForceGem = 0;
    Response->AlertAveragePrice = 25;
    Response->EntrySlotCount = (Int16)Server->Config->Auction.EntrySlotCount;
    Response->EntrySlotDurationInMinutes = (Int16)Server->Config->Auction.EntrySlotDurationMinutes;
    Response->EntrySlotMaxQuantity = (Int16)Server->Config->Auction.EntrySlotMaxQuantity;
    Response->DefaultSlotCount = (Int16)Server->Config->Auction.DefaultSlotCount;
    Response->PremiumSlotCount = (Int16)Server->Config->Auction.PremiumSlotCount;
    Response->Unknown1 = 0x05A00100;
    memcpy(Response->Unknown2, kUnknown2, sizeof(kUnknown2));
    SocketSend(Socket, Connection, Response);
}

// The request also carries a value of the world connection (+0x90 of its socket) not identified yet; AuctionLoadCharacter checks the session
CLIENT_PROCEDURE_BINDING(AUTHENTICATE) {
    if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) return SocketDisconnect(Socket, Connection);
    // One character per connection
    if ((Client->Flags & CLIENT_FLAGS_AUTHENTICATED) && Client->CharacterIndex != Packet->CharacterIndex) return SocketDisconnect(Socket, Connection);

    Client->CharacterIndex = Packet->CharacterIndex;
    Client->CharacterID = (Int32)(Packet->CharacterIndex >> 4);
    Bool Found = Client->CharacterID > 0 && AuctionLoadCharacter(Client);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Auction connection %d for character %d account %d (%s)",
        Connection->ID, Client->CharacterID, Client->AccountID, Found ? Client->CharacterName : "not found");

    S2C_DATA_AUTHENTICATE* Response = PacketInit(S2C_DATA_AUTHENTICATE);
    Response->Command = S2C_AUTHENTICATE;
    if (!Found) {
        Response->Status = 1;
        return SocketSend(Socket, Connection, Response);
    }

    Client->Flags |= CLIENT_FLAGS_AUTHENTICATED;
    Response->Status = 0;
    Response->CategoryCount1 = (UInt8)(sizeof(kAuctionCategories1) / sizeof(kAuctionCategories1[0]));
    Response->CategoryCount2 = (UInt8)(sizeof(kAuctionCategories2) / sizeof(kAuctionCategories2[0]));
    Response->Unknown2 = 0xB0000000;
    PacketAppendMemoryCopy(kAuctionCategories1, sizeof(kAuctionCategories1));
    PacketAppendMemoryCopy(kAuctionCategories2, sizeof(kAuctionCategories2));
    SocketSend(Socket, Connection, Response);

    // The official server sends 103 right after 102, without a request
    AuctionSendEnvironment(Server, Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(ENVIRONMENT) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    AuctionSendEnvironment(Server, Socket, Connection);
}
