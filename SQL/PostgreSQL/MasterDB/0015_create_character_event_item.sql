-- Event inventory (S2C 2080 on the ChatSvr, record layout from the official capture 20261031-143952): items an event or a GM
-- granted to a character, waiting to be received. `label` is the text the list shows (e.g. "Recompensa de Login").
CREATE TABLE IF NOT EXISTS character_event_item (
    id serial PRIMARY KEY,
    character_id integer NOT NULL,
    item bigint NOT NULL,
    item_options bigint NOT NULL DEFAULT 0,
    kind integer NOT NULL DEFAULT 17,
    label text NOT NULL DEFAULT '',
    received_at timestamptz NOT NULL DEFAULT now(),
    expires_at timestamptz,
    claimed boolean NOT NULL DEFAULT false
);
CREATE INDEX IF NOT EXISTS character_event_item_character ON character_event_item (character_id) WHERE NOT claimed;
GRANT SELECT, INSERT, UPDATE, DELETE ON character_event_item TO cabal;
GRANT USAGE, SELECT ON SEQUENCE character_event_item_id_seq TO cabal;