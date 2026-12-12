-- Slot compatibility is configured per item. A catalog item is not implicitly
-- eligible for every appearance slot.
CREATE TABLE wardrobe_item_slot (
    item_id bigint NOT NULL REFERENCES wardrobe_catalog(item_id),
    slot_index integer NOT NULL CHECK (slot_index BETWEEN 0 AND 6),
    PRIMARY KEY (item_id, slot_index)
);

CREATE TABLE wardrobe_preset (
    character_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    preset_index integer NOT NULL CHECK (preset_index BETWEEN 0 AND 4),
    item_ids bigint[] NOT NULL CHECK (array_ndims(item_ids)=1 AND array_lower(item_ids,1)=1 AND cardinality(item_ids)=7),
    PRIMARY KEY (character_id, preset_index)
);

CREATE TABLE wardrobe_selected_preset (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    preset_index integer NOT NULL CHECK (preset_index BETWEEN 0 AND 4)
);

CREATE OR REPLACE FUNCTION wardrobe_save_preset(
    p_account integer, p_character integer, p_preset integer, p_items bigint[]
) RETURNS boolean LANGUAGE plpgsql AS $$
BEGIN
    IF p_preset IS NULL OR p_preset NOT BETWEEN 0 AND 4 OR
       array_ndims(p_items) IS DISTINCT FROM 1 OR array_lower(p_items,1) IS DISTINCT FROM 1 OR
       cardinality(p_items) IS DISTINCT FROM 7 THEN
        RETURN false;
    END IF;
    PERFORM 1 FROM characters WHERE id=p_character AND account_id=p_account FOR SHARE;
    IF NOT FOUND THEN RETURN false; END IF;

    IF EXISTS (
        SELECT 1 FROM unnest(p_items) WITH ORDINALITY AS requested(item_id, position)
        WHERE requested.item_id IS NULL OR (requested.item_id <> 0 AND NOT EXISTS (
            SELECT 1 FROM wardrobe_owned owned JOIN wardrobe_item_slot compatible USING (item_id)
            WHERE owned.account_id=p_account AND owned.item_id=requested.item_id
              AND compatible.slot_index=requested.position-1
        ))
    ) THEN RETURN false; END IF;

    INSERT INTO wardrobe_preset(character_id,preset_index,item_ids) VALUES(p_character,p_preset,p_items)
        ON CONFLICT (character_id,preset_index) DO UPDATE SET item_ids=EXCLUDED.item_ids;
    INSERT INTO wardrobe_selected_preset(character_id,preset_index) VALUES(p_character,p_preset)
        ON CONFLICT (character_id) DO UPDATE SET preset_index=EXCLUDED.preset_index;
    RETURN true;
END;
$$;

GRANT SELECT ON wardrobe_item_slot TO cabal;
GRANT SELECT,INSERT,UPDATE ON wardrobe_preset TO cabal;
GRANT SELECT,INSERT,UPDATE ON wardrobe_selected_preset TO cabal;
REVOKE ALL ON FUNCTION wardrobe_save_preset(integer,integer,integer,bigint[]) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION wardrobe_save_preset(integer,integer,integer,bigint[]) TO cabal;
