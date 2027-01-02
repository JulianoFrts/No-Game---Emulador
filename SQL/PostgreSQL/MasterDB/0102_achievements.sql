BEGIN;

-- Conquistas (EP42, WorldSvr/Achievement.c). As compartilhadas (categorias 10 e 13) sao da conta: owner_id = conta e shared = true;
-- as outras sao do personagem. Os titulos ganhos nao tem tabela: saem das recompensas ja alcancadas de cada conquista.
CREATE TABLE IF NOT EXISTS public.character_achievements (
    owner_id INTEGER NOT NULL,
    shared BOOLEAN NOT NULL,
    achievement_id INTEGER NOT NULL CHECK (achievement_id > 0),
    progress INTEGER NOT NULL CHECK (progress >= 0),
    steps BIGINT NOT NULL DEFAULT 0, -- passos ja cumpridos de uma conquista com varios passos
    PRIMARY KEY (owner_id, shared, achievement_id)
);

-- Titulos equipados: exibicao, evento, guerra/PVP e habilidade. 0 = vazio.
CREATE TABLE IF NOT EXISTS public.character_title_slots (
    character_id INTEGER PRIMARY KEY REFERENCES public.characters(id) ON DELETE CASCADE,
    slot_display INTEGER NOT NULL DEFAULT 0,
    slot_event INTEGER NOT NULL DEFAULT 0,
    slot_war INTEGER NOT NULL DEFAULT 0,
    slot_skill INTEGER NOT NULL DEFAULT 0
);

GRANT SELECT, INSERT, UPDATE ON public.character_achievements TO cabal;
GRANT SELECT, INSERT, UPDATE ON public.character_title_slots TO cabal;

COMMIT;
