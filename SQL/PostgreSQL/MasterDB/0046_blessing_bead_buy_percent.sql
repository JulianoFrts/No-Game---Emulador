-- Compra de Perola com percentual escolhido na Customizacao (seletor 30..200%, S2C 2644 lista 3): o percentual comprado substitui o
-- do item do catalogo. p_percent NULL ou 0 mantem o do catalogo (Superior/Extra/Suprema/Extrema nao tem percentual).
CREATE OR REPLACE FUNCTION blessing_bead_buy(p_account integer, p_item bigint, p_seconds bigint, p_percent integer)
RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    config blessing_bead_catalog%ROWTYPE;
    active_bead account_blessing_beads%ROWTYPE;
    v_now bigint; v_expired bigint; v_percent integer;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_item IS NULL OR p_seconds IS NULL OR p_seconds NOT BETWEEN 60 AND 31536000 OR
       (p_percent IS NOT NULL AND p_percent NOT BETWEEN 0 AND 1000) THEN
        RAISE EXCEPTION 'Invalid Blessing Bead purchase';
    END IF;
    PERFORM pg_advisory_xact_lock(1347568974, p_account);

    SELECT * INTO config FROM blessing_bead_catalog WHERE item_id = p_item AND active FOR SHARE;
    IF NOT FOUND THEN RAISE EXCEPTION 'Blessing Bead item not configured'; END IF;
    v_percent := CASE WHEN coalesce(p_percent, 0) > 0 THEN p_percent ELSE config.percent END;

    v_now := unix_timestamp();
    SELECT * INTO active_bead FROM account_blessing_beads WHERE account_id = p_account AND bead_id = config.bead_id FOR UPDATE;
    IF FOUND THEN
        v_expired := greatest(v_now, active_bead.expired_at) + p_seconds;
        UPDATE account_blessing_beads
            SET expired_at = v_expired, item_id = p_item, percent = v_percent, effect_type = config.effect_type
            WHERE account_id = p_account AND bead_id = config.bead_id
            RETURNING * INTO active_bead;
    ELSE
        v_expired := v_now + p_seconds;
        INSERT INTO account_blessing_beads (account_id, bead_id, item_id, effect_type, percent, started_at, expired_at)
            VALUES (p_account, config.bead_id, p_item, config.effect_type, v_percent, v_now, v_expired)
            RETURNING * INTO active_bead;
    END IF;

    RETURN jsonb_build_object('bead_id', config.bead_id, 'item_id', p_item, 'expired_at', active_bead.expired_at, 'percent', v_percent);
END $$;

REVOKE ALL ON FUNCTION blessing_bead_buy(integer, bigint, bigint, integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION blessing_bead_buy(integer, bigint, bigint, integer) TO cabal;
