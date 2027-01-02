BEGIN;

CREATE INDEX guilds_master_character ON guilds (master_character_id);

-- Matches IPC character deletion results: failed = 0, deleted = 1, guild master = 2.
CREATE FUNCTION delete_owned_character(owner_id integer, target_id integer)
RETURNS integer LANGUAGE plpgsql AS $$
DECLARE
    failed_constraint text;
BEGIN
    IF EXISTS (
        SELECT 1 FROM characters AS character
        JOIN guilds AS guild ON guild.master_character_id = character.id
        WHERE character.id = target_id AND character.account_id = owner_id
    ) THEN
        RETURN 2;
    END IF;

    DELETE FROM characters WHERE id = target_id AND account_id = owner_id;
    IF NOT FOUND THEN RETURN 0; END IF;

    -- Enforce the deferred FK before reporting success even if leadership changed concurrently.
    SET CONSTRAINTS guild_master_is_member IMMEDIATE;
    SET CONSTRAINTS guild_master_is_member DEFERRED;
    RETURN 1;
EXCEPTION WHEN foreign_key_violation THEN
    GET STACKED DIAGNOSTICS failed_constraint = CONSTRAINT_NAME;
    IF failed_constraint = 'guild_master_is_member' THEN RETURN 2; END IF;
    RAISE;
END
$$;

COMMIT;
