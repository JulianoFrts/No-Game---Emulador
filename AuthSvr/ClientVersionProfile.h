#pragma once
#include <stdint.h>

/* Observed from EP42 version 681 C2S_VERIFYLINKS in the local AuthSvr log.
 * Keep exact key validation and preserve the configured key for other clients.
 */
static inline uint32_t AuthExpectedClientMagicKey(uint32_t version, uint32_t configuredKey) {
    return version == 681 ? UINT32_C(743426083) : configuredKey;
}
