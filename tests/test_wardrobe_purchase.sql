-- PostgreSQL contract test for 0023_wardrobe.sql.
-- Run in an isolated database after the migration and the two minimal account
-- fixture tables have been loaded. All fixture changes are rolled back.
BEGIN;

INSERT INTO public.editor_account_wallet(account_id, mileage)
VALUES
    (2100000001, 1000),
    (2100000002, 1000),
    (2100000003, 50),
    (2100000004, 1000)
ON CONFLICT (account_id) DO UPDATE SET mileage = EXCLUDED.mileage;

INSERT INTO public.editor_account_balances(account_id, force_gems)
VALUES
    (2100000001, 100),
    (2100000002, 100),
    (2100000003, 100),
    (2100000004, 100)
ON CONFLICT (account_id) DO UPDATE SET force_gems = EXCLUDED.force_gems;

INSERT INTO public.wardrobe_catalog(item_id, diamonds_price, active)
VALUES
    (101, 10, TRUE),
    (102, 20, TRUE),
    (104, 1, FALSE),
    (105, 61356675, TRUE)
ON CONFLICT (item_id) DO UPDATE
SET diamonds_price = EXCLUDED.diamonds_price,
    active = EXCLUDED.active;

DO $$
DECLARE
    result JSONB;
    first_result JSONB;
    replay_result JSONB;
    v_force_gems NUMERIC;
    v_mileage NUMERIC;
    v_price BIGINT;
    v_receipt_count BIGINT;
    failed BOOLEAN;
