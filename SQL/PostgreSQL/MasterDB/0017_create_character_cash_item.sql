-- Cash inventory (items bought in the Item Shop waiting to be received; C2S 428 lists, C2S 419 receives). Official capture 20261031-171842.
-- duration_index is the 5 bit duration type of the item (31 = permanent, 20 = 90 days, 17 = 30 days); days is the lifetime used to
-- write the expiry date into the item when it is received (0 = permanent).
CREATE TABLE IF NOT EXISTS character_cash_item (
    id serial PRIMARY KEY,
    character_id integer NOT NULL,
    item bigint NOT NULL,
    item_options bigint NOT NULL DEFAULT 0,
    duration_index integer NOT NULL DEFAULT 31,
    days integer NOT NULL DEFAULT 0,
    purchased_at timestamptz NOT NULL DEFAULT now(),
    claimed boolean NOT NULL DEFAULT false
);
CREATE INDEX IF NOT EXISTS character_cash_item_character ON character_cash_item (character_id) WHERE NOT claimed;
GRANT SELECT, INSERT, UPDATE, DELETE ON character_cash_item TO cabal;
GRANT USAGE, SELECT ON SEQUENCE character_cash_item_id_seq TO cabal;