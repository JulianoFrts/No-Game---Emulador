-- The game marks the account's warehouse as "open" on every warehouse activity (GET_WAREHOUSE, deposits, moves); there is no close
-- packet, so the editor treats the warehouse as open for 30 seconds after the last activity and refuses to write it meanwhile.
CREATE TABLE IF NOT EXISTS editor_warehouse_open (
    account_id integer PRIMARY KEY,
    last_activity timestamptz NOT NULL DEFAULT now()
);
GRANT SELECT, INSERT, UPDATE, DELETE ON editor_warehouse_open TO cabal;