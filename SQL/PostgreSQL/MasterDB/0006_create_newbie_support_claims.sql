-- Rewards of the Newbie Support window already received by a character (one row per reward, claimed once).
CREATE TABLE IF NOT EXISTS newbie_support_claims (
    character_id integer NOT NULL,
    category smallint NOT NULL,
    cond1 smallint NOT NULL,
    cond2 smallint NOT NULL,
    reward_index smallint NOT NULL,
    claimed_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (character_id, category, cond1, cond2, reward_index)
);
