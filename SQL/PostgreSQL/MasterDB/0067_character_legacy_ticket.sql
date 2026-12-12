-- EP37+ Mandarat's Legacy (LegacyTicket): weekly exploration points, run counter, and Golden Relic reward slots.
CREATE TABLE IF NOT EXISTS character_legacy_ticket (
    character_id INTEGER PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    next_reset_at BIGINT NOT NULL DEFAULT 0 CHECK (next_reset_at >= 0),
    current_points INTEGER NOT NULL DEFAULT 0 CHECK (current_points >= 0),
    current_run_count INTEGER NOT NULL DEFAULT 0 CHECK (current_run_count BETWEEN 0 AND 10),
    reward_slot_count INTEGER NOT NULL DEFAULT 0 CHECK (reward_slot_count BETWEEN 0 AND 10),
    reward_slots BYTEA NOT NULL DEFAULT '\x'::bytea,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    CHECK (octet_length(reward_slots) = reward_slot_count * 9)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE character_legacy_ticket TO cabal;
