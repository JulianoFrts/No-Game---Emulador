#pragma once
#include <stdint.h>

/* Perfil EP42: clientes 681 e 684 compartilham o mesmo protocolo/wire.
 * 681: magic key observada na captura/log do AuthSvr local (0x2C4FC823).
 * 684: C2S 102 (VERIFYLINKS) da captura oficial em
 *      CabalLauncher/sandbox-out/CabalPackets.log (16:56:26.666), aceita pelo
 *      servidor oficial com S2C 102 status 1; ClientMagicKey = 0x17533F91.
 * A versao 684 e normalizada para 681 antes de sair do AuthSvr: MasterSvr,
 * WorldSvr e RuntimeLib continuam usando o perfil EP42 681 existente.
 */
#define AUTH_EP42_CLIENT_VERSION 681u
#define AUTH_EP42_CLIENT_VERSION_681 681u
#define AUTH_EP42_CLIENT_VERSION_684 684u

static inline int AuthIsEp42ClientVersion(uint32_t version) {
    return version == AUTH_EP42_CLIENT_VERSION_681 || version == AUTH_EP42_CLIENT_VERSION_684;
}

static inline uint32_t AuthNormalizeClientVersion(uint32_t version) {
    return AuthIsEp42ClientVersion(version) ? AUTH_EP42_CLIENT_VERSION : version;
}

static inline uint32_t AuthExpectedClientMagicKey(uint32_t version, uint32_t configuredKey) {
    if (version == AUTH_EP42_CLIENT_VERSION_684) return UINT32_C(391331729);
    if (version == AUTH_EP42_CLIENT_VERSION_681) return UINT32_C(743426083);
    return configuredKey;
}
