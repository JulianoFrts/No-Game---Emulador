#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"

/* O cliente zera o combo do BM3 por conta propria apos 4 s sem golpe e avisa (C2S 2203, sem resposta). O servidor faz o mesmo
 * em Bm3Synergy.c; aqui so alinha o estado (combo e sinergias acumuladas caem). */
CLIENT_PROCEDURE_BINDING(BM3_COMBO_RESET) {
    if (!Character) return;
    memset(&Character->Bm3Combo, 0, sizeof(Character->Bm3Combo));
}
