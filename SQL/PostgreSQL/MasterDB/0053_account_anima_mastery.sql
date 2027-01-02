-- EP42 Anima Mastery (Maestria de Anima): account-wide presets, category storage slots, unlocked categories, and active preset.
CREATE TABLE IF NOT EXISTS account_anima_mastery (
    account_id integer PRIMARY KEY REFERENCES accounts(account_id) ON DELETE CASCADE,
    preset_count smallint NOT NULL DEFAULT 3 CHECK (preset_count >= 1 AND preset_count <= 5),
    storage_count smallint NOT NULL DEFAULT 0 CHECK (storage_count >= 0 AND storage_count <= 20),
    unlocked_category_flags integer NOT NULL DEFAULT 7,
    active_preset_index smallint NOT NULL DEFAULT 0 CHECK (active_preset_index >= 0 AND active_preset_index < 5),
    preset_data bytea NOT NULL DEFAULT E'\\x000102030405060708090001020304050607080900010203040506070809'::bytea,
    storage_data bytea NOT NULL DEFAULT ''::bytea,
    updated_at timestamptz NOT NULL DEFAULT CURRENT_TIMESTAMP,
    CHECK (octet_length(preset_data) = preset_count * 10),
    CHECK (octet_length(storage_data) = storage_count * 12)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE account_anima_mastery TO cabal;
