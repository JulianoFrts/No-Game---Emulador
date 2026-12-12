BEGIN;

CREATE TABLE IF NOT EXISTS public.guild_treasure_claims (
    guild_id INTEGER NOT NULL REFERENCES public.guilds(id) ON DELETE CASCADE,
    box_id BIGINT NOT NULL,
    character_id INTEGER NOT NULL REFERENCES public.characters(id) ON DELETE CASCADE,
    claimed_at BIGINT NOT NULL DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint,
    PRIMARY KEY (guild_id, box_id, character_id)
);

CREATE INDEX IF NOT EXISTS guild_treasure_claims_char_idx
    ON public.guild_treasure_claims (character_id, guild_id, box_id);

GRANT SELECT, INSERT, UPDATE, DELETE ON TABLE public.guild_treasure_claims TO cabal;

COMMIT;
