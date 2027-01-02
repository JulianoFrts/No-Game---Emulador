CREATE TABLE IF NOT EXISTS character_request_craft (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    version smallint NOT NULL DEFAULT 1,
    payload bytea NOT NULL,
    updated_at timestamptz NOT NULL DEFAULT CURRENT_TIMESTAMP
);

GRANT SELECT, INSERT, UPDATE, DELETE ON character_request_craft TO cabal;
