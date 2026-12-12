-- Client settings blobs stored verbatim per character: hotkeys (2503), options (2504, includes the
-- inventory/warehouse auto-sort checkboxes) and macros (2505). Returned by S2C 2502 when entering the world.
CREATE TABLE IF NOT EXISTS character_settings (
    character_id integer PRIMARY KEY,
    hotkeys bytea NOT NULL DEFAULT ''::bytea,
    options bytea NOT NULL DEFAULT ''::bytea,
    macros bytea NOT NULL DEFAULT ''::bytea,
    updated_at timestamptz NOT NULL DEFAULT now()
);
