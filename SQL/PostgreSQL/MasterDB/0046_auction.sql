-- Auction house (AgentShop). Protocol: docs/LEILAO-EP42.md (official capture 20261117-092040).
-- Listings belong to the account (the client addresses them by account id and slot, C2S 969/S2C 111); the WorldSvr registers,
-- buys, cancels and collects (C2S 969-973) and the AuctionSvr only reads (S2C 111/112, prices) and keeps the search bookmarks.
CREATE TABLE IF NOT EXISTS auction_market_item (
    item_id bigint NOT NULL,
    item_opt bigint NOT NULL DEFAULT 0,
    g2 integer NOT NULL,
    g3 integer NOT NULL,
    g4 integer NOT NULL,
    PRIMARY KEY (item_id, item_opt)
);

-- One row per listing slot. item/item_unknown/item_options/item_duration are the RTItemSlot fields of one lot (every lot of a listing is
-- the same inventory slot content); quantity is the number of lots still for sale, sold the lots sold since the seller last collected,
-- proceeds the Alz of those sales (gross, the commission is taken when collected with C2S 972).
CREATE TABLE IF NOT EXISTS auction_item (
    id serial PRIMARY KEY,
    account_id integer NOT NULL,
    slot integer NOT NULL,
    character_id integer NOT NULL,
    seller_name text NOT NULL DEFAULT '',
    item bigint NOT NULL,
    item_unknown bigint NOT NULL DEFAULT 0,
    item_options bigint NOT NULL DEFAULT 0,
    item_duration bigint NOT NULL DEFAULT 0,
    quantity integer NOT NULL,
    sold integer NOT NULL DEFAULT 0,
    proceeds bigint NOT NULL DEFAULT 0,
    price_type integer NOT NULL DEFAULT 0,
    price bigint NOT NULL,
    g2 integer NOT NULL,
    g3 integer NOT NULL,
    g4 integer NOT NULL,
    registered_at timestamptz NOT NULL DEFAULT now(),
    expires_at timestamptz NOT NULL,
    UNIQUE (account_id, slot),
    CHECK (quantity >= 0 AND sold >= 0 AND proceeds >= 0 AND price > 0)
);
CREATE INDEX IF NOT EXISTS auction_item_search ON auction_item (g2, g3, g4, price) WHERE quantity > 0;

-- Every sale, for the average price (C2S 2001)
CREATE TABLE IF NOT EXISTS auction_sale (
    id serial PRIMARY KEY,
    item bigint NOT NULL,
    item_options bigint NOT NULL,
    price bigint NOT NULL,
    quantity integer NOT NULL,
    seller_account_id integer NOT NULL,
    buyer_character_id integer NOT NULL,
    sold_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS auction_sale_item ON auction_sale (item, item_options, sold_at);

-- Saved searches of the account (S2C 2002, C2S 2003/2004)
CREATE TABLE IF NOT EXISTS auction_bookmark (
    account_id integer NOT NULL,
    slot integer NOT NULL,
    category bytea NOT NULL,
    description text NOT NULL DEFAULT '',
    PRIMARY KEY (account_id, slot)
);

GRANT SELECT ON auction_market_item TO cabal;
GRANT SELECT, INSERT, UPDATE, DELETE ON auction_item, auction_sale, auction_bookmark TO cabal;
GRANT USAGE, SELECT ON SEQUENCE auction_item_id_seq, auction_sale_id_seq TO cabal;
