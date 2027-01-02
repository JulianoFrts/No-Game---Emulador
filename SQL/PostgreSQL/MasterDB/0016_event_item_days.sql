-- Two durations on an event item: expires_at = how long the item can wait in the Event/Cash inventory (the "29D 23H" of the list);
-- item_days = how long the item lasts once received (0 = permanent), written into the item at receive time. `kind` stays the
-- duration type the official list carries (5 bit field of the item).
ALTER TABLE character_event_item ADD COLUMN IF NOT EXISTS item_days integer NOT NULL DEFAULT 0;