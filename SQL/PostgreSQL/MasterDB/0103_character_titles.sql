BEGIN;

-- Titulos dados direto ao personagem (WorldSvr/Achievement.c): os de evento, guilda e ranking nao tem conquista que os entregue.
-- Os de conquista continuam saindo de character_achievements.
CREATE TABLE IF NOT EXISTS public.character_titles (
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    title_id INTEGER NOT NULL CHECK (title_id BETWEEN 1 AND 65535),
    PRIMARY KEY (character_id, title_id)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON public.character_titles TO cabal;

COMMIT;
