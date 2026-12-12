-- Contract test for the planned premium_use_item operation.
-- Run only via run-use-item-isolated.ps1 in a disposable PostgreSQL database.
-- The runner supplies migrations 0001/0004/0025 and minimal synthetic tables
-- before the RED probe, then applies migration 0027 before GREEN. This file
-- does not create production schema. Test fixtures roll back.
BEGIN;

-- Ensure pg_temp exists so helpers cannot persist beyond this session.
CREATE TEMP TABLE premium_use_item_test_bootstrap (id integer);
DROP TABLE premium_use_item_test_bootstrap;

CREATE FUNCTION pg_temp.premium_test_le(p_value bigint, p_bytes integer)
RETURNS bytea LANGUAGE plpgsql IMMUTABLE AS $$
DECLARE v bytea := decode(repeat('00', p_bytes), 'hex'); i integer;
BEGIN
    FOR i IN 0..p_bytes-1 LOOP
        v := set_byte(v, i, mod((p_value >> (8*i)), 256)::integer);
    END LOOP;
    RETURN v;
END $$;

-- RTItemSlot is 30 bytes: Item.Serial u64@0, Unknown1 u64@8,
-- ItemOptions u64@16, SlotIndex u16@24, ItemDuration u32@26.
CREATE FUNCTION pg_temp.premium_test_slot(
    p_item_id bigint, p_item_options bigint, p_slot_index integer, p_duration bigint
) RETURNS bytea LANGUAGE sql IMMUTABLE AS $$
    SELECT pg_temp.premium_test_le(p_item_id, 8)
        || decode(repeat('00', 8), 'hex')
        || pg_temp.premium_test_le(p_item_options, 8)
        || pg_temp.premium_test_le(p_slot_index, 2)
        || pg_temp.premium_test_le(p_duration, 4)
$$;

-- Persisted inventory format: u32 little-endian count + 512 fixed 30-byte
-- records. p_first/p_second are the occupied record prefix.
CREATE FUNCTION pg_temp.premium_test_inventory(p_first bytea, p_second bytea DEFAULT NULL)
RETURNS bytea LANGUAGE plpgsql IMMUTABLE AS $$
DECLARE n integer; v bytea;
BEGIN
    IF p_first IS NULL AND p_second IS NOT NULL THEN RAISE EXCEPTION 'invalid test record prefix'; END IF;
    n := CASE WHEN p_first IS NULL THEN 0 WHEN p_second IS NULL THEN 1 ELSE 2 END;
    IF (p_first IS NOT NULL AND octet_length(p_first) <> 30) OR
       (p_second IS NOT NULL AND octet_length(p_second) <> 30) THEN
        RAISE EXCEPTION 'invalid test slot size';
    END IF;
    v := pg_temp.premium_test_le(n, 4);
    IF p_first IS NOT NULL THEN v := v || p_first; END IF;
    IF p_second IS NOT NULL THEN v := v || p_second; END IF;
    v := v || decode(repeat('00',(512-n)*30),'hex');
    RETURN v;
END $$;

-- Match RTInventoryClearSlot: compact the counted prefix with memmove, reduce
-- Count, and retain the duplicate final record in the now-unused tail slot.
CREATE FUNCTION pg_temp.premium_test_clear_slot(p_inventory bytea, p_slot_index integer)
RETURNS bytea LANGUAGE plpgsql IMMUTABLE AS $$
DECLARE v bytea := p_inventory; n integer; i integer; j integer; k integer;
        off integer; logical_slot integer; found_at integer := -1;
