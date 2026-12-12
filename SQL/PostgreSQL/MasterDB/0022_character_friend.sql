-- Friends (messenger). character_friend holds both directions of an accepted friendship (one row per character); character_friend_request
-- holds the pending requests (from_id asked to_id) until they are accepted, denied or cancelled.
CREATE TABLE IF NOT EXISTS character_friend (
    character_id integer NOT NULL,
    friend_id integer NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (character_id, friend_id)
);
CREATE TABLE IF NOT EXISTS character_friend_request (
    id serial PRIMARY KEY,
    from_id integer NOT NULL,
    to_id integer NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    UNIQUE (from_id, to_id)
);
CREATE INDEX IF NOT EXISTS character_friend_request_to ON character_friend_request (to_id);
GRANT SELECT, INSERT, UPDATE, DELETE ON character_friend, character_friend_request TO cabal;
GRANT USAGE, SELECT ON SEQUENCE character_friend_request_id_seq TO cabal;
