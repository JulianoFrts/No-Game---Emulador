-- Prices are authoritative here. Mileage always costs 35 times Diamonds.
CREATE TABLE IF NOT EXISTS wardrobe_catalog (
    item_id bigint PRIMARY KEY CHECK (item_id BETWEEN 1 AND 4294967295),
    diamonds_price bigint NOT NULL CHECK (diamonds_price BETWEEN 1 AND 61356675),
    mileage_price bigint GENERATED ALWAYS AS (diamonds_price * 35) STORED,
    active boolean NOT NULL DEFAULT true
);
CREATE TABLE IF NOT EXISTS wardrobe_owned (
    account_id integer NOT NULL,
    item_id bigint NOT NULL REFERENCES wardrobe_catalog(item_id),
    acquired_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (account_id, item_id)
);
CREATE TABLE IF NOT EXISTS wardrobe_purchase_receipt (
    account_id integer NOT NULL,
    request_id uuid NOT NULL,
    payload jsonb NOT NULL,
    result jsonb NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (account_id, request_id)
);

-- A cart is atomic, including both balances and ownership. Retrying an
-- acknowledged-or-lost request cannot charge twice. Prices never come from C2S.
CREATE OR REPLACE FUNCTION wardrobe_purchase(
    p_account integer, p_items bigint[], p_currencies text[], p_request uuid
) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
    n integer; i integer; price wardrobe_catalog%ROWTYPE;
    gems numeric := 0; miles numeric := 0;
    gem_balance numeric; mile_balance numeric;
    payload jsonb; receipt wardrobe_purchase_receipt%ROWTYPE; result jsonb;
BEGIN
    n := cardinality(p_items);
    IF p_account IS NULL OR p_account <= 0 OR p_request IS NULL OR
       n IS NULL OR n < 1 OR n > 10 OR cardinality(p_currencies) IS DISTINCT FROM n OR
       array_ndims(p_items) IS DISTINCT FROM 1 OR array_ndims(p_currencies) IS DISTINCT FROM 1 OR
       array_lower(p_items,1) <> 1 OR array_lower(p_currencies,1) <> 1 THEN
        RAISE EXCEPTION 'Invalid wardrobe cart';
    END IF;
    IF (SELECT count(DISTINCT id) FROM unnest(p_items) id) <> n THEN
        RAISE EXCEPTION 'Duplicate wardrobe item';
    END IF;
    payload := jsonb_build_object('items',p_items,'currencies',p_currencies);
    PERFORM pg_advisory_xact_lock(1128350280, p_account);
    SELECT * INTO receipt FROM wardrobe_purchase_receipt
        WHERE account_id=p_account AND request_id=p_request;
    IF FOUND THEN
        IF receipt.payload <> payload THEN RAISE EXCEPTION 'Wardrobe request reused'; END IF;
        RETURN receipt.result;
    END IF;
    -- Stable ordering prevents overlapping carts from locking catalog rows in
    -- opposing orders; administrative price edits wait until checkout finishes.
    PERFORM item_id FROM wardrobe_catalog WHERE item_id=ANY(p_items) ORDER BY item_id FOR SHARE;
    FOR i IN 1..n LOOP
        SELECT * INTO price FROM wardrobe_catalog WHERE item_id=p_items[i] AND active;
        IF NOT FOUND THEN RAISE EXCEPTION 'Wardrobe item unavailable'; END IF;
        IF EXISTS (SELECT 1 FROM wardrobe_owned WHERE account_id=p_account AND item_id=p_items[i]) THEN
            RAISE EXCEPTION 'Wardrobe item already owned';
        END IF;
        IF p_currencies[i]='diamonds' THEN gems := gems + price.diamonds_price;
        ELSIF p_currencies[i]='mileage' THEN miles := miles + price.mileage_price;
        ELSE RAISE EXCEPTION 'Invalid wardrobe currency'; END IF;
    END LOOP;
    -- Lock both currencies in a fixed order, including when only one is used.
    INSERT INTO editor_account_balances(account_id,force_gems) VALUES(p_account,0) ON CONFLICT DO NOTHING;
    INSERT INTO editor_account_wallet(account_id,mileage) VALUES(p_account,0) ON CONFLICT DO NOTHING;
    SELECT force_gems INTO gem_balance FROM editor_account_balances WHERE account_id=p_account FOR UPDATE;
    SELECT mileage INTO mile_balance FROM editor_account_wallet WHERE account_id=p_account FOR UPDATE;
    IF gem_balance < gems OR mile_balance < miles THEN RAISE EXCEPTION 'Insufficient wardrobe balance'; END IF;
    UPDATE editor_account_balances SET force_gems=force_gems-gems WHERE account_id=p_account;
    UPDATE editor_account_wallet SET mileage=mileage-miles WHERE account_id=p_account;
    INSERT INTO wardrobe_owned(account_id,item_id) SELECT p_account,unnest(p_items);
    result := jsonb_build_object('diamonds',gem_balance-gems,'mileage',mile_balance-miles,'items',p_items);
    INSERT INTO wardrobe_purchase_receipt(account_id,request_id,payload,result)
        VALUES(p_account,p_request,payload,result);
    RETURN result;
END;
$$;
GRANT SELECT ON wardrobe_catalog,wardrobe_owned,wardrobe_purchase_receipt TO cabal;
GRANT INSERT,UPDATE ON wardrobe_catalog TO cabal;
GRANT INSERT ON wardrobe_owned,wardrobe_purchase_receipt TO cabal;
REVOKE ALL ON FUNCTION wardrobe_purchase(integer,bigint[],text[],uuid) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION wardrobe_purchase(integer,bigint[],text[],uuid) TO cabal;
