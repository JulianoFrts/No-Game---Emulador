#include "EnvironmentDefaults.h"

#include <string.h>

Void ServerFillEnvironmentOfficialDefaults(S2C_DATA_GET_SERVER_ENVIRONMENT* Packet) {
    /* +41..+47: +41 = 1 (byte lido pelo receptor); +42/+43/+44 ficam em 0 como no oficial */
    static const UInt8 Unknown4[7] = { 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    /* +52..+63: +54 e +56 (word) = 10, niveis minimos (nivel do jogador >= valor); +58, +59, +60 = 1 (flags);
       +62 e +63 = 10, niveis minimos aplicados a texto */
    static const UInt8 Unknown4c[12] = { 0x00, 0x00, 0x0A, 0x00, 0x0A, 0x00, 0x01, 0x01, 0x01, 0x00, 0x0A, 0x0A };
    /* +68..+79: +68 (dword) = 1000000000, +72 (word) = 7 (o cliente usa 10 se nao receber), +76 = 1 (flag) */
    static const UInt8 Unknown4b[12] = { 0x00, 0xCA, 0x9A, 0x3B, 0x07, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00 };
    if (!Packet) return;
    memcpy(Packet->Unknown4, Unknown4, sizeof(Unknown4));
    memcpy(Packet->Unknown4c, Unknown4c, sizeof(Unknown4c));
    memcpy(Packet->Unknown4b, Unknown4b, sizeof(Unknown4b));
    /* +395 (dword, so o byte baixo) = 5: multiplicador numerico que o cliente mostra na interface; fica no bloco da guerra
       (+393..+410), que o oficial deixa zerado em canal comum */
    Packet->Unknown5[395 - 152] = 0x05;
}
