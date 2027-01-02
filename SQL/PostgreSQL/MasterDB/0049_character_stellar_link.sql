-- Versioned EP42 wire records, never a native C struct. Historical RNG rates
-- are configured separately and do not form part of this persistence format.
CREATE TABLE IF NOT EXISTS character_stellar_link (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    schema_version smallint NOT NULL DEFAULT 1 CHECK (schema_version = 1),
    revision bigint NOT NULL CHECK (revision >= 0),
    slot_count smallint NOT NULL CHECK (slot_count BETWEEN 0 AND 64),
    slots bytea NOT NULL CHECK (octet_length(slots) = 16 * slot_count),
    updated_at timestamptz NOT NULL DEFAULT now()
);

-- Must run only after earlier inventory DBSync requests have been acknowledged.
-- The character lock serializes the cost and the new result in one statement.
-- Returns -1 on a known conflict; SQL/connection errors must be treated as an
-- uncertain outcome, without saving the caller's old inventory over this row.
CREATE OR REPLACE FUNCTION stellar_link_commit(
    p_account integer, p_character integer, p_revision bigint,
    p_before bytea, p_after bytea, p_count integer, p_slots bytea
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE stored bytea; previous bigint; previous_count integer; next_revision bigint;
        i integer; j integer; group_id integer; line_id integer; slot_id integer;
BEGIN
    IF p_account IS NULL OR p_character IS NULL OR p_revision IS NULL OR p_before IS NULL OR
       p_after IS NULL OR p_count IS NULL OR p_slots IS NULL OR p_revision < 0 OR
       p_revision = 9223372036854775807 OR p_count NOT BETWEEN 1 AND 64 OR
       octet_length(p_slots) <> 16*p_count OR octet_length(p_before) < 4 OR
       octet_length(p_after) <> octet_length(p_before) THEN RETURN -1; END IF;
    FOR i IN 0..p_count-1 LOOP
        group_id := get_byte(p_slots,16*i); line_id := get_byte(p_slots,16*i+1); slot_id := get_byte(p_slots,16*i+2);
        IF group_id <> 1 OR line_id NOT BETWEEN 1 AND 5 OR slot_id >= 2*line_id+2 OR
           get_byte(p_slots,16*i+3) NOT BETWEEN 1 AND 5 OR
           substring(p_slots FROM 16*i+5 FOR 4) = decode('00000000','hex') OR
           get_byte(p_slots,16*i+11) >= 128 OR
           substring(p_slots FROM 16*i+13 FOR 4) NOT IN (decode('01000000','hex'),decode('02000000','hex'))
           THEN RETURN -1; END IF;
        FOR j IN 0..i-1 LOOP
            IF substring(p_slots FROM 16*j+1 FOR 3)=substring(p_slots FROM 16*i+1 FOR 3) THEN RETURN -1; END IF;
        END LOOP;
    END LOOP;
    SELECT inventory_data INTO stored FROM characters WHERE id=p_character AND account_id=p_account FOR UPDATE;
    IF NOT FOUND OR stored IS DISTINCT FROM p_before THEN RETURN -1; END IF;
    SELECT revision,slot_count INTO previous,previous_count FROM character_stellar_link WHERE character_id=p_character;
    previous := COALESCE(previous,0); previous_count := COALESCE(previous_count,0);
    IF previous <> p_revision OR p_count < previous_count OR p_count > previous_count+1 THEN RETURN -1; END IF;
    next_revision := previous+1;
    INSERT INTO character_stellar_link(character_id,revision,slot_count,slots)
    VALUES (p_character,next_revision,p_count,p_slots)
    ON CONFLICT(character_id) DO UPDATE SET revision=EXCLUDED.revision, slot_count=EXCLUDED.slot_count,
        slots=EXCLUDED.slots,updated_at=now();
    UPDATE characters SET inventory_data=p_after WHERE id=p_character;
    RETURN next_revision;
END;
$$;
