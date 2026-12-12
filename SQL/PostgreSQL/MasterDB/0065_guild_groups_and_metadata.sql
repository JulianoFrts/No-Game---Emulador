BEGIN;

ALTER TABLE guilds
    ADD COLUMN notice text NOT NULL DEFAULT '',
    ADD COLUMN introduction text NOT NULL DEFAULT '';

CREATE TABLE guild_groups (
    guild_id integer NOT NULL REFERENCES guilds(id) ON DELETE CASCADE,
    group_index smallint NOT NULL CHECK (group_index BETWEEN 1 AND 8),
    name text NOT NULL CHECK (name = btrim(name) AND name <> ''),
    permissions integer NOT NULL DEFAULT 0,
    PRIMARY KEY (guild_id, group_index)
);

ALTER TABLE guild_members
    ADD COLUMN group_index smallint NOT NULL DEFAULT 3;

-- Replace guild_create to initialize the default EP42 groups and founder group
CREATE OR REPLACE FUNCTION guild_create(founder integer, guild_name text, capacity integer)
RETURNS integer LANGUAGE plpgsql AS $$
DECLARE
    created_guild integer;
BEGIN
    INSERT INTO guilds(name, master_character_id, member_capacity)
        VALUES (guild_name, founder, capacity) RETURNING id INTO created_guild;
    INSERT INTO guild_members(character_id, guild_id, group_index)
        VALUES (founder, created_guild, 1);
    INSERT INTO guild_groups(guild_id, group_index, name, permissions) VALUES
        (created_guild, 1, 'GuildMaster', 262127),     -- 0x0003FFEF
        (created_guild, 2, 'GuildManagers', 229375),   -- 0x00037FFF
        (created_guild, 3, 'GuildMembers', 24);        -- 0x00000018
    RETURN created_guild;
EXCEPTION WHEN integrity_constraint_violation THEN
    RETURN NULL;
END
$$;

CREATE OR REPLACE FUNCTION guild_set_notice(target_guild integer, actor integer, new_notice text)
RETURNS boolean LANGUAGE plpgsql AS $$
BEGIN
    UPDATE guilds SET notice = COALESCE(new_notice, '')
    WHERE id = target_guild AND master_character_id = actor;
    RETURN FOUND;
END
$$;

GRANT SELECT, INSERT, UPDATE, DELETE ON guild_groups TO cabal;

COMMIT;
