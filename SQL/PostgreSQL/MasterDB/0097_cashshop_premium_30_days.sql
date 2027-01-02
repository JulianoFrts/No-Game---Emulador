-- Loja Cash, aba Pacote: dos 15 pacotes Premium da 0031 ficam so Diamante (106), Titanio (112) e Warlord (115), todos de 30 dias.
-- Saem Platina e Booster de Nivel (todos) e as versoes de 1 e 7 dias. Os outros pacotes da aba nao mudam.
-- Os slots que sobram sao renumerados na mesma ordem para nao deixar buracos na vitrine.

DO $$
DECLARE
    v_row record;
    v_slot int := 0;
BEGIN
    DELETE FROM cashshop_product
     WHERE tab_id = 0 AND item BETWEEN 2246 AND 2250
       AND package_id IN (101, 102, 103, 104, 105, 107, 108, 109, 110, 111, 113, 114);
    DELETE FROM cashshop_package k
     WHERE k.package_id IN (101, 102, 103, 104, 105, 107, 108, 109, 110, 111, 113, 114)
       AND NOT EXISTS (SELECT 1 FROM cashshop_product p WHERE p.package_id = k.package_id);

    -- Ordem crescente: o slot novo nunca passa do antigo, entao nao ha conflito no UNIQUE (tab_id, page, slot)
    FOR v_row IN SELECT id, slot FROM cashshop_product WHERE tab_id = 0 AND page = 0 ORDER BY slot LOOP
        IF v_row.slot <> v_slot THEN
            UPDATE cashshop_product SET slot = v_slot, updated_at = now() WHERE id = v_row.id;
        END IF;
        v_slot := v_slot + 1;
    END LOOP;
END $$;
