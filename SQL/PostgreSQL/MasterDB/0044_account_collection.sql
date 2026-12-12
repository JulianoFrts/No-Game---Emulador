CREATE TABLE IF NOT EXISTS account_collection (
    account_id integer PRIMARY KEY,
    version smallint NOT NULL DEFAULT 1,
    payload bytea NOT NULL,
    updated_at timestamptz NOT NULL DEFAULT CURRENT_TIMESTAMP
);

GRANT SELECT, INSERT, UPDATE, DELETE ON account_collection TO cabal;