BEGIN
    IF octet_length(v) <> 4 + 512*30 THEN RAISE EXCEPTION 'test inventory size'; END IF;
    n := get_byte(v,0) + get_byte(v,1)*256 + get_byte(v,2)*65536 + get_byte(v,3)*16777216;
    IF n < 1 OR n > 512 THEN RAISE EXCEPTION 'test inventory count'; END IF;
    FOR i IN 0..n-1 LOOP
        off := 4 + i*30 + 24;
        logical_slot := get_byte(v,off) + get_byte(v,off+1)*256;
        IF logical_slot = p_slot_index THEN found_at := i; EXIT; END IF;
    END LOOP;
    IF found_at < 0 THEN RAISE EXCEPTION 'test logical slot missing'; END IF;
    IF found_at < n-1 THEN
        FOR j IN found_at..n-2 LOOP
            FOR k IN 0..29 LOOP
                v := set_byte(v, 4+j*30+k, get_byte(p_inventory,4+(j+1)*30+k));
            END LOOP;
        END LOOP;
    END IF;
    v := set_byte(v,0,(n-1) & 255);
    v := set_byte(v,1,((n-1) >> 8) & 255);
    v := set_byte(v,2,((n-1) >> 16) & 255);
    v := set_byte(v,3,((n-1) >> 24) & 255);
    RETURN v;
END $$;

CREATE FUNCTION pg_temp.premium_test_character(
    p_account integer, p_id integer, p_inventory bytea
) RETURNS void LANGUAGE sql AS $$
    INSERT INTO characters(account_id,id,inventory_data) VALUES (p_account,p_id,p_inventory)
$$;

DO $$
DECLARE
    v_before bytea;
    v_after bytea;
    v_forged bytea;
    v_stale bytea;
    v_result jsonb;
    v_replay jsonb;
    v_failed boolean;
    v_expired bigint;
    v_count integer;
    v_duration bigint;
    v_request constant uuid := '00000000-0000-0000-0002-000000000001';
