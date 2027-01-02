CREATE TABLE IF NOT EXISTS character_special_box (
    character_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    box_index smallint NOT NULL CHECK (box_index BETWEEN 0 AND 5),
    received_count integer NOT NULL DEFAULT 0 CHECK (received_count >= 0),
    reset_count integer NOT NULL DEFAULT 0 CHECK (reset_count >= 0),
    elapsed_seconds bigint NOT NULL DEFAULT 0 CHECK (elapsed_seconds >= 0),
    total_seconds bigint NOT NULL DEFAULT 0 CHECK (total_seconds >= 0),
    rolled boolean NOT NULL DEFAULT false,
    reward_item bigint NOT NULL DEFAULT 0,
    reward_options bigint NOT NULL DEFAULT 0,
    reward_duration bigint NOT NULL DEFAULT 0,
    play_date date NOT NULL DEFAULT (CURRENT_TIMESTAMP AT TIME ZONE 'America/Sao_Paulo')::date,
    PRIMARY KEY (character_id, box_index)
);

CREATE TABLE IF NOT EXISTS character_special_box_points (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    points integer NOT NULL DEFAULT 0 CHECK (points BETWEEN 0 AND 10000)
);
