-- Chat window tabs per character (S2C 3144 / C2S 3145 and 3146): the player renames and filters the tabs, so the server
-- stores what the client saved and sends it back on entry (a character without a row gets the official default).
CREATE TABLE IF NOT EXISTS character_chat_tabs (
    character_id integer PRIMARY KEY,
    tab_mask integer NOT NULL,
    tabs bytea NOT NULL,
    active_tab integer NOT NULL DEFAULT 0
);
GRANT SELECT, INSERT, UPDATE ON character_chat_tabs TO cabal;
