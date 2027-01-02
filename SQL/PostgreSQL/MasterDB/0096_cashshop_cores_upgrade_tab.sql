-- Loja Cash: Nucleos Arcano e Perfeito x10 saem da aba Pacote e viram produtos comuns da aba 4 (Aprimoramento).
-- item_options = 10 e a quantidade: o servidor entrega 10 unidades avulsas (CashShopLooseUnits, WorldSvr/CashShopQuantity.h).
-- So mexe nos seis produtos e pacotes criados pela 0095.

DO $$
DECLARE
    v_row record;
    v_slot int;
BEGIN
    FOR v_row IN
        SELECT p.id, k.package_id
          FROM cashshop_product p
          JOIN cashshop_package k ON k.package_id = p.package_id
          JOIN (VALUES
            (2::bigint,        'Núcleo Arcano (Alto) x10'),
            (1215::bigint,     'Núcleo Arcano (Altíssimo) x10'),
            (33556421::bigint, 'Núcleo Arcano (Extremo) x10'),
            (1426::bigint,     'Núcleo Perfeito (Alto) x10'),
            (632::bigint,      'Núcleo Perfeito (Altíssimo) x10'),
            (33556431::bigint, 'Núcleo Perfeito (Extremo) x10')
          ) AS n(item, name) ON n.item = p.item AND n.name = k.name
         WHERE p.tab_id = 0 AND p.page = 0
         ORDER BY p.slot
    LOOP
        SELECT COALESCE(MAX(slot) + 1, 0) INTO v_slot FROM cashshop_product WHERE tab_id = 4 AND page = 0;
        UPDATE cashshop_product
           SET tab_id = 4, slot = v_slot, item_options = 10, package_id = NULL, updated_at = now()
         WHERE id = v_row.id;
        DELETE FROM cashshop_package k WHERE k.package_id = v_row.package_id
           AND NOT EXISTS (SELECT 1 FROM cashshop_product p WHERE p.package_id = k.package_id);
    END LOOP;
END $$;
