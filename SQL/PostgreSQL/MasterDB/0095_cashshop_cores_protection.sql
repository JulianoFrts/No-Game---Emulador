-- Loja Cash: Protecao Especial x10 (aba Aprimoramento) e Nucleos Arcano e Perfeito x10 (aba Pacote), 1 Diamante cada.
-- Os nucleos avulsos nao empilham no cliente (item.enc MaxStack 0): o x10 e um pacote com 10 unidades, e so a aba 0 entrega pacote
-- (WorldSvr/OnGetCashBalance.c). A Protecao (tipo 93) empilha ate 999.
-- Tambem corrige os materiais de criacao da 0094: craft.xml/request.xml pedem a opcao 1, guardada acima dos 7 bits da quantidade
-- (1 << 7 | 127 = 255); com 127 puro o cliente nao reconhece o material na receita.

DO $$
DECLARE
    v_raw bytea := decode(repeat('00', 29) || 'ee1e' || repeat('00', 290), 'hex');
    v_row record;
    v_slot int;
    v_pkg int;
    v_detail bytea;
    v_info bytea;
    v_item bytea;
    v_name bytea;
    v_text bytea;
BEGIN
    UPDATE cashshop_product SET item_options = 255, updated_at = now()
     WHERE tab_id IN (2, 4) AND page = 0 AND item_options = 127 AND duration_type = 31 AND price_gems = 1
       AND item IN (605, 606, 607, 608, 609, 610, 2810, 611, 612, 2812, 613, 614, 33555351, 33556419, 33557521,
                    615, 616, 617, 618, 619, 620, 621, 2811, 622, 623, 624, 625, 33555350, 33556418, 33557520, 2813,
                    3897, 3898, 3899, 3900, 3901, 3902, 1200, 1201, 33555044, 33555352, 33556420, 33557522,
                    628, 629, 630, 631, 635);

    -- Protecao Especial: Alto, Altissimo, Extremo
    FOR v_row IN SELECT item FROM unnest(ARRAY[2380, 2381, 33556432]::bigint[]) WITH ORDINALITY AS p(item, n) ORDER BY n LOOP
        CONTINUE WHEN EXISTS (SELECT 1 FROM cashshop_product WHERE tab_id = 4 AND page = 0 AND item = v_row.item AND item_options = 10);
        SELECT COALESCE(MAX(slot) + 1, 0) INTO v_slot FROM cashshop_product WHERE tab_id = 4 AND page = 0;
        INSERT INTO cashshop_product (tab_id, page, slot, enabled, item, item_options, duration_type, price_gems, package_id, purchase_limit, raw)
        VALUES (4, 0, v_slot, true, v_row.item, 10, 31, 1, NULL, 0, v_raw);
    END LOOP;

    -- Pacotes de 10 nucleos: nome completo no detalhe (40 letras) e nome curto no painel (19 letras)
    FOR v_row IN
        SELECT * FROM (VALUES
            (1, 2::bigint,        'Núcleo Arcano (Alto) x10',        'Arcano Alto x10'),
            (2, 1215::bigint,     'Núcleo Arcano (Altíssimo) x10',   'Arcano Altis. x10'),
            (3, 33556421::bigint, 'Núcleo Arcano (Extremo) x10',     'Arcano Extremo x10'),
            (4, 1426::bigint,     'Núcleo Perfeito (Alto) x10',      'Perfeito Alto x10'),
            (5, 632::bigint,      'Núcleo Perfeito (Altíssimo) x10', 'Perfeito Altis x10'),
            (6, 33556431::bigint, 'Núcleo Perfeito (Extremo) x10',   'Perfeito Extr. x10')
        ) AS k(n, item, name, short_name) ORDER BY n
    LOOP
        CONTINUE WHEN EXISTS (SELECT 1 FROM cashshop_package WHERE name = v_row.name);
        SELECT GREATEST(200, COALESCE(MAX(package_id), 0)) + 1 INTO v_pkg FROM cashshop_package;
        SELECT COALESCE(MAX(slot) + 1, 0) INTO v_slot FROM cashshop_product WHERE tab_id = 0 AND page = 0;

        -- Corpo do S2C 2622: 01, quantidade de itens, id, nome (41), fixo (60) e um registro de 22 bytes por item.
        -- Registro: dias (0 = permanente), item, opcoes e tipo de duracao.
        v_item := decode('0000', 'hex');
        FOR i IN 0..7 LOOP
            v_item := v_item || set_byte('\x00'::bytea, 0, ((v_row.item >> (i * 8)) & 255)::int);
        END LOOP;
        v_item := v_item || decode(repeat('00', 12), 'hex');

        v_name := convert_to(v_row.name, 'LATIN1');
        v_detail := decode('010a', 'hex') || set_byte(set_byte('\x0000'::bytea, 0, v_pkg & 255), 1, (v_pkg >> 8) & 255)
                 || v_name || decode(repeat('00', 41 - length(v_name)), 'hex') || decode('3b02' || repeat('00', 58), 'hex');
        FOR i IN 1..10 LOOP
            v_detail := v_detail || v_item;
        END LOOP;

        -- Corpo do S2C 2576: 01, id (4), nome no byte 5 e descricao no byte 506
        v_name := convert_to(v_row.short_name, 'LATIN1');
        v_text := convert_to('Contém 10 unidades de ' || replace(v_row.name, ' x10', '') || '.', 'LATIN1');
        v_info := set_byte(decode(repeat('00', 3512), 'hex'), 0, 1);
        v_info := set_byte(set_byte(v_info, 1, v_pkg & 255), 2, (v_pkg >> 8) & 255);
        v_info := overlay(v_info PLACING v_name FROM 6 FOR length(v_name));
        v_info := overlay(v_info PLACING v_text FROM 507 FOR length(v_text));

        INSERT INTO cashshop_package (package_id, name, detail, info) VALUES (v_pkg, v_row.name, v_detail, v_info);
        INSERT INTO cashshop_product (tab_id, page, slot, enabled, item, item_options, duration_type, price_gems, package_id, purchase_limit, raw)
        VALUES (0, 0, v_slot, true, v_row.item, 1, 31, 1, v_pkg, 0, v_raw);
    END LOOP;
END $$;
