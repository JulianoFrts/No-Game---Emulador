-- Compra de Perola por personagem (17/11). O painel remove Perolas gravando em character_blessing_beads (removed = true,
-- inherited_expired_at = vencimento da conta naquele momento); effective_blessing_beads esconde a da conta enquanto esse vencimento
-- nao mudar. A compra antiga (0045/0046) estendia account_blessing_beads: a remocao deixava de valer e a Perola removida voltava com
-- o prazo somado. Agora a compra grava no personagem: parte do vencimento efetivo dele (ou de agora, se estiver removida/vencida).
CREATE OR REPLACE FUNCTION blessing_bead_buy(p_account integer, p_character integer, p_item bigint, p_seconds bigint, p_percent integer)
RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    config blessing_bead_catalog%ROWTYPE;
    v_now bigint; v_base bigint; v_started bigint; v_expired bigint; v_percent integer; v_account_expired bigint;
    current_bead record;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_character IS NULL OR p_character <= 0 OR p_item IS NULL OR p_seconds IS NULL OR
       p_seconds NOT BETWEEN 60 AND 31536000 OR (p_percent IS NOT NULL AND p_percent NOT BETWEEN 0 AND 1000) THEN
        RAISE EXCEPTION 'Invalid Blessing Bead purchase';
    END IF;
    PERFORM pg_advisory_xact_lock(1347568974, p_account);
    IF NOT EXISTS (SELECT 1 FROM characters WHERE id = p_character AND account_id = p_account) THEN
        RAISE EXCEPTION 'Blessing Bead character not owned';
    END IF;

    SELECT * INTO config FROM blessing_bead_catalog WHERE item_id = p_item AND active FOR SHARE;
    IF NOT FOUND THEN RAISE EXCEPTION 'Blessing Bead item not configured'; END IF;
    v_percent := CASE WHEN coalesce(p_percent, 0) > 0 THEN p_percent ELSE config.percent END;

    v_now := unix_timestamp();
    SELECT * INTO current_bead FROM effective_blessing_beads(p_account, p_character) e
        WHERE e.bead_id = config.bead_id AND e.expired_at > v_now ORDER BY e.expired_at DESC LIMIT 1;
    IF FOUND THEN
        v_base := current_bead.expired_at; v_started := current_bead.started_at;
    ELSE
        v_base := v_now; v_started := v_now;
    END IF;
    v_expired := v_base + p_seconds;
    SELECT a.expired_at INTO v_account_expired FROM account_blessing_beads a WHERE a.account_id = p_account AND a.bead_id = config.bead_id;

    INSERT INTO character_blessing_beads
        (character_id, bead_id, item_id, effect_type, percent, started_at, expired_at, removed, inherited_expired_at)
        VALUES (p_character, config.bead_id, p_item, config.effect_type, v_percent, v_started, v_expired, false, v_account_expired)
        ON CONFLICT (character_id, bead_id) DO UPDATE SET
            item_id = EXCLUDED.item_id, effect_type = EXCLUDED.effect_type, percent = EXCLUDED.percent,
            started_at = EXCLUDED.started_at, expired_at = EXCLUDED.expired_at, removed = false,
            inherited_expired_at = EXCLUDED.inherited_expired_at;

    RETURN jsonb_build_object('bead_id', config.bead_id, 'item_id', p_item, 'expired_at', v_expired, 'percent', v_percent);
END $$;

REVOKE ALL ON FUNCTION blessing_bead_buy(integer, integer, bigint, bigint, integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION blessing_bead_buy(integer, integer, bigint, bigint, integer) TO cabal;
GRANT SELECT, INSERT, UPDATE ON character_blessing_beads TO cabal;
