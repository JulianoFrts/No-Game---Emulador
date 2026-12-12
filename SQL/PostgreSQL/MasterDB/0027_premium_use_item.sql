-- Type 79 benefits: ItemOptions=0 selects this catalog default; otherwise
-- ItemOptions is benefit seconds (180..31536000), never item expiry/quantity.
CREATE TABLE IF NOT EXISTS premium_item_catalog (
    item_id bigint PRIMARY KEY CHECK(item_id BETWEEN 1 AND 4294967295),
    service_type bigint NOT NULL CHECK(service_type BETWEEN 1 AND 4294967295),
    duration_seconds bigint NOT NULL CHECK(duration_seconds BETWEEN 180 AND 31536000),
    active boolean NOT NULL DEFAULT false
);
CREATE TABLE IF NOT EXISTS premium_item_use_receipt (
    account_id integer NOT NULL,
    request_id uuid NOT NULL,
    character_id integer NOT NULL,
    slot_index integer NOT NULL,
    inventory_before bytea NOT NULL,
    inventory_after bytea NOT NULL,
    result jsonb NOT NULL,
    PRIMARY KEY(account_id,request_id)
);
CREATE TABLE IF NOT EXISTS premium_service_rules (
    service_type bigint PRIMARY KEY CHECK(service_type BETWEEN 1 AND 4294967295),
    label text NOT NULL,
    exp_bonus_percent integer NOT NULL DEFAULT 0 CHECK(exp_bonus_percent BETWEEN 0 AND 100000),
    skill_exp_bonus_percent integer NOT NULL DEFAULT 0 CHECK(skill_exp_bonus_percent BETWEEN 0 AND 100000),
    gps boolean NOT NULL DEFAULT false
);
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
    result:=result || COALESCE((SELECT jsonb_build_object('exp_bonus_percent',exp_bonus_percent,
        'skill_exp_bonus_percent',skill_exp_bonus_percent,'gps',gps::integer)
        FROM premium_service_rules WHERE service_type=config.service_type),
        '{"exp_bonus_percent":0,"skill_exp_bonus_percent":0,"gps":0}'::jsonb);
    UPDATE characters SET inventory_data=p_after WHERE id=p_character AND account_id=p_account;
    INSERT INTO premium_item_use_receipt VALUES(p_account,p_request,p_character,p_slot,p_before,p_after,result);
    RETURN result;
END $$;
GRANT SELECT,INSERT,UPDATE ON premium_item_catalog TO cabal;
GRANT SELECT,INSERT,UPDATE ON premium_service_rules TO cabal;
GRANT SELECT,INSERT ON premium_item_use_receipt TO cabal;
REVOKE ALL ON FUNCTION premium_use_item(integer,integer,integer,bytea,bytea,uuid) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION premium_use_item(integer,integer,integer,bytea,bytea,uuid) TO cabal;
