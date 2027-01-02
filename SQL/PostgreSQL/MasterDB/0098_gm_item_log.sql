BEGIN;

-- Registro dos itens criados, editados e apagados por GM (WorldSvr/GMItems.c). slot conta de 0, como no inventario salvo.
-- item_* = serial do item (indice + refino + vinculo...); NULL em item_before = criado, NULL em item_after = apagado.
CREATE TABLE IF NOT EXISTS public.gm_item_log (
    id BIGSERIAL PRIMARY KEY,
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    gm_account_id INTEGER NOT NULL,
    gm_character_id INTEGER NOT NULL,
    target_character_id INTEGER NOT NULL,
    action TEXT NOT NULL CHECK (action IN ('add', 'edit', 'del')),
    slot INTEGER NOT NULL,
    quantity INTEGER NOT NULL,
    item_before NUMERIC(20, 0),
    options_before NUMERIC(20, 0),
    item_after NUMERIC(20, 0),
    options_after NUMERIC(20, 0)
);

CREATE INDEX IF NOT EXISTS gm_item_log_target_idx ON public.gm_item_log (target_character_id, id);

-- So inserir e ler: o servidor nao apaga nem altera o registro
GRANT SELECT, INSERT ON public.gm_item_log TO cabal;
GRANT USAGE, SELECT ON SEQUENCE public.gm_item_log_id_seq TO cabal;

COMMIT;
