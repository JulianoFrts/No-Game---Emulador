#pragma once

#include "Base.h"
#include "Context.h"

EXTERN_C_BEGIN

/* Troca de WEXP por EXP, honra e EXP de tecnica: precos e ganhos do War.enc (cabal_war.wexp) */
Void WarExpTradeLoadData(CString RuntimeDataPath);

EXTERN_C_END
