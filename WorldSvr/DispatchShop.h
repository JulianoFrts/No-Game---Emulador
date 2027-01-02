#pragma once

#include "Base.h"
#include "Server.h"
#include "RuntimeLib/Dispatch.h"

EXTERN_C_BEGIN

/* Ofertas da loja de troca do Despacho, lidas de ServerData/dispatch_shop.xml (formato em docs/despacho/README.md).
 * Oferta invalida e ignorada com aviso no log. Sem nenhuma na aba 0 a lista fica vazia, porque o cliente fecharia. */
Void DispatchShopLoad(ServerContextRef Server);
Int32 DispatchShopOffers(const struct _RTDispatchOffer** Offers);

EXTERN_C_END
