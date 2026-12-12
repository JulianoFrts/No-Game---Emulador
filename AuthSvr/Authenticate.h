#pragma once

#include <stdint.h>
#include <string.h>

/* EP42 version 681: official capture 20261028-112517, S2C 2006 (383 bytes).
 * Native success consumer: 0x140873f38, called for state 13 at 0x140874880.
 * Unknown fields remain explicitly unnamed. Never reuse an official session key.
 */
#define EP42_AUTH_PACKET_SIZE 383

static inline uint32_t Ep42Read32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void Ep42Write32(unsigned char *p, uint32_t value) {
    for (int i = 0; i < 4; ++i) p[i] = (unsigned char)(value >> (i * 8));
}

static inline void Ep42BuildAuthenticate(unsigned char *packet, uint32_t accountID, uint32_t accountStatus,
                                        const char *username, const unsigned char key[32]) {
    memset(packet, 0, EP42_AUTH_PACKET_SIZE);
    packet[0] = 0xe2; packet[1] = 0xb7;
    packet[2] = EP42_AUTH_PACKET_SIZE & 255;
    packet[3] = EP42_AUTH_PACKET_SIZE >> 8;
    packet[4] = 2006 & 255; packet[5] = 2006 >> 8;
    packet[6] = 1;
    Ep42Write32(packet + 11, UINT32_MAX);
    Ep42Write32(packet + 15, 2);
    Ep42Write32(packet + 19, 13);
    Ep42Write32(packet + 23, accountStatus);
    Ep42Write32(packet + 27, accountID);
    packet[31] = 1; /* Observed unknown byte, relative status offset 8. */
    packet[32] = 49; /* Observed unknown byte, relative status offset 9. */
    for (int i = 0; i < 16 && username[i]; ++i) packet[37 + i] = (unsigned char)username[i];
    Ep42Write32(packet + 70, 1); /* Observed unknown field. */
    memcpy(packet + 92, key, 32);
    /* Offset 124 terminates the 33-byte key; 126 counts 2-byte server/count records. */
}

static inline void Ep42SetCharacterCount(unsigned char *packet, unsigned char serverID,
                                        unsigned char count) {
    unsigned int index = packet[126];
    if (index >= 128) return;
    packet[127 + index * 2] = serverID;
    packet[128 + index * 2] = count;
    packet[126] = (unsigned char)(index + 1);
}
