BEGIN;

CREATE TABLE guilds (
    id integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL CHECK (name = btrim(name) AND name <> '' AND name !~ '[[:cntrl:]]'),
    master_character_id integer NOT NULL,
    member_capacity integer NOT NULL CHECK (member_capacity > 0),
    created_at timestamptz NOT NULL DEFAULT now()
);

CREATE UNIQUE INDEX guilds_name_unique ON guilds (lower(name));

CREATE TABLE guild_members (
    character_id integer PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    guild_id integer NOT NULL REFERENCES guilds(id) ON DELETE CASCADE,
    officer boolean NOT NULL DEFAULT false,
    joined_at timestamptz NOT NULL DEFAULT now(),
    UNIQUE (guild_id, character_id)
);

ALTER TABLE guilds ADD CONSTRAINT guild_master_is_member
    FOREIGN KEY (id, master_character_id) REFERENCES guild_members(guild_id, character_id)
    DEFERRABLE INITIALLY DEFERRED;

CREATE TABLE guild_invites (
    guild_id integer NOT NULL REFERENCES guilds(id) ON DELETE CASCADE,
    character_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    inviter_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    expires_at timestamptz NOT NULL,
    PRIMARY KEY (guild_id, character_id),
    CHECK (character_id <> inviter_id)
);

CREATE INDEX guild_invites_character ON guild_invites(character_id, expires_at);

-- The caller validates EP42 eligibility and settles creation costs in the same transaction.
CREATE FUNCTION guild_create(founder integer, guild_name text, capacity integer)
RETURNS integer LANGUAGE plpgsql AS $$
DECLARE
    created_guild integer;
BEGIN
    INSERT INTO guilds(name, master_character_id, member_capacity)
        VALUES (guild_name, founder, capacity) RETURNING id INTO created_guild;
    INSERT INTO guild_members(character_id, guild_id) VALUES (founder, created_guild);
    RETURN created_guild;
EXCEPTION WHEN integrity_constraint_violation THEN
    RETURN NULL;
END
$$;

CREATE FUNCTION guild_invite(target_guild integer, actor integer, candidate integer, lifetime interval)
RETURNS boolean LANGUAGE plpgsql AS $$
DECLARE
    guild_master integer;
BEGIN
    SELECT master_character_id INTO guild_master FROM guilds WHERE id = target_guild FOR UPDATE;
    IF NOT FOUND OR lifetime IS NULL OR lifetime <= interval '0 seconds' OR actor = candidate
        OR NOT EXISTS (SELECT 1 FROM characters WHERE id = candidate)
        OR EXISTS (SELECT 1 FROM guild_members WHERE character_id = candidate)
        OR NOT EXISTS (
            SELECT 1 FROM guild_members WHERE guild_id = target_guild
                AND character_id = actor AND (officer OR actor = guild_master)
        ) THEN
        RETURN false;
    END IF;
    INSERT INTO guild_invites(guild_id, character_id, inviter_id, expires_at)
        VALUES (target_guild, candidate, actor, clock_timestamp() + lifetime)
        ON CONFLICT (guild_id, character_id) DO UPDATE
            SET inviter_id = EXCLUDED.inviter_id, expires_at = EXCLUDED.expires_at;
    RETURN true;
EXCEPTION WHEN foreign_key_violation THEN
    RETURN false;
END
$$;

CREATE FUNCTION guild_join(target_guild integer, candidate integer)
RETURNS boolean LANGUAGE plpgsql AS $$
DECLARE
    wanted_guild guilds%ROWTYPE;
BEGIN
    SELECT * INTO wanted_guild FROM guilds WHERE id = target_guild FOR UPDATE;
    IF NOT FOUND OR NOT EXISTS (
        SELECT 1 FROM guild_invites AS invite
        JOIN guild_members AS inviter
          ON inviter.guild_id = invite.guild_id AND inviter.character_id = invite.inviter_id
        WHERE invite.guild_id = target_guild AND invite.character_id = candidate
          AND invite.expires_at > clock_timestamp()
          AND (inviter.officer OR inviter.character_id = wanted_guild.master_character_id)
    ) OR (SELECT count(*) FROM guild_members WHERE guild_id = target_guild) >= wanted_guild.member_capacity THEN
        RETURN false;
    END IF;
    INSERT INTO guild_members(character_id, guild_id) VALUES (candidate, target_guild)
        ON CONFLICT (character_id) DO NOTHING;
    IF NOT FOUND THEN RETURN false; END IF;
    DELETE FROM guild_invites WHERE guild_id = target_guild AND character_id = candidate;
    RETURN true;
