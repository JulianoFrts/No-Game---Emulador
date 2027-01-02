BEGIN;

ALTER TABLE guilds
    ADD COLUMN level smallint NOT NULL DEFAULT 1 CHECK (level BETWEEN 1 AND 12),
    ADD COLUMN guild_points bigint NOT NULL DEFAULT 0 CHECK (guild_points >= 0);

CREATE TABLE guild_promotion_rules (
    item_id integer PRIMARY KEY,
    target_level smallint NOT NULL UNIQUE CHECK (target_level BETWEEN 2 AND 12),
    point_threshold bigint NOT NULL CHECK (point_threshold > 0),
    member_capacity integer NOT NULL CHECK (member_capacity > 0)
);

-- Item IDs and point thresholds from the EP42 client. Capacities from EP36 Const.scp.
INSERT INTO guild_promotion_rules VALUES
    (3417, 2, 800, 60),
    (3418, 3, 8000, 90),
    (3419, 4, 33000, 120),
    (3420, 5, 90000, 150),
    (33555144, 6, 179000, 150),
    (33555145, 7, 300000, 150),
    (33555146, 8, 453000, 160),
    (33555147, 9, 638000, 170),
    (33555148, 10, 855000, 180),
    (33555149, 11, 1104000, 190),
    (33555150, 12, 1385000, 200);

-- WorldSvr derives the item and inventory change from the authenticated character's slot.
-- Result: 1 committed, 0 gameplay requirement refused, -1 inventory/owner conflict.
CREATE FUNCTION guild_use_progression_item(
    owner_id integer, actor_id integer, used_item integer, points_added bigint,
    inventory_before bytea, inventory_after bytea
)
RETURNS integer LANGUAGE plpgsql AS $$
DECLARE
    stored_inventory bytea;
    target_guild integer;
    guild_row guilds%ROWTYPE;
    rule guild_promotion_rules%ROWTYPE;
BEGIN
    IF inventory_before IS NULL OR inventory_after IS NULL
        OR octet_length(inventory_before) < 4
        OR octet_length(inventory_after) <> octet_length(inventory_before)
        OR inventory_before = inventory_after THEN
        RETURN -1;
    END IF;

    SELECT inventory_data INTO stored_inventory
        FROM characters WHERE id = actor_id AND account_id = owner_id FOR NO KEY UPDATE;
    IF NOT FOUND OR stored_inventory IS DISTINCT FROM inventory_before THEN RETURN -1; END IF;

    SELECT guild_id INTO target_guild FROM guild_members WHERE character_id = actor_id;
    IF NOT FOUND THEN RETURN 0; END IF;
    SELECT * INTO guild_row FROM guilds WHERE id = target_guild FOR UPDATE;
    IF NOT FOUND OR NOT EXISTS (
        SELECT 1 FROM guild_members WHERE guild_id = target_guild AND character_id = actor_id
    ) THEN RETURN 0; END IF;

    IF used_item = 2846 THEN
        IF points_added IS NULL OR points_added <= 0
            OR points_added > 9223372036854775807 - guild_row.guild_points THEN RETURN 0; END IF;
        UPDATE guilds SET guild_points = guild_points + points_added WHERE id = target_guild;
    ELSE
        SELECT * INTO rule FROM guild_promotion_rules WHERE item_id = used_item;
        IF NOT FOUND OR guild_row.master_character_id <> actor_id
            OR rule.target_level <> guild_row.level + 1
            OR guild_row.guild_points <= rule.point_threshold THEN RETURN 0; END IF;
        UPDATE guilds SET level = rule.target_level, member_capacity = rule.member_capacity
            WHERE id = target_guild;
    END IF;

    UPDATE characters SET inventory_data = inventory_after WHERE id = actor_id;
    RETURN 1;
END
$$;

GRANT SELECT ON guild_promotion_rules TO cabal;

COMMIT;
