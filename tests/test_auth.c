#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../AuthSvr/Authenticate.h"
#include "../AuthSvr/ClientVersionProfile.h"

int main(void) {
    assert(AuthExpectedClientMagicKey(681, 548324386) == 743426083);
    assert(AuthExpectedClientMagicKey(275, 548324386) == 548324386);
    assert(AuthExpectedClientMagicKey(682, 548324386) == 548324386);
    unsigned char packet[EP42_AUTH_PACKET_SIZE];
    unsigned char key[32];
    memset(key, 'K', sizeof(key));
    memset(packet, 0xcc, sizeof(packet));
    Ep42BuildAuthenticate(packet, 42, 32, "laboratory", key);
    assert(sizeof(packet) == 383);
    assert(Ep42Read32(packet + 19) == 13); /* Native 0x140874880 calls success routine only for 13. */
    assert(Ep42Read32(packet + 23) == 32);
    assert(Ep42Read32(packet + 27) == 42);
    assert(strcmp((char *)packet + 37, "laboratory") == 0);
    assert(memcmp(packet + 92, key, 32) == 0);
    assert(packet[124] == 0); /* Native 0x1405bfe94 copies 33 bytes. */
    assert(packet[126] == 0);
    Ep42SetCharacterCount(packet, 1, 3);
    Ep42SetCharacterCount(packet, 4, 2);
    assert(packet[126] == 2);
    assert(packet[127] == 1 && packet[128] == 3);
    assert(packet[129] == 4 && packet[130] == 2);
    for (int i = 0; i < 200; ++i) Ep42SetCharacterCount(packet, 1, 1);
    assert(packet[126] == 128); /* No writes beyond fixed packet capacity. */
    Ep42BuildAuthenticate(packet, 42, 34, "laboratory", key);
    assert(Ep42Read32(packet + 23) == 34); /* Preserve account refusal/status decisions. */
    puts("EP42 authentication success layout and bounded character records: PASS");
    return 0;
}
