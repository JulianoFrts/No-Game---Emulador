BEGIN;

-- O cliente EP42 tem 10 abas de inventario (640 slots) e o servidor gravava 8 (512).
-- Bloco gravado: contador u32 + slots de 30 bytes. 512 slots = 15364 bytes; 640 slots = 19204 bytes.
-- Os 3840 bytes novos ficam no fim, zerados: contador, itens e indices existentes nao mudam.

-- Seeds e ferramentas que ainda gravam o bloco de 512 slots continuam aceitos: sao completados na gravacao.
CREATE OR REPLACE FUNCTION public.characters_pad_inventory() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
    IF octet_length(NEW.inventory_data) = 15364 THEN
        NEW.inventory_data := NEW.inventory_data || decode(repeat('00', 3840), 'hex');
    END IF;
    IF octet_length(NEW.temporary_inventory_data) = 15364 THEN
        NEW.temporary_inventory_data := NEW.temporary_inventory_data || decode(repeat('00', 3840), 'hex');
    END IF;
    RETURN NEW;
END $$;

DROP TRIGGER IF EXISTS characters_pad_inventory ON public.characters;
CREATE TRIGGER characters_pad_inventory
    BEFORE INSERT OR UPDATE OF inventory_data, temporary_inventory_data ON public.characters
    FOR EACH ROW EXECUTE FUNCTION public.characters_pad_inventory();

-- O gatilho acima completa cada linha tocada aqui.
UPDATE public.characters
   SET inventory_data = inventory_data, temporary_inventory_data = temporary_inventory_data
 WHERE octet_length(inventory_data) = 15364 OR octet_length(temporary_inventory_data) = 15364;

