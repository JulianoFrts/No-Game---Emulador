-- Versioned EP42 Stellar Force wire records (presets: 2x5x24B = 240B, buff_slots: 15x3B = 45B).
CREATE TABLE IF NOT EXISTS character_stellar_force (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    schema_version smallint NOT NULL DEFAULT 1 CHECK (schema_version = 1),
    revision bigint NOT NULL CHECK (revision >= 0),
    active_preset smallint NOT NULL DEFAULT 0 CHECK (active_preset BETWEEN 0 AND 1),
    presets bytea NOT NULL CHECK (octet_length(presets) = 240),
    buff_slots bytea NOT NULL CHECK (octet_length(buff_slots) = 45),
    updated_at timestamptz NOT NULL DEFAULT now()
);

CREATE OR REPLACE FUNCTION stellar_force_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea,
    p_active_preset integer, p_presets bytea, p_buff_slots bytea
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE stored bytea; previous bigint; next_revision bigint;
        i integer; slot_idx integer; opt_id integer; opt_grade integer;
BEGIN
    IF p_account IS NULL OR p_character IS NULL OR p_revision IS NULL OR
       p_before IS NULL OR p_after IS NULL OR p_active_preset IS NULL OR
       p_presets IS NULL OR p_buff_slots IS NULL OR p_revision < 0 OR
       p_revision = 9223372036854775807 OR p_active_preset NOT BETWEEN 0 AND 1 OR
       octet_length(p_presets) <> 240 OR octet_length(p_buff_slots) <> 45 OR
       octet_length(p_before) < 4 OR octet_length(p_after) <> octet_length(p_before)
    THEN RETURN -1; END IF;

    FOR i IN 0..14 LOOP
        slot_idx := get_byte(p_buff_slots, 3 * i);
        opt_id := get_byte(p_buff_slots, 3 * i + 1);
        opt_grade := get_byte(p_buff_slots, 3 * i + 2);
        IF slot_idx <> i OR opt_id NOT BETWEEN 0 AND 8 OR opt_grade NOT BETWEEN 0 AND 10 OR
           (opt_id = 0 AND opt_grade <> 0) OR (opt_id <> 0 AND opt_grade = 0)
        THEN RETURN -1; END IF;
    END LOOP;

    SELECT inventory_data INTO stored FROM characters WHERE id = p_character AND account_id = p_account FOR UPDATE;
    IF NOT FOUND OR stored IS DISTINCT FROM p_before THEN RETURN -1; END IF;

    SELECT revision INTO previous FROM character_stellar_force WHERE character_id = p_character;
    previous := COALESCE(previous, 0);
    IF previous <> p_revision THEN RETURN -1; END IF;

    next_revision := previous + 1;
    INSERT INTO character_stellar_force(character_id, revision, active_preset, presets, buff_slots)
    VALUES (p_character, next_revision, p_active_preset, p_presets, p_buff_slots)
    ON CONFLICT (character_id) DO UPDATE SET
        revision = EXCLUDED.revision,
        active_preset = EXCLUDED.active_preset,
        presets = EXCLUDED.presets,
        buff_slots = EXCLUDED.buff_slots,
        updated_at = now();

    UPDATE characters SET inventory_data = p_after WHERE id = p_character;
    RETURN next_revision;
END;
$$;

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE character_stellar_force TO cabal;
GRANT EXECUTE ON FUNCTION stellar_force_commit(integer, integer, bigint, bytea, bytea, integer, bytea, bytea) TO cabal;
