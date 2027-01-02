-- Quick view checkbox of the quest window (C2S 2175 carries quest index and the new state), per character and quest.
CREATE TABLE IF NOT EXISTS character_quest_tracking (
    character_id integer NOT NULL,
    quest_index integer NOT NULL,
    tracked boolean NOT NULL,
    PRIMARY KEY (character_id, quest_index)
);
GRANT SELECT, INSERT, UPDATE ON character_quest_tracking TO cabal;