EXCEPTION WHEN foreign_key_violation THEN
    RETURN false;
END
$$;

CREATE FUNCTION guild_decline_invite(target_guild integer, candidate integer)
RETURNS boolean LANGUAGE plpgsql AS $$
BEGIN
    PERFORM 1 FROM guilds WHERE id = target_guild FOR UPDATE;
    IF NOT FOUND THEN RETURN false; END IF;
    DELETE FROM guild_invites WHERE guild_id = target_guild AND character_id = candidate;
    RETURN FOUND;
END
$$;

CREATE FUNCTION guild_set_officer(target_guild integer, actor integer, member integer, promoted boolean)
RETURNS boolean LANGUAGE plpgsql AS $$
BEGIN
    PERFORM 1 FROM guilds WHERE id = target_guild AND master_character_id = actor FOR UPDATE;
    IF NOT FOUND OR member = actor OR promoted IS NULL THEN RETURN false; END IF;
    UPDATE guild_members SET officer = promoted WHERE guild_id = target_guild AND character_id = member;
    RETURN FOUND;
END
$$;

CREATE FUNCTION guild_remove_member(target_guild integer, actor integer, member integer)
RETURNS boolean LANGUAGE plpgsql AS $$
DECLARE
    guild_master integer;
BEGIN
    SELECT master_character_id INTO guild_master FROM guilds WHERE id = target_guild FOR UPDATE;
    IF NOT FOUND OR member = guild_master THEN RETURN false; END IF;
    DELETE FROM guild_members AS target
        WHERE target.guild_id = target_guild AND target.character_id = member
          AND (actor = member OR actor = guild_master OR (NOT target.officer AND EXISTS (
              SELECT 1 FROM guild_members AS officer
              WHERE officer.guild_id = target_guild AND officer.character_id = actor AND officer.officer
          )));
    IF NOT FOUND THEN RETURN false; END IF;
    DELETE FROM guild_invites WHERE guild_id = target_guild AND inviter_id = member;
    RETURN true;
END
$$;

CREATE FUNCTION guild_transfer_master(target_guild integer, actor integer, successor integer)
RETURNS boolean LANGUAGE plpgsql AS $$
BEGIN
    PERFORM 1 FROM guilds WHERE id = target_guild AND master_character_id = actor FOR UPDATE;
    IF NOT FOUND OR successor = actor THEN RETURN false; END IF;
    UPDATE guild_members SET officer = false WHERE guild_id = target_guild AND character_id = successor;
    IF NOT FOUND THEN RETURN false; END IF;
    UPDATE guilds SET master_character_id = successor WHERE id = target_guild;
    DELETE FROM guild_invites WHERE guild_id = target_guild AND inviter_id = actor;
    RETURN true;
END
$$;

-- The caller validates the rename card and consumes it only on success.
CREATE FUNCTION guild_rename(target_guild integer, actor integer, guild_name text)
RETURNS boolean LANGUAGE plpgsql AS $$
BEGIN
    UPDATE guilds SET name = guild_name WHERE id = target_guild AND master_character_id = actor;
    RETURN FOUND;
EXCEPTION WHEN integrity_constraint_violation THEN
    RETURN false;
END
$$;

CREATE FUNCTION guild_disband(target_guild integer, actor integer)
RETURNS boolean LANGUAGE plpgsql AS $$
BEGIN
    DELETE FROM guilds WHERE id = target_guild AND master_character_id = actor;
    RETURN FOUND;
END
$$;

GRANT SELECT, INSERT, UPDATE, DELETE ON guilds, guild_members, guild_invites TO cabal;
GRANT USAGE ON SEQUENCE guilds_id_seq TO cabal;

COMMIT;