BEGIN
    -- Mileage price is a generated 35x multiple of the diamonds price.
    IF EXISTS (
        SELECT 1
        FROM public.wardrobe_catalog
        WHERE item_id IN (101, 102)
          AND mileage_price IS DISTINCT FROM diamonds_price * 35
    ) THEN
        RAISE EXCEPTION 'wardrobe_catalog mileage_price must equal diamonds_price * 35';
    END IF;

    -- Exercise the largest supported price without overflowing the 35x product.
    SELECT mileage_price INTO v_price
    FROM public.wardrobe_catalog WHERE item_id = 105;
    IF v_price IS DISTINCT FROM 2147483625::BIGINT THEN
        RAISE EXCEPTION 'maximum supported diamonds price must multiply safely by 35';
    END IF;

    -- NULL prices and prices above the safe 35x limit are rejected.
    failed := FALSE;
    BEGIN
        INSERT INTO public.wardrobe_catalog(item_id, diamonds_price, active)
        VALUES (103, NULL, TRUE);
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed OR EXISTS (SELECT 1 FROM public.wardrobe_catalog WHERE item_id = 103) THEN
        RAISE EXCEPTION 'catalog must reject a NULL diamonds price';
    END IF;

    failed := FALSE;
    BEGIN
        INSERT INTO public.wardrobe_catalog(item_id, diamonds_price, active)
        VALUES (106, 61356676, TRUE);
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed OR EXISTS (SELECT 1 FROM public.wardrobe_catalog WHERE item_id = 106) THEN
        RAISE EXCEPTION 'catalog must reject a price that exceeds the safe 35x limit';
    END IF;

    -- Single diamonds purchase, then replaying the same request returns the exact
    -- same receipt result without inserting a second receipt or charging again.
    first_result := public.wardrobe_purchase(
        2100000001, ARRAY[101]::BIGINT[], ARRAY['diamonds']::TEXT[],
        '00000000-0000-4000-8000-000000000101'::UUID
    );
    IF first_result IS DISTINCT FROM jsonb_build_object(
        'diamonds', 90, 'mileage', 1000, 'items', ARRAY[101]::BIGINT[]
    ) THEN
        RAISE EXCEPTION 'diamonds purchase returned an unexpected JSONB receipt';
    END IF;

    replay_result := public.wardrobe_purchase(
        2100000001, ARRAY[101]::BIGINT[], ARRAY['diamonds']::TEXT[],
        '00000000-0000-4000-8000-000000000101'::UUID
    );
    SELECT COUNT(*) INTO v_receipt_count
    FROM public.wardrobe_purchase_receipt
    WHERE account_id = 2100000001
      AND request_id = '00000000-0000-4000-8000-000000000101'::UUID;
    SELECT force_gems INTO v_force_gems
    FROM public.editor_account_balances WHERE account_id = 2100000001;
    SELECT mileage INTO v_mileage
    FROM public.editor_account_wallet WHERE account_id = 2100000001;
    IF replay_result IS DISTINCT FROM first_result OR v_receipt_count <> 1
       OR v_force_gems IS DISTINCT FROM 90 OR v_mileage IS DISTINCT FROM 1000
       OR NOT EXISTS (
           SELECT 1 FROM public.wardrobe_owned
           WHERE account_id = 2100000001 AND item_id = 101
       ) THEN
        RAISE EXCEPTION 'diamonds purchase or same-request replay changed the wrong state';
    END IF;

    -- A request ID cannot be reused with a different payload.
    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000001, ARRAY[102]::BIGINT[], ARRAY['diamonds']::TEXT[],
            '00000000-0000-4000-8000-000000000101'::UUID
        );
    EXCEPTION WHEN OTHERS THEN
        failed := TRUE;
    END;
    IF NOT failed THEN
        RAISE EXCEPTION 'reusing request_id with a different payload must fail';
    END IF;

    -- An already-owned item cannot be purchased under a new request.
    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000001, ARRAY[101]::BIGINT[], ARRAY['diamonds']::TEXT[],
            '00000000-0000-4000-8000-000000000102'::UUID
        );
    EXCEPTION WHEN OTHERS THEN
        failed := TRUE;
    END;
    IF NOT failed THEN
        RAISE EXCEPTION 'purchasing an already-owned item must fail';
    END IF;

    -- Mixed cart: item 101 costs 10 diamonds; item 102 costs 700 mileage.
    result := public.wardrobe_purchase(
        2100000002,
        ARRAY[101, 102]::BIGINT[],
        ARRAY['diamonds', 'mileage']::TEXT[],
        '00000000-0000-4000-8000-000000000201'::UUID
    );
    IF result IS DISTINCT FROM jsonb_build_object(
        'diamonds', 90, 'mileage', 300, 'items', ARRAY[101, 102]::BIGINT[]
    ) THEN
        RAISE EXCEPTION 'mixed purchase returned an unexpected JSONB receipt';
    END IF;
    SELECT force_gems INTO v_force_gems
    FROM public.editor_account_balances WHERE account_id = 2100000002;
    SELECT mileage INTO v_mileage
    FROM public.editor_account_wallet WHERE account_id = 2100000002;
    IF v_force_gems IS DISTINCT FROM 90 OR v_mileage IS DISTINCT FROM 300
       OR (SELECT COUNT(*) FROM public.wardrobe_owned
           WHERE account_id = 2100000002 AND item_id IN (101, 102)) <> 2 THEN
        RAISE EXCEPTION 'mixed purchase did not debit and grant the expected items';
    END IF;

    -- Insufficient mileage must roll back the diamonds debit and all grants.
    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000003,
            ARRAY[101, 102]::BIGINT[],
            ARRAY['diamonds', 'mileage']::TEXT[],
            '00000000-0000-4000-8000-000000000301'::UUID
        );
    EXCEPTION WHEN OTHERS THEN
        failed := TRUE;
    END;
    SELECT force_gems INTO v_force_gems
    FROM public.editor_account_balances WHERE account_id = 2100000003;
    SELECT mileage INTO v_mileage
    FROM public.editor_account_wallet WHERE account_id = 2100000003;
    IF NOT failed OR v_force_gems IS DISTINCT FROM 100 OR v_mileage IS DISTINCT FROM 50
       OR EXISTS (
           SELECT 1 FROM public.wardrobe_owned
           WHERE account_id = 2100000003 AND item_id IN (101, 102)
       ) THEN
        RAISE EXCEPTION 'insufficient mileage must leave balances and ownership unchanged';
    END IF;

    -- Invalid array shape, duplicate item, unknown currency, and inactive item.
    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, ARRAY[101, 102]::BIGINT[], ARRAY['diamonds']::TEXT[],
            '00000000-0000-4000-8000-000000000401'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'unequal item/currency arrays must fail'; END IF;

    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, NULL::BIGINT[], ARRAY['diamonds']::TEXT[],
            '00000000-0000-4000-8000-000000000405'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'NULL item array must fail'; END IF;

    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, ARRAY[101]::BIGINT[], NULL::TEXT[],
            '00000000-0000-4000-8000-000000000406'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'NULL currency array must fail'; END IF;

    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, '[0:0]={101}'::BIGINT[], '[0:0]={diamonds}'::TEXT[],
            '00000000-0000-4000-8000-000000000407'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'arrays with a lower bound other than one must fail'; END IF;

    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, ARRAY[102, 102]::BIGINT[], ARRAY['diamonds', 'diamonds']::TEXT[],
            '00000000-0000-4000-8000-000000000402'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'duplicate item IDs must fail'; END IF;

    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, ARRAY[101]::BIGINT[], ARRAY['credits']::TEXT[],
            '00000000-0000-4000-8000-000000000403'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'unknown currency must fail'; END IF;

    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, ARRAY[101]::BIGINT[], ARRAY[NULL]::TEXT[],
            '00000000-0000-4000-8000-000000000408'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'NULL currency value must fail'; END IF;

    failed := FALSE;
    BEGIN
        PERFORM public.wardrobe_purchase(
            2100000004, ARRAY[104]::BIGINT[], ARRAY['diamonds']::TEXT[],
            '00000000-0000-4000-8000-000000000404'::UUID
        );
    EXCEPTION WHEN OTHERS THEN failed := TRUE;
    END;
    IF NOT failed THEN RAISE EXCEPTION 'inactive catalog item must fail'; END IF;