-- premium_use_item: igual a 0030, com o tamanho e os limites de 640 slots.
CREATE OR REPLACE FUNCTION premium_use_item(
    p_account integer,p_character integer,p_slot integer,
    p_before bytea,p_after bytea,p_request uuid
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    receipt premium_item_use_receipt%ROWTYPE;
    config premium_item_catalog%ROWTYPE;
    stored bytea; expected bytea; result jsonb;
    n bigint; v_item_id bigint; seconds bigint; at_index integer:=-1;
    i integer; off integer; logical_slot integer; seen integer[]:=ARRAY[]::integer[];
BEGIN
    IF p_account IS NULL OR p_account<=0 OR p_character IS NULL OR p_character<=0 OR
       p_slot IS NULL OR p_slot NOT BETWEEN 0 AND 639 OR p_request IS NULL OR
       p_before IS NULL OR p_after IS NULL OR octet_length(p_before)<>19204 OR octet_length(p_after)<>19204 THEN
        RAISE EXCEPTION 'Invalid Premium item request';
    END IF;
    -- Same account lock and order as premium_activate, including replay.
    PERFORM pg_advisory_xact_lock(1347568973,p_account);
    SELECT * INTO receipt FROM premium_item_use_receipt WHERE account_id=p_account AND request_id=p_request;
    IF FOUND THEN
        IF receipt.character_id<>p_character OR receipt.slot_index<>p_slot OR
           receipt.inventory_before<>p_before OR receipt.inventory_after<>p_after THEN
            RAISE EXCEPTION 'Premium item request reused';
        END IF;
        RETURN receipt.result;
    END IF;
    SELECT inventory_data INTO stored FROM characters WHERE id=p_character AND account_id=p_account FOR UPDATE;
    IF NOT FOUND OR stored IS DISTINCT FROM p_before THEN RAISE EXCEPTION 'Stale Premium inventory'; END IF;
    n:=get_byte(p_before,0)::bigint+get_byte(p_before,1)::bigint*256+
       get_byte(p_before,2)::bigint*65536+get_byte(p_before,3)::bigint*16777216;
    IF n NOT BETWEEN 1 AND 640 THEN RAISE EXCEPTION 'Invalid Premium inventory count'; END IF;
    FOR i IN 0..n::integer-1 LOOP
        off:=4+i*30;
        logical_slot:=get_byte(p_before,off+24)+256*get_byte(p_before,off+25);
        IF logical_slot>639 OR logical_slot=ANY(seen) THEN RAISE EXCEPTION 'Invalid inventory slot'; END IF;
        seen:=array_append(seen,logical_slot);
        IF logical_slot=p_slot THEN at_index:=i; END IF;
    END LOOP;
    IF at_index<0 THEN RAISE EXCEPTION 'Premium item absent'; END IF;
    off:=4+at_index*30;
    v_item_id:=(get_byte(p_before,off)::bigint+get_byte(p_before,off+1)::bigint*256+
       get_byte(p_before,off+2)::bigint*65536+get_byte(p_before,off+3)::bigint*16777216)
       & ('xFFE40FFF'::bit(32)::bigint);
    SELECT * INTO config FROM premium_item_catalog WHERE item_id=v_item_id AND active FOR SHARE;
    IF NOT FOUND THEN RAISE EXCEPTION 'Premium item not configured'; END IF;
    IF substring(p_before from off+21 for 4)<>decode('00000000','hex') THEN
        RAISE EXCEPTION 'Invalid Premium duration';
    END IF;
    seconds:=get_byte(p_before,off+16)::bigint+get_byte(p_before,off+17)::bigint*256+
        get_byte(p_before,off+18)::bigint*65536+get_byte(p_before,off+19)::bigint*16777216;
    IF seconds=0 THEN seconds:=config.duration_seconds; END IF;
    IF seconds NOT BETWEEN 180 AND 31536000 THEN RAISE EXCEPTION 'Invalid Premium duration'; END IF;
    -- Match RTInventoryClearSlot exactly: compact, leave unused tail unchanged.
    expected:=p_before;
    IF at_index<n-1 THEN
        expected:=overlay(expected placing substring(p_before from off+31 for (n::integer-at_index-1)*30)
            from off+1 for (n::integer-at_index-1)*30);
    END IF;
    expected:=set_byte(set_byte(set_byte(set_byte(expected,0,((n-1)&255)::integer),1,((n-1)>>8)::integer),2,0),3,0);
    IF expected<>p_after THEN RAISE EXCEPTION 'Invalid Premium consumption'; END IF;
    result:=premium_activate(p_account,config.service_type,seconds,p_request);
    result:=result || COALESCE((SELECT jsonb_build_object(
        'exp_bonus_percent', exp_bonus_percent,
        'skill_exp_bonus_percent', skill_exp_bonus_percent,
        'drop_rate_percent', drop_rate_percent,
        'war_exp_percent', war_exp_percent,
        'axp_percent', axp_percent,
        'force_wing_exp_percent', force_wing_exp_percent,
        'inventory_tabs', inventory_tabs,
        'warehouse_tabs', warehouse_tabs,
        'remote_warehouse', remote_warehouse::integer,
        'remote_shop', remote_shop::integer,
        'agent_shop_slots', agent_shop_slots,
        'agent_shop_quantity', agent_shop_quantity,
        'request_amity_slots', request_amity_slots,
        'dungeon_play_time_seconds', dungeon_play_time_seconds,
        'gps', gps::integer)
        FROM premium_service_rules WHERE service_type=config.service_type),
        '{"exp_bonus_percent":0,"skill_exp_bonus_percent":0,"gps":0}'::jsonb);
    UPDATE characters SET inventory_data=p_after WHERE id=p_character AND account_id=p_account;
    INSERT INTO premium_item_use_receipt VALUES(p_account,p_request,p_character,p_slot,p_before,p_after,result);
    RETURN result;
END $$;

-- blessing_bead_use_item: igual a 0038, com o tamanho e os limites de 640 slots.
CREATE OR REPLACE FUNCTION blessing_bead_use_item(
    p_account integer, p_character integer, p_slot integer,
    p_before bytea, p_after bytea, p_request uuid
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    receipt blessing_bead_use_receipt%ROWTYPE;
    config blessing_bead_catalog%ROWTYPE;
    v_started bigint;
    stored bytea; expected bytea; result jsonb;
    n bigint; v_item_id bigint; seconds bigint; at_index integer := -1;
    i integer; off integer; logical_slot integer; seen integer[] := ARRAY[]::integer[];
    v_now bigint; v_expired bigint;
    duration_idx integer;
    k_minutes integer[] := ARRAY[0, 60, 120, 180, 240, 300, 360, 600, 720, 1440, 4320, 7200, 10080, 14400, 20160, 21600, 28800, 43200, 64800, 86400, 129600, 144000, 172800, 259200, 388800, 525600, 3, 30, 90, 10, 0, 0];
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_character IS NULL OR p_character <= 0 OR
       p_slot IS NULL OR p_slot NOT BETWEEN 0 AND 639 OR p_request IS NULL OR
       p_before IS NULL OR p_after IS NULL OR octet_length(p_before) <> 19204 OR octet_length(p_after) <> 19204 THEN
        RAISE EXCEPTION 'Invalid Blessing Bead item request';
    END IF;

    PERFORM pg_advisory_xact_lock(1347568974, p_account);

    SELECT * INTO receipt FROM blessing_bead_use_receipt WHERE account_id = p_account AND request_id = p_request;
    IF FOUND THEN
        IF receipt.character_id <> p_character OR receipt.slot_index <> p_slot OR
           receipt.inventory_before <> p_before OR receipt.inventory_after <> p_after THEN
            RAISE EXCEPTION 'Blessing Bead item request reused';
        END IF;
        RETURN receipt.result;
    END IF;

    SELECT inventory_data INTO stored FROM characters WHERE id = p_character AND account_id = p_account FOR UPDATE;
    IF NOT FOUND OR stored IS NULL OR octet_length(stored) <> 19204 THEN
        RAISE EXCEPTION 'Stale Blessing Bead inventory' USING ERRCODE = '40001';
    END IF;

    n := get_byte(p_before, 0)::bigint + get_byte(p_before, 1)::bigint * 256 +
         get_byte(p_before, 2)::bigint * 65536 + get_byte(p_before, 3)::bigint * 16777216;
    IF n NOT BETWEEN 1 AND 640 THEN RAISE EXCEPTION 'Invalid inventory count'; END IF;

    IF substring(stored from 1 for 4 + n::integer * 30) IS DISTINCT FROM
       substring(p_before from 1 for 4 + n::integer * 30) THEN
        RAISE EXCEPTION 'Stale Blessing Bead inventory' USING ERRCODE = '40001';
    END IF;

    FOR i IN 0..n::integer - 1 LOOP
        off := 4 + i * 30;
        logical_slot := get_byte(p_before, off + 24) + 256 * get_byte(p_before, off + 25);
        IF logical_slot > 639 OR logical_slot = ANY(seen) THEN RAISE EXCEPTION 'Invalid inventory slot'; END IF;
        seen := array_append(seen, logical_slot);
        IF logical_slot = p_slot THEN at_index := i; END IF;
    END LOOP;
    IF at_index < 0 THEN RAISE EXCEPTION 'Blessing Bead item absent'; END IF;

    off := 4 + at_index * 30;
    v_item_id := (get_byte(p_before, off)::bigint + get_byte(p_before, off + 1)::bigint * 256 +
                  get_byte(p_before, off + 2)::bigint * 65536 + get_byte(p_before, off + 3)::bigint * 16777216)
                 & ('xFFE40FFF'::bit(32)::bigint);

    -- Auto-conversão de itens legados de Pérola Extra (2319, 2591, 5478) para o canônico 1382 (BeadID 8)
    IF v_item_id IN (2319, 2591, 5478) THEN
        v_item_id := 1382;
    END IF;

    SELECT * INTO config FROM blessing_bead_catalog WHERE item_id = v_item_id AND active FOR SHARE;
    IF NOT FOUND THEN RAISE EXCEPTION 'Blessing Bead item not configured'; END IF;

    duration_idx := (get_byte(p_before, off + 29) >> 3) & 31;
    seconds := 0;
    IF duration_idx > 0 AND duration_idx <= 29 THEN
        seconds := (k_minutes[duration_idx + 1])::bigint * 60;
    END IF;

    IF seconds = 0 THEN
        seconds := get_byte(p_before, off + 16)::bigint + get_byte(p_before, off + 17)::bigint * 256 +
                   get_byte(p_before, off + 18)::bigint * 65536 + get_byte(p_before, off + 19)::bigint * 16777216;
    END IF;

    IF seconds = 0 THEN seconds := config.default_duration_seconds; END IF;
    IF seconds NOT BETWEEN 180 AND 31536000 THEN seconds := config.default_duration_seconds; END IF;

    expected := p_before;
    IF at_index < n - 1 THEN
        expected := overlay(expected placing substring(p_before from off + 31 for (n::integer - at_index - 1) * 30)
            from off + 1 for (n::integer - at_index - 1) * 30);
    END IF;
    expected := set_byte(set_byte(set_byte(set_byte(expected, 0, ((n - 1) & 255)::integer), 1, ((n - 1) >> 8)::integer), 2, 0), 3, 0);
    IF expected <> p_after THEN RAISE EXCEPTION 'Invalid Blessing Bead consumption'; END IF;

    v_now := unix_timestamp(clock_timestamp());

    IF blessing_bead_family_is_active(p_account, p_character, v_item_id, v_now) THEN
        RAISE EXCEPTION 'Blessing Bead family already active';
    END IF;
    v_started := v_now;
    v_expired := v_now + seconds;

    INSERT INTO character_blessing_beads
        (character_id, bead_id, item_id, effect_type, percent, started_at, expired_at)
    VALUES (p_character, config.bead_id, v_item_id, config.effect_type, config.percent, v_started, v_expired)
    ON CONFLICT (character_id, bead_id) DO UPDATE
    SET item_id = EXCLUDED.item_id, effect_type = EXCLUDED.effect_type, percent = EXCLUDED.percent,
        started_at = EXCLUDED.started_at, expired_at = EXCLUDED.expired_at,
        removed = false, inherited_expired_at = NULL;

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

COMMIT;
