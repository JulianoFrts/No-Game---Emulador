BEGIN;

CREATE FUNCTION pg_temp.test_le(p_value bigint, p_bytes integer)
RETURNS bytea LANGUAGE plpgsql IMMUTABLE AS $$
DECLARE v bytea := decode(repeat('00', p_bytes), 'hex'); i integer;
BEGIN
    FOR i IN 0..p_bytes-1 LOOP
        v := set_byte(v, i, mod((p_value >> (8*i)), 256)::integer);
    END LOOP;
    RETURN v;
END $$;

CREATE FUNCTION pg_temp.test_slot(
    p_item_id bigint, p_item_options bigint, p_slot_index integer, p_duration bigint
) RETURNS bytea LANGUAGE sql IMMUTABLE AS $$
    SELECT pg_temp.test_le(p_item_id, 8)
        || decode(repeat('00', 8), 'hex')
        || pg_temp.test_le(p_item_options, 8)
        || pg_temp.test_le(p_slot_index, 2)
        || pg_temp.test_le(p_duration, 4)
$$;

CREATE FUNCTION pg_temp.test_inventory(p_first bytea, p_second bytea DEFAULT NULL)
RETURNS bytea LANGUAGE plpgsql IMMUTABLE AS $$
DECLARE n integer; v bytea;
BEGIN
    n := CASE WHEN p_first IS NULL THEN 0 WHEN p_second IS NULL THEN 1 ELSE 2 END;
    v := pg_temp.test_le(n, 4);
    IF p_first IS NOT NULL THEN v := v || p_first; END IF;
    IF p_second IS NOT NULL THEN v := v || p_second; END IF;
    v := v || decode(repeat('00',(512-n)*30),'hex');
    RETURN v;
END $$;

CREATE FUNCTION pg_temp.test_clear_slot(p_inventory bytea, p_slot_index integer)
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

DO $$
DECLARE
    v_inv_before bytea;
    v_inv_after bytea;
    v_result jsonb;
    v_slot0 bytea;
    v_slot1 bytea;
    v_req uuid := gen_random_uuid();
    v_bead_count integer;
    v_expired1 bigint;
    v_expired2 bigint;
BEGIN
    -- Setup test character 99999 for test account 99999
    INSERT INTO accounts (account_id, achievement_data, warehouse_data, merit_data, collection_data) 
    VALUES (99999, '', '', '', '') ON CONFLICT DO NOTHING;
    
    -- Slot 0: Item 916 (Bead EXP 10%), Duration 30 days (default), SlotIndex 0
    v_slot0 := pg_temp.test_slot(916, 0, 0, 0);
    -- Slot 1: Item 918 (Bead EXP Tec 10%), Duration 30 days, SlotIndex 1
    v_slot1 := pg_temp.test_slot(918, 0, 1, 0);

    v_inv_before := pg_temp.test_inventory(v_slot0, v_slot1);
    v_inv_after := pg_temp.test_clear_slot(v_inv_before, 0);

    INSERT INTO characters (id, account_id, name, index, character_data, equipment_data, inventory_data, skillslot_data, quickslot_data, quest_data, questflag_data, achievement_data, essence_data, blended_data, honormedal_data, overlord_data, transform_data, transcendence_data, mercenary_data, craft_data)
    VALUES (99999, 99999, 'TestBeadChar', 0, '', '', v_inv_before, '', '', '', '', '', '', '', '', '', '', '', '', '')
    ON CONFLICT (id) DO UPDATE SET inventory_data = v_inv_before;

    -- Test 1: Activate Item 916 (Bead ID 2)
    v_result := blessing_bead_use_item(99999, 99999, 0, v_inv_before, v_inv_after, v_req);
    ASSERT (v_result->>'bead_id')::int = 2, 'Expected bead_id 2';
    ASSERT (v_result->>'percent')::int = 10, 'Expected percent 10';
    ASSERT (v_result->>'effect_type')::int = 1, 'Expected effect_type 1 (EXP)';
    v_expired1 := (v_result->>'expired_at')::bigint;

    -- Verify account_blessing_beads has 1 active bead
    SELECT count(*) INTO v_bead_count FROM account_blessing_beads WHERE account_id = 99999;
    ASSERT v_bead_count = 1, 'Expected 1 active bead in table';

    -- Test 2: Coexistence - Activate Item 918 (Bead ID 4, Skill EXP 10%)
    -- Inventory now has slot 1 at index 0
    v_inv_before := v_inv_after;
    v_inv_after := pg_temp.test_clear_slot(v_inv_before, 1);
    v_req := gen_random_uuid();

    v_result := blessing_bead_use_item(99999, 99999, 1, v_inv_before, v_inv_after, v_req);
    ASSERT (v_result->>'bead_id')::int = 4, 'Expected bead_id 4';
    ASSERT (v_result->>'percent')::int = 10, 'Expected percent 10';
    ASSERT (v_result->>'effect_type')::int = 2, 'Expected effect_type 2 (Skill EXP)';

    -- Verify coexistence: both bead 2 and bead 4 exist simultaneously
    SELECT count(*) INTO v_bead_count FROM account_blessing_beads WHERE account_id = 99999;
    ASSERT v_bead_count = 2, 'Expected 2 active beads coexisting';

    -- Test 3: Stacking / Extension - Re-use Item 916 (Bead ID 2)
    -- Put another 916 in inventory at slot 5
    v_slot0 := pg_temp.test_slot(916, 0, 5, 0);
    v_inv_before := pg_temp.test_inventory(v_slot0);
    v_inv_after := pg_temp.test_clear_slot(v_inv_before, 5);
    UPDATE characters SET inventory_data = v_inv_before WHERE id = 99999;
    v_req := gen_random_uuid();

    v_result := blessing_bead_use_item(99999, 99999, 5, v_inv_before, v_inv_after, v_req);
    v_expired2 := (v_result->>'expired_at')::bigint;
    ASSERT v_expired2 > v_expired1, 'Expected expired_at to be extended';
    ASSERT v_expired2 = v_expired1 + 2592000, 'Expected exact extension by default duration';

    RAISE NOTICE 'ALL BLESSING BEAD SQL UNIT TESTS PASSED!';
END $$;

ROLLBACK;
