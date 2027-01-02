-- EP42 Awakened Aura Mode (Modo Aura Desperto): points, accumulated Aura seconds, and opened/leveled slots.
CREATE TABLE IF NOT EXISTS character_awakened_aura (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    points integer NOT NULL DEFAULT 0 CHECK (points >= 0),
    accumulated_time integer NOT NULL DEFAULT 0 CHECK (accumulated_time >= 0),
    slot_count smallint NOT NULL DEFAULT 0 CHECK (slot_count >= 0 AND slot_count <= 40),
    slots bytea NOT NULL DEFAULT ''::bytea CHECK (octet_length(slots) = slot_count * 4),
    updated_at timestamptz NOT NULL DEFAULT CURRENT_TIMESTAMP
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE character_awakened_aura TO cabal;
