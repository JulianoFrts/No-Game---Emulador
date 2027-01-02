-- Instancia de calabouco guardada (WorldSvr/DungeonHold.c, capturas oficiais 20261121-194604 e 20261121-201804): logout ou troca de
-- canal solo deixa a instancia 10 min para o dono voltar. Todo canal le esta linha no login para o aviso "Voce tem um calabouco
-- incompleto" (S2C 2056: canal, calabouco, prazo) e o "[Calabouco em progresso]" no menu.
CREATE TABLE IF NOT EXISTS dungeon_instance_hold (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    channel smallint NOT NULL,
    dungeon_id integer NOT NULL,
    expires_at timestamptz NOT NULL
);
GRANT SELECT, INSERT, UPDATE, DELETE ON dungeon_instance_hold TO cabal;