END;
$$;

INSERT INTO characters VALUES (1,2100000001), (2,2100000002);
INSERT INTO wardrobe_item_slot VALUES (101,0), (102,1);
DO $$
DECLARE appearance bigint[] := ARRAY[101,0,0,0,0,0,0]::bigint[];
BEGIN
    IF wardrobe_save_preset(2100000001,1,0,appearance) IS DISTINCT FROM true OR
       wardrobe_save_preset(2100000001,2,0,appearance) IS DISTINCT FROM false OR
       wardrobe_save_preset(2100000001,1,0,ARRAY[0,101,0,0,0,0,0]::bigint[]) IS DISTINCT FROM false OR
       wardrobe_save_preset(2100000001,1,0,ARRAY[0,102,0,0,0,0,0]::bigint[]) IS DISTINCT FROM false THEN
        RAISE EXCEPTION 'Preset ownership or slot validation failed';
    END IF;
    IF (SELECT item_ids FROM wardrobe_preset WHERE character_id=1 AND preset_index=0) IS DISTINCT FROM appearance THEN
        RAISE EXCEPTION 'Rejected save changed the stored preset';
    END IF;
END $$;
INSERT INTO editor_account_balances(account_id,force_gems) VALUES(2100000005,1000);
INSERT INTO editor_account_wallet(account_id,mileage) VALUES(2100000005,35000);
INSERT INTO wardrobe_catalog(item_id,diamonds_price) SELECT generate_series(201,211),100;
DO $$
DECLARE r jsonb; items bigint[]; currencies text[]; failed boolean := false;
BEGIN
 SELECT array_agg(i),array_agg(CASE WHEN i<=205 THEN 'diamonds' ELSE 'mileage' END)
 INTO items,currencies FROM generate_series(201,210) i;
 r:=wardrobe_purchase(2100000005,items,currencies,'00000000-0000-4000-8000-000000000510');
 IF (r->>'diamonds')::bigint<>500 OR (r->>'mileage')::bigint<>17500 OR
    (SELECT count(*) FROM wardrobe_owned WHERE account_id=2100000005)<>10 THEN
   RAISE EXCEPTION 'Ten-item mixed-currency checkout failed';
 END IF;
 IF wardrobe_purchase(2100000005,items,currencies,'00000000-0000-4000-8000-000000000510')<>r THEN
   RAISE EXCEPTION 'Ten-item receipt replay failed';
 END IF;
 BEGIN
  PERFORM wardrobe_purchase(2100000005,items||211::bigint,currencies||ARRAY['diamonds'],'00000000-0000-4000-8000-000000000511');
 EXCEPTION WHEN OTHERS THEN failed:=true;
 END;
 IF NOT failed OR (SELECT force_gems FROM editor_account_balances WHERE account_id=2100000005)<>500 THEN
  RAISE EXCEPTION 'Oversized cart changed balance';
 END IF;
END $$;
ROLLBACK;

