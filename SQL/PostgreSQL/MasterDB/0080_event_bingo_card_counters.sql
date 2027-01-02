BEGIN;

-- Bingo CABALIDAYS: contadores do cliente (bytes 1 e 2 do estado no S2C 1003).
-- refresh_count: vezes que o jogador usou "Atualizar"; card_shift: vezes que usou "Mudar cartela" (desloca o quadro no rodizio dos periodos).
ALTER TABLE public.event_bingo_state
    ADD COLUMN IF NOT EXISTS refresh_count INTEGER NOT NULL DEFAULT 0 CHECK (refresh_count BETWEEN 0 AND 255),
    ADD COLUMN IF NOT EXISTS card_shift INTEGER NOT NULL DEFAULT 0 CHECK (card_shift BETWEEN 0 AND 255);

COMMIT;
