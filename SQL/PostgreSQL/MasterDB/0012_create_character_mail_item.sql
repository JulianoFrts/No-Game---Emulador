-- Items attached to a mail (C2S 2124 send): `slot` is the raw 30 byte RTItemSlot the sender had in the inventory
-- (Item 8, Unknown1 8, ItemOptions 8, SlotIndex 2, ItemDuration 4); the receiver picks the destination SlotIndex.
CREATE TABLE IF NOT EXISTS character_mail_item (
    mail_id integer NOT NULL REFERENCES character_mail(id) ON DELETE CASCADE,
    position smallint NOT NULL,
    slot bytea NOT NULL,
    PRIMARY KEY (mail_id, position)
);
GRANT SELECT, INSERT, UPDATE, DELETE ON character_mail_item TO cabal;