-- EP42 roster: {u32 ID,u8 grade,u8 level}; familiarity: 16 x {u8 grade,u32 EXP}.
-- The old characters.mercenary_data blob is preserved, not reinterpreted.
CREATE TABLE IF NOT EXISTS character_mercenary_state (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    schema_version smallint NOT NULL DEFAULT 1 CHECK(schema_version=1),
    revision bigint NOT NULL CHECK(revision>=0),
    owned_count smallint NOT NULL CHECK(owned_count BETWEEN 0 AND 64),
    owned bytea NOT NULL CHECK(octet_length(owned)=6*owned_count),
    familiarity bytea NOT NULL CHECK(octet_length(familiarity)=80),
    updated_at timestamptz NOT NULL DEFAULT now()
);

CREATE OR REPLACE FUNCTION mercenary_state_commit(
    p_account integer,p_character integer,p_revision bigint,p_before bytea,p_after bytea,
    p_count integer,p_owned bytea,p_familiarity bytea
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE stored bytea; previous bigint; previous_count integer; i integer; j integer;
BEGIN
    IF p_account IS NULL OR p_character IS NULL OR p_revision IS NULL OR p_before IS NULL OR p_after IS NULL OR
       p_count IS NULL OR p_owned IS NULL OR p_familiarity IS NULL OR p_revision<0 OR p_revision=9223372036854775807 OR
       p_count NOT BETWEEN 0 AND 64 OR octet_length(p_owned)<>6*p_count OR octet_length(p_familiarity)<>80 OR
       octet_length(p_before)<4 OR octet_length(p_after)<>octet_length(p_before) THEN RETURN -1; END IF;
    FOR i IN 0..p_count-1 LOOP
        IF substring(p_owned FROM 6*i+1 FOR 4)=decode('00000000','hex') OR
           get_byte(p_owned,6*i+4) NOT BETWEEN 1 AND 5 OR get_byte(p_owned,6*i+5) NOT BETWEEN 1 AND 10 THEN RETURN -1; END IF;
        FOR j IN 0..i-1 LOOP
            IF substring(p_owned FROM 6*i+1 FOR 4)=substring(p_owned FROM 6*j+1 FOR 4) THEN RETURN -1; END IF;
        END LOOP;
    END LOOP;
    FOR i IN 0..15 LOOP IF get_byte(p_familiarity,5*i)>5 THEN RETURN -1; END IF; END LOOP;
    SELECT inventory_data INTO stored FROM characters WHERE id=p_character AND account_id=p_account FOR UPDATE;
    IF NOT FOUND OR stored IS DISTINCT FROM p_before THEN RETURN -1; END IF;
    SELECT revision,owned_count INTO previous,previous_count FROM character_mercenary_state WHERE character_id=p_character;
    previous:=COALESCE(previous,0);previous_count:=COALESCE(previous_count,0);
    IF previous<>p_revision OR p_count<previous_count OR p_count>previous_count+1 THEN RETURN -1; END IF;
    INSERT INTO character_mercenary_state(character_id,revision,owned_count,owned,familiarity)
    VALUES(p_character,previous+1,p_count,p_owned,p_familiarity)
    ON CONFLICT(character_id) DO UPDATE SET revision=EXCLUDED.revision,owned_count=EXCLUDED.owned_count,
        owned=EXCLUDED.owned,familiarity=EXCLUDED.familiarity,updated_at=now();
    UPDATE characters SET inventory_data=p_after WHERE id=p_character;
    RETURN previous+1;
END;
$$;
