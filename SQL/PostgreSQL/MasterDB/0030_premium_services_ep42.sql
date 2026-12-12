-- Migration 0030: EP42 Premium Services, Rules, Items and Sequential Activation Queue

ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS drop_rate_percent integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS war_exp_percent integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS axp_percent integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS force_wing_exp_percent integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS inventory_tabs integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS warehouse_tabs integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS remote_warehouse boolean NOT NULL DEFAULT false;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS remote_shop boolean NOT NULL DEFAULT false;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS agent_shop_slots integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS agent_shop_quantity integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS request_amity_slots integer NOT NULL DEFAULT 0;
ALTER TABLE premium_service_rules ADD COLUMN IF NOT EXISTS dungeon_play_time_seconds integer NOT NULL DEFAULT 0;

-- 1: Platina
-- 5: Booster de Nivel
-- 6: Diamante + GPS
-- 7: Diamante
-- 8: Titanio
-- 15: Warlord
INSERT INTO premium_service_rules (
    service_type, label, exp_bonus_percent, skill_exp_bonus_percent,
    drop_rate_percent, war_exp_percent, axp_percent, force_wing_exp_percent,
    inventory_tabs, warehouse_tabs, remote_warehouse, remote_shop,
    agent_shop_slots, agent_shop_quantity, request_amity_slots,
    dungeon_play_time_seconds, gps
) VALUES
(1,  'Serviço Premium Platina',        25,  50,  25,  25, 25,   0, 2, 1, false, false, 2, 15, 3, 7200, true),
(5,  'Booster de Nível',              100,  50, 100,   0,  0,   0, 2, 1, false, false, 0,  0, 0, 7200, true),
(6,  'Serviço Premium Diamante + GPS', 50,  75,  50,  25, 50,   0, 1, 1, false, false, 5,  0, 0, 7200, true),
(7,  'Serviço Premium Diamante',       50,  75,  50,  25, 50,   0, 1, 1, false, false, 5,  0, 0, 7200, true),
(8,  'Serviço Premium Titânio',       400,   0, 200, 400,  0, 400, 4, 1, true,  false, 0,  0, 0,    0, true),
(15, 'Serviço Premium Warlord',         0,   0, 100, 100,  0,   0, 2, 1, false, false, 0,  0, 0, 7200, true)
ON CONFLICT (service_type) DO UPDATE SET
    label = EXCLUDED.label,
    exp_bonus_percent = EXCLUDED.exp_bonus_percent,
    skill_exp_bonus_percent = EXCLUDED.skill_exp_bonus_percent,
    drop_rate_percent = EXCLUDED.drop_rate_percent,
    war_exp_percent = EXCLUDED.war_exp_percent,
    axp_percent = EXCLUDED.axp_percent,
    force_wing_exp_percent = EXCLUDED.force_wing_exp_percent,
    inventory_tabs = EXCLUDED.inventory_tabs,
    warehouse_tabs = EXCLUDED.warehouse_tabs,
    remote_warehouse = EXCLUDED.remote_warehouse,
    remote_shop = EXCLUDED.remote_shop,
    agent_shop_slots = EXCLUDED.agent_shop_slots,
    agent_shop_quantity = EXCLUDED.agent_shop_quantity,
    request_amity_slots = EXCLUDED.request_amity_slots,
    dungeon_play_time_seconds = EXCLUDED.dungeon_play_time_seconds,
    gps = EXCLUDED.gps;

-- Catalog of usable consumable items (Type 79)
INSERT INTO premium_item_catalog (item_id, service_type, duration_seconds, active) VALUES
(2246, 7, 2592000, true), -- Pérola Abençoada - Diamante (30 dias)
(2247, 1, 2592000, true), -- Pérola Abençoada - Platina / Kit Academia (30 dias)
(2248, 5, 2592000, true), -- Pérola Abençoada - Booster de Nível / Kit Artesão (30 dias)
(2249, 8, 2592000, true), -- Pérola Abençoada - Titânio / Kit Aventureiro (30 dias)
(2250, 15, 2592000, true), -- Pérola Abençoada - Warlord / Escolha do Líder (30 dias)
(33554918, 1, 2592000, true), -- Pérola Abençoada - Asa Platina (30 dias)
(33557807, 1, 2592000, true) -- Pérola Abençoada - Asa Platina (30 dias)
ON CONFLICT (item_id) DO UPDATE SET
    service_type = EXCLUDED.service_type,
    duration_seconds = EXCLUDED.duration_seconds,
    active = EXCLUDED.active;

