#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "SeasonMission.h"

_Static_assert(sizeof(C2S_DATA_SEASON_MISSION_DEFINITIONS) == 18, "C2S 3120 deve ter 18 bytes");
_Static_assert(sizeof(C2S_DATA_SEASON_MISSION_PROGRESS) == 18, "C2S 3121 deve ter 18 bytes");
_Static_assert(sizeof(C2S_DATA_SEASON_MISSION_CLAIM_MISSIONS) == 14, "C2S 3123 fixo deve ter 14 bytes");
_Static_assert(sizeof(C2S_DATA_SEASON_MISSION_CLAIM_SEASON) == 14, "C2S 3124 fixo deve ter 14 bytes");

CLIENT_PROCEDURE_BINDING(SEASON_MISSION_DEFINITIONS) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    SeasonMissionRequest(Client, Packet->Key, Packet->SeasonID, SEASON_MISSION_SEND_DEFINITIONS);
}

CLIENT_PROCEDURE_BINDING(SEASON_MISSION_PROGRESS) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;
    SeasonMissionRequest(Client, Packet->Key, Packet->SeasonID, SEASON_MISSION_SEND_PROGRESS);
}

CLIENT_PROCEDURE_BINDING(SEASON_MISSION_CLAIM_MISSIONS) {
    if (!Character || !Client || Packet->Signature.Length < sizeof(*Packet)) return;
    SeasonMissionClaim(Server, Client, Character, true, Packet->Entries,
        (Int32)Packet->Signature.Length - (Int32)sizeof(*Packet), Packet->Count);
}

CLIENT_PROCEDURE_BINDING(SEASON_MISSION_CLAIM_SEASON) {
    if (!Character || !Client || Packet->Signature.Length < sizeof(*Packet)) return;
    SeasonMissionClaim(Server, Client, Character, false, Packet->Entries,
        (Int32)Packet->Signature.Length - (Int32)sizeof(*Packet), Packet->Count);
}
