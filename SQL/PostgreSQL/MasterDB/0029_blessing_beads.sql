-- Blessing Beads (Type 38) Catalog, Persistence and Activation Function
CREATE TABLE IF NOT EXISTS blessing_bead_catalog (
    item_id bigint PRIMARY KEY CHECK(item_id BETWEEN 1 AND 4294967295),
    bead_id integer NOT NULL CHECK(bead_id BETWEEN 1 AND 255),
    name text NOT NULL,
    effect_type integer NOT NULL DEFAULT 0,
    percent integer NOT NULL DEFAULT 0,
    default_duration_seconds bigint NOT NULL DEFAULT 2592000 CHECK(default_duration_seconds BETWEEN 180 AND 31536000),
    active boolean NOT NULL DEFAULT true
);

CREATE TABLE IF NOT EXISTS account_blessing_beads (
    account_id integer NOT NULL,
    bead_id integer NOT NULL,
    item_id bigint NOT NULL,
    effect_type integer NOT NULL DEFAULT 0,
    percent integer NOT NULL DEFAULT 0,
    started_at bigint NOT NULL,
    expired_at bigint NOT NULL,
    PRIMARY KEY(account_id, bead_id)
);

CREATE TABLE IF NOT EXISTS blessing_bead_use_receipt (
    account_id integer NOT NULL,
    request_id uuid NOT NULL,
    character_id integer NOT NULL,
    slot_index integer NOT NULL,
    inventory_before bytea NOT NULL,
    inventory_after bytea NOT NULL,
    result jsonb NOT NULL,
    PRIMARY KEY(account_id, request_id)
);

