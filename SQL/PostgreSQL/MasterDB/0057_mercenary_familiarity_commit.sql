-- Intimidade dos Mercenarios (EP42): grava so os 16 grupos {u8 grau,u32 EXP}, sem tocar no inventario.
-- Exige o mesmo dono, a mesma revisao e o mesmo elenco salvos (o elenco so muda por mercenary_state_commit).
CREATE OR REPLACE FUNCTION mercenary_familiarity_commit(
    p_account integer,p_character integer,p_revision bigint,p_owned bytea,p_familiarity bytea
) RETURNS bigint LANGUAGE plpgsql AS $$
DECLARE previous bigint; stored bytea; i integer;
BEGIN
    IF p_account IS NULL OR p_character IS NULL OR p_revision IS NULL OR p_owned IS NULL OR p_familiarity IS NULL OR
       p_revision<0 OR p_revision=9223372036854775807 OR octet_length(p_familiarity)<>80 THEN RETURN -1; END IF;
    FOR i IN 0..15 LOOP IF get_byte(p_familiarity,5*i)>5 THEN RETURN -1; END IF; END LOOP;
    PERFORM 1 FROM characters WHERE id=p_character AND account_id=p_account FOR UPDATE;
    IF NOT FOUND THEN RETURN -1; END IF;
    SELECT revision,owned INTO previous,stored FROM character_mercenary_state WHERE character_id=p_character FOR UPDATE;
    IF NOT FOUND OR previous<>p_revision OR stored IS DISTINCT FROM p_owned THEN RETURN -1; END IF;
    UPDATE character_mercenary_state SET revision=previous+1,familiarity=p_familiarity,updated_at=now() WHERE character_id=p_character;
    RETURN previous+1;
END;
$$;
