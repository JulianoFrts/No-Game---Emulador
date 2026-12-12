-- New activations are character-specific. Legacy account rows retain their original expiry.
CREATE TABLE IF NOT EXISTS character_blessing_beads (
    character_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    bead_id integer NOT NULL CHECK (bead_id BETWEEN 1 AND 255),
    item_id bigint NOT NULL CHECK (item_id BETWEEN 1 AND 4294967295),
    effect_type integer NOT NULL,
    percent integer NOT NULL,
    started_at bigint NOT NULL CHECK (started_at >= 0),
    expired_at bigint NOT NULL CHECK (expired_at >= 0),
    removed boolean NOT NULL DEFAULT false,
    inherited_expired_at bigint,
    PRIMARY KEY (character_id, bead_id)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON character_blessing_beads TO cabal;

CREATE OR REPLACE FUNCTION effective_blessing_beads(p_account integer, p_character integer)
RETURNS TABLE (bead_id integer, item_id bigint, effect_type integer, percent integer,
               started_at bigint, expired_at bigint, scope text)
LANGUAGE sql STABLE AS $$
    WITH owner AS (
        SELECT id FROM characters WHERE id = p_character AND account_id = p_account
    ), overrides AS (
        SELECT b.* FROM character_blessing_beads b JOIN owner o ON o.id = b.character_id
    )
    SELECT b.bead_id, b.item_id, b.effect_type, b.percent, b.started_at, b.expired_at, 'character'::text
      FROM overrides b WHERE NOT b.removed
    UNION ALL
    SELECT a.bead_id, a.item_id, a.effect_type, a.percent, a.started_at, a.expired_at, 'legacy'::text
      FROM account_blessing_beads a
     WHERE a.account_id = p_account AND EXISTS (SELECT 1 FROM owner)
       AND NOT EXISTS (
           SELECT 1 FROM overrides b WHERE b.bead_id = a.bead_id
           AND (NOT b.removed OR b.inherited_expired_at = a.expired_at)
       );
$$;

REVOKE ALL ON FUNCTION effective_blessing_beads(integer, integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION effective_blessing_beads(integer, integer) TO cabal;

CREATE OR REPLACE FUNCTION blessing_bead_use_item(
    p_account integer, p_character integer, p_slot integer,
    p_before bytea, p_after bytea, p_request uuid
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    receipt blessing_bead_use_receipt%ROWTYPE;
    config blessing_bead_catalog%ROWTYPE;
    active_bead record;
    v_started bigint;
    stored bytea; expected bytea; result jsonb;
    n bigint; v_item_id bigint; seconds bigint; at_index integer := -1;
    i integer; off integer; logical_slot integer; seen integer[] := ARRAY[]::integer[];
    v_now bigint; v_base bigint; v_expired bigint;
    duration_idx integer;
    -- Minutes corresponding to duration indexes 0..31
    k_minutes integer[] := ARRAY[0, 60, 120, 180, 240, 300, 360, 600, 720, 1440, 4320, 7200, 10080, 14400, 20160, 21600, 28800, 43200, 64800, 86400, 129600, 144000, 172800, 259200, 388800, 525600, 3, 30, 90, 10, 0, 0];
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_character IS NULL OR p_character <= 0 OR
       p_slot IS NULL OR p_slot NOT BETWEEN 0 AND 511 OR p_request IS NULL OR
       p_before IS NULL OR p_after IS NULL OR octet_length(p_before) <> 15364 OR octet_length(p_after) <> 15364 THEN
        RAISE EXCEPTION 'Invalid Blessing Bead item request';
    END IF;

    -- Advisory lock serializes activation per account
    PERFORM pg_advisory_xact_lock(1347568974, p_account);

    -- Check idempotency
    SELECT * INTO receipt FROM blessing_bead_use_receipt WHERE account_id = p_account AND request_id = p_request;
    IF FOUND THEN
        IF receipt.character_id <> p_character OR receipt.slot_index <> p_slot OR
           receipt.inventory_before <> p_before OR receipt.inventory_after <> p_after THEN
            RAISE EXCEPTION 'Blessing Bead item request reused';
        END IF;
        RETURN receipt.result;
    END IF;

    -- Validate stored inventory
    SELECT inventory_data INTO stored FROM characters WHERE id = p_character AND account_id = p_account FOR UPDATE;
    IF NOT FOUND OR stored IS NULL OR octet_length(stored) <> 15364 THEN
        RAISE EXCEPTION 'Stale Blessing Bead inventory' USING ERRCODE = '40001';
    END IF;

    n := get_byte(p_before, 0)::bigint + get_byte(p_before, 1)::bigint * 256 +
         get_byte(p_before, 2)::bigint * 65536 + get_byte(p_before, 3)::bigint * 16777216;
    IF n NOT BETWEEN 1 AND 512 THEN RAISE EXCEPTION 'Invalid inventory count'; END IF;

    -- Compaction leaves bytes after the last live slot. Compare the count and
    -- every live slot under the row lock; trailing bytes are not inventory.
    IF substring(stored from 1 for 4 + n::integer * 30) IS DISTINCT FROM
       substring(p_before from 1 for 4 + n::integer * 30) THEN
        RAISE EXCEPTION 'Stale Blessing Bead inventory' USING ERRCODE = '40001';
    END IF;

    FOR i IN 0..n::integer - 1 LOOP
        off := 4 + i * 30;
        logical_slot := get_byte(p_before, off + 24) + 256 * get_byte(p_before, off + 25);
        IF logical_slot > 511 OR logical_slot = ANY(seen) THEN RAISE EXCEPTION 'Invalid inventory slot'; END IF;
        seen := array_append(seen, logical_slot);
        IF logical_slot = p_slot THEN at_index := i; END IF;
    END LOOP;
    IF at_index < 0 THEN RAISE EXCEPTION 'Blessing Bead item absent'; END IF;

    off := 4 + at_index * 30;
    v_item_id := (get_byte(p_before, off)::bigint + get_byte(p_before, off + 1)::bigint * 256 +
                  get_byte(p_before, off + 2)::bigint * 65536 + get_byte(p_before, off + 3)::bigint * 16777216)
                 & ('xFFE40FFF'::bit(32)::bigint);

    SELECT * INTO config FROM blessing_bead_catalog WHERE item_id = v_item_id AND active FOR SHARE;
    IF NOT FOUND THEN RAISE EXCEPTION 'Blessing Bead item not configured'; END IF;

    -- Extract duration: first check ItemDuration (bytes off+26..29), DurationIndex is bits 27..31 (byte off+29 >> 3)
    duration_idx := (get_byte(p_before, off + 29) >> 3) & 31;
    seconds := 0;
    IF duration_idx > 0 AND duration_idx <= 29 THEN
        seconds := (k_minutes[duration_idx + 1])::bigint * 60;
    END IF;

    -- If ItemDuration is not set, check ItemOptions (bytes off+16..19)
    IF seconds = 0 THEN
        seconds := get_byte(p_before, off + 16)::bigint + get_byte(p_before, off + 17)::bigint * 256 +
                   get_byte(p_before, off + 18)::bigint * 65536 + get_byte(p_before, off + 19)::bigint * 16777216;
    END IF;

    -- Fallback to catalog default duration
    IF seconds = 0 THEN seconds := config.default_duration_seconds; END IF;
    IF seconds NOT BETWEEN 180 AND 31536000 THEN seconds := config.default_duration_seconds; END IF;

    -- Match RTInventoryClearSlot exactly: compact and shift
    expected := p_before;
    IF at_index < n - 1 THEN
        expected := overlay(expected placing substring(p_before from off + 31 for (n::integer - at_index - 1) * 30)
            from off + 1 for (n::integer - at_index - 1) * 30);
    END IF;
    expected := set_byte(set_byte(set_byte(set_byte(expected, 0, ((n - 1) & 255)::integer), 1, ((n - 1) >> 8)::integer), 2, 0), 3, 0);
    IF expected <> p_after THEN RAISE EXCEPTION 'Invalid Blessing Bead consumption'; END IF;

    v_now := unix_timestamp(clock_timestamp());

    -- Existing account activations remain readable. A renewal from this
    -- character extends its effective expiry without changing anyone else's.
    SELECT * INTO active_bead
        FROM effective_blessing_beads(p_account, p_character)
        WHERE bead_id = config.bead_id;

    v_started := CASE WHEN FOUND AND active_bead.expired_at > v_now
        THEN active_bead.started_at ELSE v_now END;
    v_base := CASE WHEN FOUND THEN greatest(v_now, active_bead.expired_at) ELSE v_now END;
    IF v_base > 9223372036854775807::bigint - seconds THEN
        RAISE EXCEPTION 'Blessing Bead expiration overflow';
    END IF;
    v_expired := v_base + seconds;

    INSERT INTO character_blessing_beads
        (character_id, bead_id, item_id, effect_type, percent, started_at, expired_at)
    VALUES (p_character, config.bead_id, v_item_id, config.effect_type, config.percent, v_started, v_expired)
    ON CONFLICT (character_id, bead_id) DO UPDATE
    SET item_id = EXCLUDED.item_id, effect_type = EXCLUDED.effect_type, percent = EXCLUDED.percent,
        started_at = EXCLUDED.started_at, expired_at = EXCLUDED.expired_at,
        removed = false, inherited_expired_at = NULL;

    -- Consume item from character inventory
    UPDATE characters SET inventory_data = p_after WHERE id = p_character AND account_id = p_account;

    result := jsonb_build_object(
        'account_id', p_account,
        'bead_id', config.bead_id,
        'item_id', v_item_id,
        'effect_type', config.effect_type,
        'percent', config.percent,
        'started_at', v_started,
        'expired_at', v_expired
    );

    INSERT INTO blessing_bead_use_receipt VALUES(p_account, p_request, p_character, p_slot, p_before, p_after, result);
    RETURN result;
END $$;

