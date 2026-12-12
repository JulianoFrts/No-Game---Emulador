-- ============================================================================
-- Migracao: Corrigir itens de Cash Shop com duracao invalida no inventario
-- Problema: duration_index=31 (permanente) com days>0, ou duration_index=0 com days>0
-- Esses itens travam o inventario do cliente (Juliano e outros personagens)
-- ============================================================================

-- 1. Corrigir duration_index=31 (permanente) com days > 0
-- Recalcula para o menor indice time-limited que cobre os dias
UPDATE character_cash_item
SET duration_index = CASE
    WHEN days >= 365 THEN 25
    WHEN days >= 270 THEN 24
    WHEN days >= 180 THEN 23
    WHEN days >= 120 THEN 22
    WHEN days >= 100 THEN 21
    WHEN days >= 90 THEN 20
    WHEN days >= 60 THEN 19
    WHEN days >= 45 THEN 18
    WHEN days >= 30 THEN 17
    WHEN days >= 20 THEN 16
    WHEN days >= 15 THEN 15
    WHEN days >= 14 THEN 14
    WHEN days >= 10 THEN 13
    WHEN days >= 7 THEN 12
    WHEN days >= 5 THEN 11
    WHEN days >= 3 THEN 10
    WHEN days >= 1 THEN 9
    ELSE 31
END
WHERE duration_index = 31 AND days > 0;

-- 2. Corrigir duration_index=0 (indefinido) com days > 0
UPDATE character_cash_item
SET duration_index = CASE
    WHEN days >= 365 THEN 25
    WHEN days >= 270 THEN 24
    WHEN days >= 180 THEN 23
    WHEN days >= 120 THEN 22
    WHEN days >= 100 THEN 21
    WHEN days >= 90 THEN 20
    WHEN days >= 60 THEN 19
    WHEN days >= 45 THEN 18
    WHEN days >= 30 THEN 17
    WHEN days >= 20 THEN 16
    WHEN days >= 15 THEN 15
    WHEN days >= 14 THEN 14
    WHEN days >= 10 THEN 13
    WHEN days >= 7 THEN 12
    WHEN days >= 5 THEN 11
    WHEN days >= 3 THEN 10
    WHEN days >= 1 THEN 9
    ELSE 31
END
WHERE duration_index = 0 AND days > 0;

-- 3. Listar itens corrigidos para auditoria
SELECT id, character_id, item, item_options, duration_index, days
FROM character_cash_item
WHERE (duration_index = 31 AND days > 0)
   OR (duration_index = 0 AND days > 0)
ORDER BY character_id, id;

-- ============================================================================
-- Fim da migracao
-- ============================================================================
