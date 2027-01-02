-- Tipo de carta de sistema do cliente (0 = comum): titulo e remetente saem dos textos do cliente, com o nome em destaque.
-- 5 = Recompensa de Guerra de Missao, 9 = Carta de recompensa de Calabouco, 12 = Mudanca de Estilo de Batalha.
ALTER TABLE character_mail ADD COLUMN IF NOT EXISTS kind smallint NOT NULL DEFAULT 0;
UPDATE character_mail SET kind = CASE title
        WHEN 'Missao de Guerra' THEN 5
        WHEN 'Recompensa Diaria de Calabouco' THEN 9
        ELSE 12
    END
WHERE kind = 0 AND sender_id = 0 AND title IN ('Missao de Guerra', 'Recompensa Diaria de Calabouco', 'Estilo de Luta');
