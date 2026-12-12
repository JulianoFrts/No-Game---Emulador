-- Seed 0005: Cash Shop Premium Services Packages (Platina, Diamante, Booster de Nível, Titânio, Warlord)
-- Offers 1d, 7d, and 30d packages in Cash Shop Tab 0 (Pacote) with rich benefit descriptions and Gem prices.

ALTER TABLE cashshop_package ADD COLUMN IF NOT EXISTS info bytea;

-- Helper to construct package binary detail (127 bytes: 105 header + 22 entry)
CREATE OR REPLACE FUNCTION _make_cashshop_package_detail(
    p_id int, p_name text, p_days int, p_item bigint, p_options bigint
) RETURNS bytea LANGUAGE plpgsql AS $$
DECLARE
    h bytea := decode('0101', 'hex');
    id_b bytea;
    name_b bytea;
    tail_h bytea;
    entry bytea;
BEGIN
    id_b := set_byte(set_byte(decode('0000', 'hex'), 0, p_id & 255), 1, (p_id >> 8) & 255);
    name_b := repeat(E'\\000', 41)::bytea;
    name_b := overlay(name_b placing convert_to(substr(p_name, 1, 40), 'LATIN1') from 1 for octet_length(convert_to(substr(p_name, 1, 40), 'LATIN1')));
    tail_h := decode('3b02', 'hex') || repeat(E'\\000', 58)::bytea;
    
    entry := set_byte(set_byte(decode('0000', 'hex'), 0, p_days & 255), 1, (p_days >> 8) & 255);
    entry := entry || set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(decode('0000000000000000', 'hex'),
        0, (p_item & 255)::int),
        1, ((p_item >> 8) & 255)::int),
        2, ((p_item >> 16) & 255)::int),
        3, ((p_item >> 24) & 255)::int),
        4, ((p_item >> 32) & 255)::int),
        5, ((p_item >> 40) & 255)::int),
        6, ((p_item >> 48) & 255)::int),
        7, ((p_item >> 56) & 255)::int);
    entry := entry || set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(decode('0000000000000000', 'hex'),
        0, (p_options & 255)::int),
        1, ((p_options >> 8) & 255)::int),
        2, ((p_options >> 16) & 255)::int),
        3, ((p_options >> 24) & 255)::int),
        4, ((p_options >> 32) & 255)::int),
        5, ((p_options >> 40) & 255)::int),
        6, ((p_options >> 48) & 255)::int),
        7, ((p_options >> 56) & 255)::int);
    entry := entry || decode('00000000', 'hex');
    RETURN h || id_b || name_b || tail_h || entry;
END;
$$;

-- Helper to construct package binary info (3512 bytes: S2C 2576 body)
CREATE OR REPLACE FUNCTION _make_cashshop_package_info(
    p_id int, p_name text, p_desc text
) RETURNS bytea LANGUAGE plpgsql AS $$
DECLARE
    res bytea := repeat(E'\\000', 3512)::bytea;
    name_b bytea;
    desc_b bytea;
BEGIN
    res := set_byte(res, 0, 1);
    res := set_byte(set_byte(set_byte(set_byte(res,
        1, (p_id & 255)),
        2, ((p_id >> 8) & 255)),
        3, ((p_id >> 16) & 255)),
        4, ((p_id >> 24) & 255));
    name_b := convert_to(substr(p_name, 1, 19), 'LATIN1');
    res := overlay(res placing name_b from 6 for octet_length(name_b));
    desc_b := convert_to(substr(p_desc, 1, 249), 'LATIN1');
    res := overlay(res placing desc_b from 507 for octet_length(desc_b));
    RETURN res;
END;
$$;

-- Helper to construct product raw record (321 bytes)
CREATE OR REPLACE FUNCTION _make_cashshop_product_raw(
    p_slot int, p_item bigint, p_options bigint, p_dur_type int, p_price bigint, p_pkg_id int
) RETURNS bytea LANGUAGE plpgsql AS $$
DECLARE
    res bytea := repeat(E'\\000', 321)::bytea;