-- Sequential Queue Activation Function:
-- Only 1 service active at any time. Same type extends cumulatively.
-- Different type queues automatically to start on the next second after the current finishes.
CREATE OR REPLACE FUNCTION premium_activate(
    p_account integer, p_service_type bigint, p_duration_seconds bigint, p_request uuid
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    v_receipt premium_activation_receipt%ROWTYPE;
    v_service services%ROWTYPE;
    v_last_service services%ROWTYPE;
    v_now bigint; v_start bigint; v_expired bigint; v_result jsonb;
BEGIN
    IF p_account IS NULL OR p_account <= 0 OR p_service_type IS NULL OR
       p_service_type NOT BETWEEN 1 AND 4294967295 OR p_duration_seconds IS NULL OR
       p_duration_seconds NOT BETWEEN 180 AND 31536000 OR p_request IS NULL THEN
        RAISE EXCEPTION 'Invalid premium activation';
    END IF;

    -- Serializes activation callers per account
    PERFORM pg_advisory_xact_lock(1347568973, p_account);

    SELECT * INTO v_receipt FROM premium_activation_receipt
        WHERE account_id=p_account AND request_id=p_request;
    IF FOUND THEN
        IF v_receipt.service_type <> p_service_type OR v_receipt.duration_seconds <> p_duration_seconds THEN
            RAISE EXCEPTION 'Premium activation request reused';
        END IF;
        RETURN v_receipt.result;
    END IF;

    v_now := unix_timestamp(clock_timestamp());

    -- Lock any active or queued service for this account
    PERFORM id FROM services
        WHERE account_id=p_account AND expired_at>=v_now
        ORDER BY expired_at DESC, id DESC FOR UPDATE;

    -- Look up the service that ends latest
    SELECT * INTO v_last_service FROM services
        WHERE account_id=p_account AND expired_at>=v_now
        ORDER BY expired_at DESC, id DESC LIMIT 1;

    IF FOUND THEN
        IF v_last_service.service_type = p_service_type THEN
            -- Same type: extend duration
            v_expired := v_last_service.expired_at + p_duration_seconds;
            UPDATE services SET expired_at=v_expired, updated_at=v_now
                WHERE id=v_last_service.id
                RETURNING * INTO v_service;
        ELSE
            -- Different type: queue sequentially right after the current active/queued services finish
            v_start := v_last_service.expired_at + 1;
            v_expired := v_start + p_duration_seconds;
            INSERT INTO services(account_id, service_type, started_at, expired_at)
                VALUES(p_account, p_service_type, v_start, v_expired)
                RETURNING * INTO v_service;
        END IF;
    ELSE
        -- No active or queued service: starts right now
        v_start := v_now;
        v_expired := v_now + p_duration_seconds;
        INSERT INTO services(account_id, service_type, started_at, expired_at)
            VALUES(p_account, p_service_type, v_start, v_expired)
            RETURNING * INTO v_service;
    END IF;

    v_result := jsonb_build_object(
        'id', v_service.id,
        'account_id', p_account,
        'service_type', p_service_type,
        'started_at', v_service.started_at,
        'expired_at', v_service.expired_at
    );

    INSERT INTO premium_activation_receipt(account_id, request_id, service_type, duration_seconds, result)
        VALUES(p_account, p_request, p_service_type, p_duration_seconds, v_result);

    RETURN v_result;
END;
$$;

-- Update premium_use_item to include all extended rule columns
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
       p_slot IS NULL OR p_slot NOT BETWEEN 0 AND 511 OR p_request IS NULL OR
       p_before IS NULL OR p_after IS NULL OR octet_length(p_before)<>15364 OR octet_length(p_after)<>15364 THEN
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
    IF n NOT BETWEEN 1 AND 512 THEN RAISE EXCEPTION 'Invalid Premium inventory count'; END IF;
    FOR i IN 0..n::integer-1 LOOP
        off:=4+i*30;
        logical_slot:=get_byte(p_before,off+24)+256*get_byte(p_before,off+25);
        IF logical_slot>511 OR logical_slot=ANY(seen) THEN RAISE EXCEPTION 'Invalid inventory slot'; END IF;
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
