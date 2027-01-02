CREATE TABLE IF NOT EXISTS dungeon_daily_completions (
    run_id uuid PRIMARY KEY,
    character_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    dungeon_id integer NOT NULL CHECK (dungeon_id > 0),
    play_date date NOT NULL,
    elapsed_seconds integer NOT NULL CHECK (elapsed_seconds >= 0)
);

CREATE INDEX IF NOT EXISTS dungeon_daily_completions_character_day
    ON dungeon_daily_completions(character_id, dungeon_id, play_date);

CREATE OR REPLACE FUNCTION dungeon_daily_completed(p_character integer, p_dungeon integer)
RETURNS integer LANGUAGE sql STABLE AS $$
    SELECT count(*)::integer FROM dungeon_daily_completions
    WHERE character_id = p_character AND dungeon_id = p_dungeon
      AND play_date = (CURRENT_TIMESTAMP AT TIME ZONE 'America/Sao_Paulo')::date;
$$;

CREATE OR REPLACE FUNCTION dungeon_daily_finish(p_run uuid, p_character integer, p_dungeon integer, p_elapsed integer)
RETURNS integer LANGUAGE plpgsql AS $$
DECLARE
    v_date date := (clock_timestamp() AT TIME ZONE 'America/Sao_Paulo')::date;
    v_previous date;
    v_count integer;
BEGIN
    PERFORM pg_advisory_xact_lock(p_character, p_dungeon);
    SELECT play_date INTO v_previous FROM dungeon_daily_completions
    WHERE run_id = p_run AND character_id = p_character AND dungeon_id = p_dungeon;
    IF FOUND THEN
        SELECT count(*)::integer INTO v_count FROM dungeon_daily_completions
        WHERE character_id = p_character AND dungeon_id = p_dungeon AND play_date = v_previous;
        RETURN v_count;
    END IF;
    SELECT count(*)::integer INTO v_count FROM dungeon_daily_completions
    WHERE character_id = p_character AND dungeon_id = p_dungeon AND play_date = v_date;
    IF v_count >= 99 THEN RETURN -1; END IF;
    INSERT INTO dungeon_daily_completions VALUES (p_run, p_character, p_dungeon, v_date, p_elapsed);
    RETURN v_count + 1;
END;
$$;

GRANT SELECT, INSERT ON dungeon_daily_completions TO cabal;
GRANT EXECUTE ON FUNCTION dungeon_daily_completed(integer, integer),
    dungeon_daily_finish(uuid, integer, integer, integer) TO cabal;
