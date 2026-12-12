-- Cash Shop: Reorganize Blessing Beads in Tab 1 (Support) and update Tab 0 Packages
-- Authoritative Blessing Beads:
-- Slot 1: Pérola Abençoada - Extra (Item 1382, BeadID 8) - 30 Dias, 632 Gemas
-- Slot 2: Pérola Abençoada - Suprema (Item 33554651, BeadID 55) - 30 Dias, 632 Gemas
-- Slot 3: Pérola Abençoada - Extrema (Item 33554652, BeadID 56) - 30 Dias, 632 Gemas
-- Slot 4: Pérola Abençoada - Superior (Item 33555379, BeadID 65) - 30 Dias, 632 Gemas

DO $$
BEGIN
    -- 1. Preservar itens originais dos slots 2, 3 e 4 movendo para 25, 26 e 27 se ainda estiverem lá
    IF EXISTS (SELECT 1 FROM cashshop_product WHERE tab_id = 1 AND page = 0 AND slot = 2 AND item = 33560468) THEN
        UPDATE cashshop_product SET slot = 25 WHERE tab_id = 1 AND page = 0 AND slot = 2;
    END IF;
    IF EXISTS (SELECT 1 FROM cashshop_product WHERE tab_id = 1 AND page = 0 AND slot = 3 AND item = 6504) THEN
        UPDATE cashshop_product SET slot = 26 WHERE tab_id = 1 AND page = 0 AND slot = 3;
    END IF;
    IF EXISTS (SELECT 1 FROM cashshop_product WHERE tab_id = 1 AND page = 0 AND slot = 4 AND item = 6406) THEN
        UPDATE cashshop_product SET slot = 27 WHERE tab_id = 1 AND page = 0 AND slot = 4;
    END IF;

    -- 2. Atualizar Slot 1 para a Pérola Abençoada - Extra (Item 1382)
    UPDATE cashshop_product
    SET item = 1382,
        item_options = 0,
        duration_type = 17,
        price_gems = 632,
        enabled = true,
        raw = decode('0100660500000000000000000000000000001100000000000000000000ee1e000000000000000000000078020000' || repeat('00', 275), 'hex')
    WHERE tab_id = 1 AND page = 0 AND slot = 1;

    -- 3. Configurar Slot 2 para a Pérola Abençoada - Suprema (Item 33554651)
    INSERT INTO cashshop_product (tab_id, page, slot, enabled, item, item_options, duration_type, price_gems, package_id, purchase_limit, raw)
    VALUES (1, 0, 2, true, 33554651, 0, 17, 632, NULL, 0,
            decode('0200db0000020000000000000000000000001100000000000000000000ee1e000000000000000000000078020000' || repeat('00', 275), 'hex'))
    ON CONFLICT (tab_id, page, slot) DO UPDATE
    SET item = EXCLUDED.item, item_options = 0, duration_type = 17, price_gems = 632, enabled = true, raw = EXCLUDED.raw;

    -- 4. Configurar Slot 3 para a Pérola Abençoada - Extrema (Item 33554652)
    INSERT INTO cashshop_product (tab_id, page, slot, enabled, item, item_options, duration_type, price_gems, package_id, purchase_limit, raw)
    VALUES (1, 0, 3, true, 33554652, 0, 17, 632, NULL, 0,
            decode('0300dc0000020000000000000000000000001100000000000000000000ee1e000000000000000000000078020000' || repeat('00', 275), 'hex'))
    ON CONFLICT (tab_id, page, slot) DO UPDATE
    SET item = EXCLUDED.item, item_options = 0, duration_type = 17, price_gems = 632, enabled = true, raw = EXCLUDED.raw;

    -- 5. Configurar Slot 4 para a Pérola Abençoada - Superior (Item 33555379)
    INSERT INTO cashshop_product (tab_id, page, slot, enabled, item, item_options, duration_type, price_gems, package_id, purchase_limit, raw)
    VALUES (1, 0, 4, true, 33555379, 0, 17, 632, NULL, 0,
            decode('0400b30300020000000000000000000000001100000000000000000000ee1e000000000000000000000078020000' || repeat('00', 275), 'hex'))
    ON CONFLICT (tab_id, page, slot) DO UPDATE
    SET item = EXCLUDED.item, item_options = 0, duration_type = 17, price_gems = 632, enabled = true, raw = EXCLUDED.raw;

    -- 6. Atualizar os pacotes na Tab 0 (Pacote Elite e Recompensas Platina) substituindo item 5478 por 1382
    UPDATE cashshop_product SET item = 1382 WHERE tab_id = 0 AND item = 5478;

END $$;