-- Seed Catalog
INSERT INTO blessing_bead_catalog (item_id, bead_id, name, effect_type, percent, default_duration_seconds, active) VALUES
(915, 1, 'Pérola Abençoada - Armazém', 10, 0, 2592000, true),
(916, 2, 'Pérola Abençoada - EXP (10%)', 1, 10, 2592000, true),
(917, 3, 'Pérola Abençoada - EXP (25%)', 1, 25, 2592000, true),
(918, 4, 'Pérola Abençoada - EXP Técnica (10%)', 2, 10, 2592000, true),
(919, 5, 'Pérola Abençoada - EXP Técnica (25%)', 2, 25, 2592000, true),
(920, 6, 'Pérola Abençoada - Taxa de Drop (50%)', 3, 50, 2592000, true),
(921, 7, 'Pérola Abençoada - Taxa de Drop (100%)', 3, 100, 2592000, true),
(1382, 8, 'Pérola Abençoada - Extra', 17, 0, 2592000, true),
(1389, 9, 'Pérola Abençoada - Wexp (25%)', 5, 25, 2592000, true),
(1440, 10, 'Pérola Abençoada - EXP Técnica +50%', 2, 50, 2592000, true),
(1510, 11, 'Pérola Abençoada - EXP Pet(100%)', 7, 100, 2592000, true),
(1568, 12, 'Sócio VIP da Yekaterina', 13, 0, 2592000, true),
(1706, 13, 'Pérola Abençoada - AXP (25%)', 6, 25, 2592000, true),
(1717, 14, 'Pérola  Abençoada - EXP (30%)', 1, 30, 2592000, true),
(1718, 15, 'Pérola Abençoada - Aumento de EXP de Técnica (100%)', 2, 100, 2592000, true),
(1719, 16, 'Pérola  Abençoada - Aumento de Wexp (50%)', 5, 50, 2592000, true),
(1731, 17, 'Pérola Abençoada - XP (40%)', 1, 40, 2592000, true),
(1732, 18, 'Pérola Abençoada - Técnica XP (40%)', 2, 40, 2592000, true),
(1844, 19, 'Pérola Abençoada - Fantoche', 0, 0, 2592000, true),
(1845, 20, 'Pérola Abençoada - Ponto T (100%)', 0, 100, 2592000, true),
(1846, 21, 'Pérola Abençoada - Wexp (10%)', 5, 10, 2592000, true),
(2151, 17, 'Pérola Abençoada - EXP (40%)', 1, 40, 2592000, true),
(2152, 18, 'Pérola Abençoada - EXP Técnica (40%)', 2, 40, 2592000, true),
(2194, 22, 'Pérola Abençoada - Aumento EXP (50%)', 1, 50, 2592000, true),
(2195, 23, 'Pérola Abençoada - Aumento EXP (100%)', 1, 100, 2592000, true),
(2196, 24, 'Pérola Abençoada - Aumento do Slot de Pedidos de Criação (8)', 16, 0, 2592000, true),
(2197, 25, 'Pérola Abençoada - Aumento Taxa Bomba Alzes (100%)', 4, 100, 2592000, true),
(2199, 26, 'Pérola Abençoada - Aumento EXP (80%)', 1, 80, 2592000, true),
(2200, 27, 'Pérola Abençoada - AXP (40%)', 6, 40, 2592000, true),
(2201, 28, 'Pérola Abençoada - AXP (80%)', 6, 80, 2592000, true),
(2310, 29, 'Pérola Abençoada - EXP Tec +200%', 2, 200, 2592000, true),
(2319, 30, 'Pérola Abençoada - Extra', 17, 0, 2592000, true),
(2346, 33, 'Extensor de Slot de Pet', 15, 0, 2592000, true),
(2357, 31, 'Sócio GOLD de Dona Yekaterina', 13, 0, 2592000, true),
(2370, 32, 'Pérola Abençoada - Torre dos Mortos 1SS', 0, 0, 2592000, true),
(2405, 1, 'Não Usado', 0, 0, 2592000, true),
(2406, 1, 'Não Usado', 0, 0, 2592000, true),
(2407, 36, 'Pérola Abençoada - EXP (150%)', 1, 150, 2592000, true),
(2408, 37, 'Pérola Abençoada - EXP (200%)', 1, 200, 2592000, true),
(2409, 38, 'Pérola Abençoada - EXP Tec (150%)', 2, 150, 2592000, true),
(2410, 39, 'Pérola Abençoada - WEXP (75%)', 5, 75, 2592000, true),
(2411, 40, 'Pérola Abençoada - WEXP (100%)', 5, 100, 2592000, true),
(2412, 41, 'Pérola Abençoada - AXP (100%)', 6, 100, 2592000, true),
(2413, 42, 'Pérola Abençoada - AXP (200%)', 6, 200, 2592000, true),
(2414, 43, 'Pérola Abençoada - Pet EXP (200%)', 7, 200, 2592000, true),
(2415, 44, 'Pérola Abençoada - Pet EXP (300%)', 7, 300, 2592000, true),
(2591, 45, 'Pérola Abençoada - Extra', 17, 0, 2592000, true),
(2601, 46, 'Pérola Abençoada - Aumento AXP (10%)', 6, 10, 2592000, true),
(2602, 47, 'Pérola Abençoada - Aumento AXP (50%)', 6, 50, 2592000, true),
(2603, 48, 'Pérola Abençoada - Aumento AXP (75%)', 6, 75, 2592000, true),
(3331, 49, 'Pérola Abençoada - Teleporte GPS', 12, 0, 2592000, true),
(3332, 50, 'Afilização á Yekaterina', 13, 0, 2592000, true),
(3333, 51, 'Pérola Abençoada - Armazém (5 vezes)', 10, 0, 2592000, true),
(3334, 52, 'Pérola Abençoada - Armazém (6 vezes)', 10, 0, 2592000, true),
(3335, 53, 'Pérola Abençoada - Armazém (7 vezes)', 10, 0, 2592000, true),
(3336, 54, 'Pérola Abençoada - Armazém (8 vezes)', 10, 0, 2592000, true),
(3351, 1, 'Não Usado', 0, 0, 2592000, true),
(3442, 60, 'Pérola Abençoada - Inventário Especial', 14, 0, 2592000, true),
(33554651, 55, 'Pérola Abençoada - Suprema', 17, 0, 2592000, true),
(33554652, 56, 'Pérola Abençoada - Extrema', 17, 0, 2592000, true),
(33555053, 61, 'Pérola Abençoada - WEXP (200%)', 5, 200, 2592000, true),
(33555261, 62, 'Pérola Abençoada - Taxa de Drop de Caixa aumentada (100%)', 8, 100, 2592000, true),
(33555262, 63, 'Pérola Abençoada - Taxa de Drop de Caixa aumentada (200%)', 8, 200, 2592000, true),
(33555263, 64, 'Pérola Abençoada - Taxa de Drop de Caixa aumentada (300%)', 8, 300, 2592000, true),
(33555379, 65, 'Pérola Abençoada - Superior', 17, 0, 2592000, true),
(33555980, 66, 'Pérola Abençoada - Pet EXP (1000%)', 7, 1000, 2592000, true),
(33555981, 67, 'Sócio Vermelho de Dona Yekaterina', 13, 0, 2592000, true),
(33556125, 68, 'Pérola Abençoada - Armazém de Fantasia (No. 2)', 11, 0, 2592000, true),
(33556126, 69, 'Pérola Abençoada - Armazém de Fantasia (No. 3)', 11, 0, 2592000, true),
(33556127, 70, 'Pérola Abençoada - Armazém de Fantasia (No. 4)', 11, 0, 2592000, true),
(33556129, 71, 'Pérola Abençoada - Armazém de Fantasia', 11, 0, 2592000, true),
(33556161, 72, 'Sócio Especial da Yekaterina', 13, 0, 2592000, true),
(33556372, 73, 'Pérola Abençoada - Asa Arcana EXP (200%)', 9, 200, 2592000, true),
(33556373, 74, 'Pérola Abençoada - Asa Arcana EXP (1000%)', 9, 1000, 2592000, true),
(33557692, 75, 'Pérola Abençoada - EXP (1000%)', 1, 1000, 2592000, true),
(33557693, 76, 'Pérola Abençoada - Téc EXP (1000%)', 2, 1000, 2592000, true),
(33557694, 77, 'Pérola Abençoada - WExp (1000%)', 5, 1000, 2592000, true),
(33557695, 78, 'Pérola Abençoada - AXP (1000%)', 6, 1000, 2592000, true),
(33557696, 79, 'Pérola Abençoada - Taxa de Drop de Caixa (1000%)', 8, 1000, 2592000, true),
(67109358, 80, 'Pérola Abençoada - EXP (400%) (TH)', 1, 400, 2592000, true),
(67109359, 81, 'Pérola Abençoada - EXP (600%) (TH)', 1, 600, 2592000, true),
(67109360, 82, 'Pérola Abençoada - EXP (800%) (TH)', 1, 800, 2592000, true),
(67109361, 83, 'Pérola Abençoada - AXP (400%) (TH)', 6, 400, 2592000, true),
(67109362, 84, 'Pérola Abençoada - AXP (600%) (TH)', 6, 600, 2592000, true),
(67109363, 85, 'Pérola Abençoada - AXP (800%) (TH)', 6, 800, 2592000, true)
ON CONFLICT (item_id) DO UPDATE SET bead_id=EXCLUDED.bead_id, name=EXCLUDED.name, effect_type=EXCLUDED.effect_type, percent=EXCLUDED.percent, default_duration_seconds=EXCLUDED.default_duration_seconds, active=EXCLUDED.active;

