-- EP30+ Special Dungeon Systems: Challenge Dungeon, Boss Arena, Guild Dungeon, and Solo Raid
CREATE TABLE IF NOT EXISTS character_challenge_dungeon (
    character_id INTEGER PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    season_id INTEGER NOT NULL DEFAULT 1,
    best_stage INTEGER NOT NULL DEFAULT 0,
    best_score BIGINT NOT NULL DEFAULT 0,
    current_stage INTEGER NOT NULL DEFAULT 0,
    current_score BIGINT NOT NULL DEFAULT 0,
    daily_entries INTEGER NOT NULL DEFAULT 0,
    last_entry_at BIGINT NOT NULL DEFAULT 0,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS character_boss_arena (
    character_id INTEGER PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    season_id INTEGER NOT NULL DEFAULT 1,
    daily_entries INTEGER NOT NULL DEFAULT 0,
    last_entry_at BIGINT NOT NULL DEFAULT 0,
    best_score BIGINT NOT NULL DEFAULT 0,
    today_best_score BIGINT NOT NULL DEFAULT 0,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS guild_dungeon_state (
    guild_id INTEGER PRIMARY KEY,
    difficulty INTEGER NOT NULL DEFAULT 1,
    boost_step INTEGER NOT NULL DEFAULT 0,
    current_score BIGINT NOT NULL DEFAULT 0,
    best_score BIGINT NOT NULL DEFAULT 0,
    last_run_at BIGINT NOT NULL DEFAULT 0,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS character_solo_raid (
    character_id INTEGER PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    raid_id INTEGER NOT NULL DEFAULT 4386,
    stage_reached INTEGER NOT NULL DEFAULT 0,
    best_clear_time INTEGER NOT NULL DEFAULT 0,
    daily_clears INTEGER NOT NULL DEFAULT 0,
    last_clear_at BIGINT NOT NULL DEFAULT 0,
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE character_challenge_dungeon TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE character_boss_arena TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE guild_dungeon_state TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE character_solo_raid TO cabal;
