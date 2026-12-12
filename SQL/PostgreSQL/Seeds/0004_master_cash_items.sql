-- Seed MasterDB Cash Inventory (character_cash_item) for Character Juliano (ID 1)
-- 5 Premium Services (Type 79) - 30 days
INSERT INTO character_cash_item (character_id, item, item_options, duration_index, days, claimed) VALUES
(1, 2246, 0, 12, 30, false), -- Pérola Abençoada - Diamante (Serviço Diamante)
(1, 2247, 0, 12, 30, false), -- Pérola Abençoada - Platina (Serviço Platina)
(1, 2248, 0, 12, 30, false), -- Pérola Abençoada - Booster de Nível (Booster de Nível)
(1, 2249, 0, 12, 30, false), -- Pérola Abençoada - Titânio (Serviço Titânio)
(1, 2250, 0, 12, 30, false), -- Pérola Abençoada - Warlord (Serviço Warlord)

-- Blessing Beads (Type 38) de Teste - 1 dia
(1, 1382, 0, 9, 1, false),  -- Pérola Abençoada - Extra (Plus)
(1, 920,  0, 9, 1, false),  -- Pérola Abençoada - Taxa de Drop (50%)
(1, 917,  0, 9, 1, false),  -- Pérola Abençoada - EXP (25%)
(1, 1440, 0, 9, 1, false);  -- Pérola Abençoada - EXP Técnica (+50%)

SELECT pg_catalog.setval('character_cash_item_id_seq', (SELECT GREATEST(MAX(id), 10) FROM character_cash_item), true);
