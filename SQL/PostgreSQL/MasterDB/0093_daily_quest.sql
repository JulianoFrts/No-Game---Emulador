BEGIN;

-- Quests diarias entregues (EP42, WorldSvr/DailyQuest.c). period = numero do dia, que vira as 13:00 UTC (10:00 de Brasilia), igual
-- as missoes diarias do Passe. So a linha do periodo atual conta.
CREATE TABLE IF NOT EXISTS public.character_daily_quest (
    character_id INTEGER NOT NULL,
    quest_id INTEGER NOT NULL CHECK (quest_id > 0),
    period INTEGER NOT NULL,
    clears INTEGER NOT NULL CHECK (clears > 0),
    PRIMARY KEY (character_id, quest_id)
);

GRANT SELECT, INSERT, UPDATE, DELETE ON public.character_daily_quest TO cabal;

COMMIT;