CREATE OR REPLACE FUNCTION blessing_bead_use_item(
    p_account integer, p_character integer, p_slot integer,
    p_before bytea, p_after bytea, p_request uuid
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    receipt blessing_bead_use_receipt%ROWTYPE;
    config blessing_bead_catalog%ROWTYPE;
    active_bead account_blessing_beads%ROWTYPE;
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

    -- Look up existing active bead for this bead_id
    SELECT * INTO active_bead FROM account_blessing_beads
        WHERE account_id = p_account AND bead_id = config.bead_id FOR UPDATE;

    IF FOUND THEN
        v_base := greatest(v_now, active_bead.expired_at);
        IF v_base > 9223372036854775807::bigint - seconds THEN
            RAISE EXCEPTION 'Blessing Bead expiration overflow';
        END IF;
        v_expired := v_base + seconds;
        UPDATE account_blessing_beads
            SET expired_at = v_expired, item_id = v_item_id, percent = config.percent, effect_type = config.effect_type
            WHERE account_id = p_account AND bead_id = config.bead_id
            RETURNING * INTO active_bead;
    ELSE
        IF v_now > 9223372036854775807::bigint - seconds THEN
            RAISE EXCEPTION 'Blessing Bead expiration overflow';
        END IF;
        v_expired := v_now + seconds;
        INSERT INTO account_blessing_beads (account_id, bead_id, item_id, effect_type, percent, started_at, expired_at)
            VALUES (p_account, config.bead_id, v_item_id, config.effect_type, config.percent, v_now, v_expired)
            RETURNING * INTO active_bead;
    END IF;

    -- Consume item from character inventory
    UPDATE characters SET inventory_data = p_after WHERE id = p_character AND account_id = p_account;

    result := jsonb_build_object(
        'account_id', p_account,
        'bead_id', config.bead_id,
        'item_id', v_item_id,
        'effect_type', config.effect_type,
        'percent', config.percent,
        'started_at', active_bead.started_at,
        'expired_at', active_bead.expired_at
    );

    INSERT INTO blessing_bead_use_receipt VALUES(p_account, p_request, p_character, p_slot, p_before, p_after, result);
    RETURN result;
END $$;

GRANT SELECT, INSERT, UPDATE, DELETE ON account_blessing_beads TO cabal;
GRANT SELECT, INSERT, UPDATE ON blessing_bead_catalog TO cabal;
GRANT SELECT, INSERT ON blessing_bead_use_receipt TO cabal;
REVOKE ALL ON FUNCTION blessing_bead_use_item(integer, integer, integer, bytea, bytea, uuid) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION blessing_bead_use_item(integer, integer, integer, bytea, bytea, uuid) TO cabal;