BEGIN
    -- ItemOptions is benefit duration in seconds for type 79: zero uses the
    -- configured default. Catalog data is synthetic and rolled back.
    INSERT INTO premium_item_catalog(item_id,service_type,duration_seconds,active)
        VALUES (2247,7001,180,true),(2248,7002,180,true)
        ON CONFLICT (item_id) DO UPDATE SET service_type=EXCLUDED.service_type,
            duration_seconds=EXCLUDED.duration_seconds,active=EXCLUDED.active;
    INSERT INTO premium_service_rules(service_type,label,exp_bonus_percent,skill_exp_bonus_percent,gps)
        VALUES(7001,'Test service',100,50,true)
        ON CONFLICT(service_type) DO UPDATE SET exp_bonus_percent=100,skill_exp_bonus_percent=50,gps=true;

    -- Success with duration 0: use the catalog default of 180 seconds. The
    -- logical SlotIndex 0 removes one non-stackable item and compacts records.
    v_before := pg_temp.premium_test_inventory(
        pg_temp.premium_test_slot(2247,0,0,0),
        pg_temp.premium_test_slot(7777,1,1,0));
    v_after := pg_temp.premium_test_clear_slot(v_before,0);
    PERFORM pg_temp.premium_test_character(940000101,930000101,v_before);

    v_result := premium_use_item(940000101,930000101,0,v_before,v_after,v_request);
    IF v_result IS NULL OR (v_result->>'account_id')::integer <> 940000101 OR
       (v_result->>'service_type')::bigint <> 7001 OR
       (v_result->>'expired_at')::bigint - (v_result->>'started_at')::bigint <> 180 OR
       (v_result->>'exp_bonus_percent')::integer<>100 OR
       (v_result->>'skill_exp_bonus_percent')::integer<>50 OR
       (v_result->>'gps')::integer<>1 THEN
        RAISE EXCEPTION 'valid Premium item did not return expected activation';
    END IF;
    IF (SELECT inventory_data FROM characters WHERE id=930000101) <> v_after THEN
        RAISE EXCEPTION 'successful use did not persist exact compacted inventory';
    END IF;
    SELECT count(*) INTO v_count FROM services WHERE account_id=940000101 AND service_type=7001;
    IF v_count <> 1 THEN RAISE EXCEPTION 'successful use did not create exactly one service'; END IF;
    SELECT expired_at INTO v_expired FROM services WHERE account_id=940000101 AND service_type=7001;
    SELECT expired_at-started_at INTO v_duration FROM services WHERE account_id=940000101 AND service_type=7001;
    IF v_duration <> 180 THEN RAISE EXCEPTION 'zero ItemOptions did not use 180 second catalog default'; END IF;

    -- Same-account retry with the same UUID and identical request must replay
    -- its result without requiring the now-stale before snapshot or extending.
    v_replay := premium_use_item(940000101,930000101,0,v_before,v_after,v_request);
    IF v_replay <> v_result THEN RAISE EXCEPTION 'same UUID did not replay original result'; END IF;
    IF (SELECT inventory_data FROM characters WHERE id=930000101) <> v_after OR
       (SELECT expired_at FROM services WHERE account_id=940000101 AND service_type=7001) <> v_expired THEN
        RAISE EXCEPTION 'retry consumed again or extended service twice';
    END IF;
    v_failed := false;
    BEGIN
        PERFORM premium_use_item(940000101,930000101,1,v_before,v_after,v_request);
    EXCEPTION WHEN OTHERS THEN v_failed := true;
    END;
    IF NOT v_failed OR (SELECT expired_at FROM services WHERE account_id=940000101 AND service_type=7001) <> v_expired THEN
        RAISE EXCEPTION 'reused UUID with changed request was accepted';
    END IF;

    -- Activation refusal for another active service type must roll back the
    -- inventory mutation and leave no service for the catalog target type.
    v_before := pg_temp.premium_test_inventory(pg_temp.premium_test_slot(2248,0,0,0));
    v_after := pg_temp.premium_test_clear_slot(v_before,0);
    PERFORM pg_temp.premium_test_character(940000102,930000102,v_before);
    INSERT INTO services(account_id,service_type,started_at,expired_at)
        VALUES (940000102,7999,unix_timestamp(),unix_timestamp()+600);
    v_failed := false;
    BEGIN
        PERFORM premium_use_item(940000102,930000102,0,v_before,v_after,
            '00000000-0000-0000-0002-000000000002');
    EXCEPTION WHEN OTHERS THEN v_failed := true;
    END;
    IF NOT v_failed THEN RAISE EXCEPTION 'conflicting service type was accepted'; END IF;
    IF (SELECT inventory_data FROM characters WHERE id=930000102) <> v_before OR
       EXISTS (SELECT 1 FROM services WHERE account_id=940000102 AND service_type=7002) OR
       (SELECT count(*) FROM services WHERE account_id=940000102 AND service_type=7999) <> 1 THEN
        RAISE EXCEPTION 'activation refusal failed to roll back consumption';
    END IF;

    -- A stale claimed before snapshot is refused even when its after snapshot
    -- is internally well-formed; no service or item mutation may leak.
    v_before := pg_temp.premium_test_inventory(pg_temp.premium_test_slot(2247,0,0,0));
    PERFORM pg_temp.premium_test_character(940000103,930000103,v_before);
    v_stale := set_byte(v_before,12,2); -- alter Unknown1 but keep the item unitary/eligible
    v_after := pg_temp.premium_test_clear_slot(v_stale,0);
    v_failed := false;
    BEGIN
        PERFORM premium_use_item(940000103,930000103,0,v_stale,v_after,
            '00000000-0000-0000-0002-000000000003');
    EXCEPTION WHEN OTHERS THEN v_failed := true;
    END;
    IF NOT v_failed OR (SELECT inventory_data FROM characters WHERE id=930000103) <> v_before OR
       EXISTS (SELECT 1 FROM services WHERE account_id=940000103) THEN
        RAISE EXCEPTION 'stale snapshot was accepted or mutated state';
    END IF;

    -- A valid before snapshot paired with an after image that changes an
    -- unrelated unused byte must be rejected as forged, without credit.
    v_before := pg_temp.premium_test_inventory(pg_temp.premium_test_slot(2247,0,0,0));
    PERFORM pg_temp.premium_test_character(940000104,930000104,v_before);
    v_after := pg_temp.premium_test_clear_slot(v_before,0);
    v_forged := set_byte(v_after,4+511*30+29,1);
    v_failed := false;
    BEGIN
        PERFORM premium_use_item(940000104,930000104,0,v_before,v_forged,
            '00000000-0000-0000-0002-000000000004');
    EXCEPTION WHEN OTHERS THEN v_failed := true;
    END;
    IF NOT v_failed OR (SELECT inventory_data FROM characters WHERE id=930000104) <> v_before OR
       EXISTS (SELECT 1 FROM services WHERE account_id=940000104) THEN
        RAISE EXCEPTION 'forged after snapshot was accepted or mutated state';
    END IF;

    -- Character ownership is checked against the supplied account before any
    -- service credit or inventory write.
    v_before := pg_temp.premium_test_inventory(pg_temp.premium_test_slot(2247,0,0,0));
    v_after := pg_temp.premium_test_clear_slot(v_before,0);
    PERFORM pg_temp.premium_test_character(940000105,930000105,v_before);
    v_failed := false;
    BEGIN
        PERFORM premium_use_item(940000106,930000105,0,v_before,v_after,
            '00000000-0000-0000-0002-000000000005');
    EXCEPTION WHEN OTHERS THEN v_failed := true;
    END;
    IF NOT v_failed OR (SELECT inventory_data FROM characters WHERE id=930000105) <> v_before OR
       EXISTS (SELECT 1 FROM services WHERE account_id=940000106) THEN
        RAISE EXCEPTION 'cross-account character use was accepted or mutated state';
    END IF;

    -- Explicit minimum duration is valid and overrides the catalog value.
    v_before := pg_temp.premium_test_inventory(pg_temp.premium_test_slot(2247,180,0,0));
    v_after := pg_temp.premium_test_clear_slot(v_before,0);
    PERFORM pg_temp.premium_test_character(940000107,930000107,v_before);
    v_result := premium_use_item(940000107,930000107,0,v_before,v_after,
        '00000000-0000-0000-0002-000000000006');
    IF (v_result->>'expired_at')::bigint-(v_result->>'started_at')::bigint <> 180 THEN
        RAISE EXCEPTION 'explicit 180 second duration was not accepted';
    END IF;

    -- Explicit maximum duration: 365 days.
    v_before := pg_temp.premium_test_inventory(pg_temp.premium_test_slot(2247,31536000,0,0));
    v_after := pg_temp.premium_test_clear_slot(v_before,0);
    PERFORM pg_temp.premium_test_character(940000108,930000108,v_before);
    v_result := premium_use_item(940000108,930000108,0,v_before,v_after,
        '00000000-0000-0000-0002-000000000007');
    IF (v_result->>'expired_at')::bigint-(v_result->>'started_at')::bigint <> 31536000 THEN
        RAISE EXCEPTION 'explicit 365 day duration was not accepted';
    END IF;

    -- Nonzero durations below the minimum and values over the maximum are
    -- rejected without consuming the item or creating a service.
    FOREACH v_duration IN ARRAY ARRAY[1,2,999999999]::bigint[] LOOP
        v_before := pg_temp.premium_test_inventory(pg_temp.premium_test_slot(2247,v_duration,0,0));
        v_after := pg_temp.premium_test_clear_slot(v_before,0);
        v_count := 940000109 + v_duration::integer;
        PERFORM pg_temp.premium_test_character(v_count,v_count+10000000,v_before);
        v_failed := false;
        BEGIN
            PERFORM premium_use_item(v_count,v_count+10000000,0,v_before,v_after,
                ('00000000-0000-0000-0002-' || lpad((v_duration+8)::text,12,'0'))::uuid);
        EXCEPTION WHEN OTHERS THEN v_failed := true;
        END;
        IF NOT v_failed OR
           (SELECT inventory_data FROM characters WHERE id=v_count+10000000) <> v_before OR
           EXISTS (SELECT 1 FROM services WHERE account_id=v_count) THEN
            RAISE EXCEPTION 'invalid ItemOptions duration % was accepted or mutated state',v_duration;
        END IF;
    END LOOP;
END $$;

ROLLBACK;
