-- BP (Battle Points) per account via Guild Representative Character, and Guild Treasure grade state per guild.
CREATE TABLE IF NOT EXISTS account_guild_representative (
    account_id INTEGER PRIMARY KEY REFERENCES accounts(account_id) ON DELETE CASCADE,
    character_id INTEGER NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    guild_id INTEGER NOT NULL REFERENCES guilds(id) ON DELETE CASCADE,
    current_bp INTEGER NOT NULL DEFAULT 10000 CHECK (current_bp BETWEEN 0 AND 10000),
    bp_updated_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (bp_updated_at >= 0),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS idx_account_guild_rep_character ON account_guild_representative(character_id);
CREATE INDEX IF NOT EXISTS idx_account_guild_rep_guild ON account_guild_representative(guild_id);

CREATE TABLE IF NOT EXISTS guild_treasure_state (
    guild_id INTEGER PRIMARY KEY REFERENCES guilds(id) ON DELETE CASCADE,
    grade INTEGER NOT NULL DEFAULT 1 CHECK (grade BETWEEN 1 AND 30),
    treasure_exp BIGINT NOT NULL DEFAULT 0 CHECK (treasure_exp >= 0),
    gold_box_points INTEGER NOT NULL DEFAULT 0 CHECK (gold_box_points >= 0),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE account_guild_representative TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE guild_treasure_state TO cabal;
