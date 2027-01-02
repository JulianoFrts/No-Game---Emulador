
// EP35: cabal.enc; EP42: Const.enc, where the highest bands exceed Int32
RUNTIME_DATA_TYPE_BEGIN(HonorLevelFormula, "cabal.cabal_reputation.reputation|Const.cabal_reputation.reputation", 64)
    RUNTIME_DATA_PROPERTY(Int32, Rank, "class")
    RUNTIME_DATA_PROPERTY(Int64, MinPoint, "min_reputation")
    RUNTIME_DATA_PROPERTY(Int64, MaxPoint, "promote_reputation")
RUNTIME_DATA_TYPE_END(HonorLevelFormula)
RUNTIME_DATA_TYPE_INDEX(HonorLevelFormula, Int32, Rank)
