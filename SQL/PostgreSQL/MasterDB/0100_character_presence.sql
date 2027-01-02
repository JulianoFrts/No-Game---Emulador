BEGIN;

-- Quem esta no jogo agora e de qual endereco. O WorldSvr grava na entrada e na saida; o ChatSvr e o AuctionSvr conferem aqui, porque o
-- cliente so informa o numero do personagem e poderia informar o de outro (WorldSvr/CharacterPresence.c, Shared/CharacterPresence.h).
CREATE TABLE IF NOT EXISTS public.character_presence (
    character_id INTEGER PRIMARY KEY,
    world_id INTEGER NOT NULL,
    session_ip TEXT NOT NULL,
    entered_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    left_at TIMESTAMPTZ
);

GRANT SELECT, INSERT, UPDATE ON public.character_presence TO cabal;

COMMIT;
