CREATE TABLE IF NOT EXISTS character_upgrade_points (
    character_id            INTEGER PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    upgrade_point           INTEGER NOT NULL DEFAULT 0 CHECK (upgrade_point >= 0),
    expires_at              BIGINT NOT NULL DEFAULT 0,
    cumulative_fail_points  INTEGER NOT NULL DEFAULT 0 CHECK (cumulative_fail_points >= 0),
    updated_at              TIMESTAMPTZ NOT NULL DEFAULT now()
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE character_upgrade_points TO cabal;