BEGIN
    res := set_byte(set_byte(res, 0, p_slot & 255), 1, (p_slot >> 8) & 255);
    res := set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(res,
        2, (p_item & 255)::int),
        3, ((p_item >> 8) & 255)::int),
        4, ((p_item >> 16) & 255)::int),
        5, ((p_item >> 24) & 255)::int),
        6, ((p_item >> 32) & 255)::int),
        7, ((p_item >> 40) & 255)::int),
        8, ((p_item >> 48) & 255)::int),
        9, ((p_item >> 56) & 255)::int);
    res := set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(set_byte(res,
        10, (p_options & 255)::int),
        11, ((p_options >> 8) & 255)::int),
        12, ((p_options >> 16) & 255)::int),
        13, ((p_options >> 24) & 255)::int),
        14, ((p_options >> 32) & 255)::int),
        15, ((p_options >> 40) & 255)::int),
        16, ((p_options >> 48) & 255)::int),
        17, ((p_options >> 56) & 255)::int);
    res := set_byte(set_byte(set_byte(set_byte(res,
        18, p_dur_type & 255),
        19, (p_dur_type >> 8) & 255),
        20, (p_dur_type >> 16) & 255),
        21, (p_dur_type >> 24) & 255);
    res := set_byte(set_byte(set_byte(set_byte(res,
        42, (p_price & 255)::int),
        43, ((p_price >> 8) & 255)::int),
        44, ((p_price >> 16) & 255)::int),
        45, ((p_price >> 24) & 255)::int);
    IF p_pkg_id > 0 THEN
        res := set_byte(set_byte(set_byte(set_byte(res,
            314, p_pkg_id & 255),
            315, (p_pkg_id >> 8) & 255),
            316, (p_pkg_id >> 16) & 255),
            317, (p_pkg_id >> 24) & 255);
        res := set_byte(set_byte(set_byte(set_byte(res,
            318, p_pkg_id & 255),
            319, (p_pkg_id >> 8) & 255),
            320, (p_pkg_id >> 16) & 255);
    END IF;
    RETURN res;
END;
$$;

-- Shift legacy products 0..6 to 15..21 in Tab 0 (Pacote) to make room for the 15 premium cards
UPDATE cashshop_product
SET slot = slot + 15,
    raw = set_byte(set_byte(raw, 0, (slot + 15) & 255), 1, ((slot + 15) >> 8) & 255)
WHERE tab_id = 0 AND page = 0 AND slot BETWEEN 0 AND 6
  AND (package_id IS NULL OR package_id NOT BETWEEN 101 AND 115);

-- 1. Insert packages (cashshop_package)
-- Platina (Item 2247)
INSERT INTO cashshop_package (package_id, name, detail, info) VALUES
(101, 'Serviço Platina (1D)',
    _make_cashshop_package_detail(101, 'Serviço Platina (1D)', 1, 2247, 86400),
    _make_cashshop_package_info(101, 'Serviço Platina (1D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. +2 Slots e +15 Qtde Agente. EXP +25%, EXP Tec +50%, Drop +25%, WEXP +25%, AXP +25%, DG +2h. Item Ligado a Conta.')),
(102, 'Serviço Platina (7D)',
    _make_cashshop_package_detail(102, 'Serviço Platina (7D)', 7, 2247, 604800),
    _make_cashshop_package_info(102, 'Serviço Platina (7D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. +2 Slots e +15 Qtde Agente. EXP +25%, EXP Tec +50%, Drop +25%, WEXP +25%, AXP +25%, DG +2h. Item Ligado a Conta.')),
(103, 'Serviço Platina (30D)',
    _make_cashshop_package_detail(103, 'Serviço Platina (30D)', 30, 2247, 2592000),
    _make_cashshop_package_info(103, 'Serviço Platina (30D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. +2 Slots e +15 Qtde Agente. EXP +25%, EXP Tec +50%, Drop +25%, WEXP +25%, AXP +25%, DG +2h. Item Ligado a Conta.'))
ON CONFLICT (package_id) DO UPDATE SET
    name = EXCLUDED.name,
    detail = EXCLUDED.detail,
    info = EXCLUDED.info;

-- Diamante (Item 2246)
INSERT INTO cashshop_package (package_id, name, detail, info) VALUES
(104, 'Serviço Diamante (1D)',
    _make_cashshop_package_detail(104, 'Serviço Diamante (1D)', 1, 2246, 86400),
    _make_cashshop_package_info(104, 'Serviço Diamante (1D)',
        'Acesso ao Canal Premium. GPS livre. +1 Aba Inventario, +1 Armazem. +3 Slots Agente, 5 Venda Extra. EXP/AXP +50%, EXP Tec +75%, Drop +50%, WEXP +25%, DG +2h. Item Ligado a Conta.')),
(105, 'Serviço Diamante (7D)',
    _make_cashshop_package_detail(105, 'Serviço Diamante (7D)', 7, 2246, 604800),
    _make_cashshop_package_info(105, 'Serviço Diamante (7D)',
        'Acesso ao Canal Premium. GPS livre. +1 Aba Inventario, +1 Armazem. +3 Slots Agente, 5 Venda Extra. EXP/AXP +50%, EXP Tec +75%, Drop +50%, WEXP +25%, DG +2h. Item Ligado a Conta.')),
(106, 'Serviço Diamante (30D)',
    _make_cashshop_package_detail(106, 'Serviço Diamante (30D)', 30, 2246, 2592000),
    _make_cashshop_package_info(106, 'Serviço Diamante (30D)',
        'Acesso ao Canal Premium. GPS livre. +1 Aba Inventario, +1 Armazem. +3 Slots Agente, 5 Venda Extra. EXP/AXP +50%, EXP Tec +75%, Drop +50%, WEXP +25%, DG +2h. Item Ligado a Conta.'))
ON CONFLICT (package_id) DO UPDATE SET
    name = EXCLUDED.name,
    detail = EXCLUDED.detail,
    info = EXCLUDED.info;

-- Booster de Nível (Item 2248)
INSERT INTO cashshop_package (package_id, name, detail, info) VALUES
(107, 'Booster Nível (1D)',
    _make_cashshop_package_detail(107, 'Booster Nível (1D)', 1, 2248, 86400),
    _make_cashshop_package_info(107, 'Booster Nível (1D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. EXP +100%, EXP Tec +50%, Drop +100%, DG +2h. Bônus em todos personagens do servidor. Item Ligado a Conta.')),
(108, 'Booster Nível (7D)',
    _make_cashshop_package_detail(108, 'Booster Nível (7D)', 7, 2248, 604800),
    _make_cashshop_package_info(108, 'Booster Nível (7D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. EXP +100%, EXP Tec +50%, Drop +100%, DG +2h. Bônus em todos personagens do servidor. Item Ligado a Conta.')),
(109, 'Booster Nível (30D)',
    _make_cashshop_package_detail(109, 'Booster Nível (30D)', 30, 2248, 2592000),
    _make_cashshop_package_info(109, 'Booster Nível (30D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. EXP +100%, EXP Tec +50%, Drop +100%, DG +2h. Bônus em todos personagens do servidor. Item Ligado a Conta.'))
ON CONFLICT (package_id) DO UPDATE SET
    name = EXCLUDED.name,
    detail = EXCLUDED.detail,
    info = EXCLUDED.info;

-- Titânio (Item 2249)
INSERT INTO cashshop_package (package_id, name, detail, info) VALUES
(110, 'Serviço Titânio (1D)',
    _make_cashshop_package_detail(110, 'Serviço Titânio (1D)', 1, 2249, 86400),
    _make_cashshop_package_info(110, 'Serviço Titânio (1D)',
        'Super Bônus: +4 Abas Inventário, +1 Armazém, Armazém Remoto. EXP +400%, EXP Asa Arcana +400%, WEXP +400%, Taxa Drop +200%. Bônus na Conta. Item Ligado a Conta.')),
(111, 'Serviço Titânio (7D)',
    _make_cashshop_package_detail(111, 'Serviço Titânio (7D)', 7, 2249, 604800),
    _make_cashshop_package_info(111, 'Serviço Titânio (7D)',
        'Super Bônus: +4 Abas Inventário, +1 Armazém, Armazém Remoto. EXP +400%, EXP Asa Arcana +400%, WEXP +400%, Taxa Drop +200%. Bônus na Conta. Item Ligado a Conta.')),
(112, 'Serviço Titânio (30D)',
    _make_cashshop_package_detail(112, 'Serviço Titânio (30D)', 30, 2249, 2592000),
    _make_cashshop_package_info(112, 'Serviço Titânio (30D)',
        'Super Bônus: +4 Abas Inventário, +1 Armazém, Armazém Remoto. EXP +400%, EXP Asa Arcana +400%, WEXP +400%, Taxa Drop +200%. Bônus na Conta. Item Ligado a Conta.'))
ON CONFLICT (package_id) DO UPDATE SET
    name = EXCLUDED.name,
    detail = EXCLUDED.detail,
    info = EXCLUDED.info;

-- Warlord (Item 2250)
INSERT INTO cashshop_package (package_id, name, detail, info) VALUES
(113, 'Serviço Warlord (1D)',
    _make_cashshop_package_detail(113, 'Serviço Warlord (1D)', 1, 2250, 86400),
    _make_cashshop_package_info(113, 'Serviço Warlord (1D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. Taxa Drop +100%, WEXP +100%, DG +2h. Bônus em todos personagens da conta. Item Ligado a Conta.')),
(114, 'Serviço Warlord (7D)',
    _make_cashshop_package_detail(114, 'Serviço Warlord (7D)', 7, 2250, 604800),
    _make_cashshop_package_info(114, 'Serviço Warlord (7D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. Taxa Drop +100%, WEXP +100%, DG +2h. Bônus em todos personagens da conta. Item Ligado a Conta.')),
(115, 'Serviço Warlord (30D)',
    _make_cashshop_package_detail(115, 'Serviço Warlord (30D)', 30, 2250, 2592000),
    _make_cashshop_package_info(115, 'Serviço Warlord (30D)',
        'Acesso ao Canal Premium. GPS livre. +2 Abas Inventario, +1 Armazem. Taxa Drop +100%, WEXP +100%, DG +2h. Bônus em todos personagens da conta. Item Ligado a Conta.'))
ON CONFLICT (package_id) DO UPDATE SET
    name = EXCLUDED.name,
    detail = EXCLUDED.detail,
    info = EXCLUDED.info;

-- 2. Insert products in Tab 0 (Pacote), Page 0, Slots 0..14
INSERT INTO cashshop_product (tab_id, page, slot, enabled, item, item_options, duration_type, price_gems, package_id, purchase_limit, raw) VALUES
-- Platina: slots 0, 1, 2 (50, 250, 800)
(0, 0, 0,  true, 2247, 86400,   9,  50,   101, 0, _make_cashshop_product_raw(0,  2247, 86400,   9,  50,   101)),
(0, 0, 1,  true, 2247, 604800,  12, 250,  102, 0, _make_cashshop_product_raw(1,  2247, 604800,  12, 250,  102)),
(0, 0, 2,  true, 2247, 2592000, 17, 800,  103, 0, _make_cashshop_product_raw(2,  2247, 2592000, 17, 800,  103)),
-- Diamante: slots 3, 4, 5 (50, 250, 800)
(0, 0, 3,  true, 2246, 86400,   9,  50,   104, 0, _make_cashshop_product_raw(3,  2246, 86400,   9,  50,   104)),
(0, 0, 4,  true, 2246, 604800,  12, 250,  105, 0, _make_cashshop_product_raw(4,  2246, 604800,  12, 250,  105)),
(0, 0, 5,  true, 2246, 2592000, 17, 800,  106, 0, _make_cashshop_product_raw(5,  2246, 2592000, 17, 800,  106)),
-- Booster de Nível: slots 6, 7, 8 (50, 250, 800)
(0, 0, 6,  true, 2248, 86400,   9,  50,   107, 0, _make_cashshop_product_raw(6,  2248, 86400,   9,  50,   107)),
(0, 0, 7,  true, 2248, 604800,  12, 250,  108, 0, _make_cashshop_product_raw(7,  2248, 604800,  12, 250,  108)),
(0, 0, 8,  true, 2248, 2592000, 17, 800,  109, 0, _make_cashshop_product_raw(8,  2248, 2592000, 17, 800,  109)),
-- Titânio: slots 9, 10, 11 (80, 380, 1200)
(0, 0, 9,  true, 2249, 86400,   9,  80,   110, 0, _make_cashshop_product_raw(9,  2249, 86400,   9,  80,   110)),
(0, 0, 10, true, 2249, 604800,  12, 380,  111, 0, _make_cashshop_product_raw(10, 2249, 604800,  12, 380,  111)),
(0, 0, 11, true, 2249, 2592000, 17, 1200, 112, 0, _make_cashshop_product_raw(11, 2249, 2592000, 17, 1200, 112)),
-- Warlord: slots 12, 13, 14 (80, 380, 1200)
(0, 0, 12, true, 2250, 86400,   9,  80,   113, 0, _make_cashshop_product_raw(12, 2250, 86400,   9,  80,   113)),
(0, 0, 13, true, 2250, 604800,  12, 380,  114, 0, _make_cashshop_product_raw(13, 2250, 604800,  12, 380,  114)),
(0, 0, 14, true, 2250, 2592000, 17, 1200, 115, 0, _make_cashshop_product_raw(14, 2250, 2592000, 17, 1200, 115))
ON CONFLICT (tab_id, page, slot) DO UPDATE SET
    enabled = EXCLUDED.enabled,
    item = EXCLUDED.item,
    item_options = EXCLUDED.item_options,
    duration_type = EXCLUDED.duration_type,
    price_gems = EXCLUDED.price_gems,
    package_id = EXCLUDED.package_id,
    purchase_limit = EXCLUDED.purchase_limit,
    raw = EXCLUDED.raw,
    updated_at = now();

-- 3. Ensure items are active in premium_item_catalog
INSERT INTO premium_item_catalog (item_id, service_type, duration_seconds, active) VALUES
(2246, 7,  2592000, true), -- Diamante
(2247, 1,  2592000, true), -- Platina
(2248, 5,  2592000, true), -- Booster de Nível
(2249, 8,  2592000, true), -- Titânio
(2250, 15, 2592000, true)  -- Warlord
ON CONFLICT (item_id) DO UPDATE SET
    service_type = EXCLUDED.service_type,
    duration_seconds = EXCLUDED.duration_seconds,
    active = EXCLUDED.active;

-- Drop temporary helper functions
DROP FUNCTION IF EXISTS _make_cashshop_package_detail(int, text, int, bigint, bigint);
DROP FUNCTION IF EXISTS _make_cashshop_package_info(int, text, text);
DROP FUNCTION IF EXISTS _make_cashshop_product_raw(int, bigint, bigint, int, bigint, int);
