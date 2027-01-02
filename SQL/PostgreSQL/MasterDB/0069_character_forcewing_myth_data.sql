-- Colunas usadas pelo MasterSvr (MasterDBStatements.h: SELECT_CHARACTER_BY_ID/BY_ACCOUNT e
-- UPDATE_CHARACTER_FORCEWING_DATA/MYTH_DATA) que nenhuma migracao anterior criava.
-- NULL = vazio: o MasterSvr zera ForceWingData/MythData quando a coluna e nula (MasterDB.c).
ALTER TABLE characters ADD COLUMN IF NOT EXISTS forcewing_data BYTEA;
ALTER TABLE characters ADD COLUMN IF NOT EXISTS myth_data BYTEA;
