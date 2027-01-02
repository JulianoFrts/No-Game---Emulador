-- Loja Cash: Sets de Aprimoramento (999 unidades) e materiais de criacao, 1 Diamante (Gem) cada.
-- Aba 4 (Aprimoramento): os 7 Sets de Nucleo, que empilham ate 999 no cliente (item.enc MaxStack 999).
-- Itens de Craft: aba 2 com o nome "Itens de Craft" quando ela esta vazia; se ja tem produtos, entram na aba 4.
-- Os materiais sao do tipo 18 (quantidade em 7 bits), entao cada compra entrega 127, o maximo de uma pilha.
-- Nenhum produto existente e alterado: os novos entram depois do ultimo slot da aba, e um item que ja esteja nela e pulado.

DO $$
DECLARE
    v_craft_tab smallint := 4;
    v_row record;
    v_slot int;
BEGIN
    UPDATE cashshop_tab SET enabled = true WHERE tab_id = 4;
    IF NOT EXISTS (SELECT 1 FROM cashshop_product WHERE tab_id = 2) THEN
        v_craft_tab := 2;
        UPDATE cashshop_tab SET name = 'Itens de Craft', enabled = true WHERE tab_id = 2;
    END IF;

    FOR v_row IN
        SELECT 4::smallint AS tab_id, item, 999::bigint AS amount, 0 AS part, n
          FROM unnest(ARRAY[
            33556512, 33556513, 33556514, 33556515, 33556516, -- Set de Nucleo de Aprimoramento: Baixo, Medio, Alto, Altissimo, Extremo
            33556517,                                         -- Set de Nucleo do Caos
            33556518                                          -- Set de Nucleo Divino
          ]::bigint[]) WITH ORDINALITY AS s(item, n)
        UNION ALL
        SELECT v_craft_tab, item, 127::bigint, 1, n
          FROM unnest(ARRAY[
            605, 606, 607, 608, 609, 610, 2810, 611, 612, 2812, 613, 614, 33555351, 33556419, 33557521,               -- Nucleo do Quartzo
            615, 616, 617, 618, 619, 620, 621, 2811, 622, 623, 624, 625, 33555350, 33556418, 33557520, 2813,          -- Nucleo do Material
            3897, 3898, 3899, 3900, 3901, 3902, 1200, 1201, 33555044, 33555352, 33556420, 33557522,                   -- Nucleo Astral
            628, 629, 630, 631, 635                                                                                    -- Pedacos, Cristais e Circuito de Extensao
          ]::bigint[]) WITH ORDINALITY AS c(item, n)
        ORDER BY part, n
    LOOP
        CONTINUE WHEN EXISTS (SELECT 1 FROM cashshop_product
            WHERE tab_id = v_row.tab_id AND page = 0 AND item = v_row.item AND item_options = v_row.amount);
        SELECT COALESCE(MAX(slot) + 1, 0) INTO v_slot FROM cashshop_product WHERE tab_id = v_row.tab_id AND page = 0;
        IF v_slot > 127 THEN
            RAISE NOTICE 'Loja Cash: aba % cheia, item % nao incluido', v_row.tab_id, v_row.item;
            CONTINUE;
        END IF;
        -- O servidor grava slot, item, opcoes, duracao e preco por cima do registro (CashShopFillRecord); aqui so o fixo da captura oficial
        INSERT INTO cashshop_product (tab_id, page, slot, enabled, item, item_options, duration_type, price_gems, package_id, purchase_limit, raw)
        VALUES (v_row.tab_id, 0, v_slot, true, v_row.item, v_row.amount, 31, 1, NULL, 0,
                decode(repeat('00', 29) || 'ee1e' || repeat('00', 290), 'hex'));
    END LOOP;
END $$;
