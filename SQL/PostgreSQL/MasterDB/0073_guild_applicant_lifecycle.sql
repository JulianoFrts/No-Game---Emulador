BEGIN;

-- A character that becomes a guild member (accepted request, invite, GM or manual edit) has no pending request left.
CREATE FUNCTION guild_member_clear_applications()
RETURNS trigger LANGUAGE plpgsql SET search_path = pg_catalog, public AS $$
BEGIN
    DELETE FROM public.guild_applicants WHERE character_id = NEW.character_id;
    RETURN NULL;
END
$$;

CREATE TRIGGER guild_member_clear_applications
    AFTER INSERT ON guild_members
    FOR EACH ROW EXECUTE FUNCTION guild_member_clear_applications();

-- A member cannot open a request; the insert is skipped instead of failing the caller's statement.
CREATE FUNCTION guild_applicant_reject_members()
RETURNS trigger LANGUAGE plpgsql SET search_path = pg_catalog, public AS $$
BEGIN
    IF EXISTS (SELECT 1 FROM public.guild_members WHERE character_id = NEW.character_id) THEN
        RETURN NULL;
    END IF;
    RETURN NEW;
END
$$;

CREATE TRIGGER guild_applicant_reject_members
    BEFORE INSERT OR UPDATE ON guild_applicants
    FOR EACH ROW EXECUTE FUNCTION guild_applicant_reject_members();

-- ChatSvr listens on guild_applicants_changed and refreshes the request list (S2C 2023) of the online managers.
CREATE FUNCTION guild_applicants_notify()
RETURNS trigger LANGUAGE plpgsql SET search_path = pg_catalog, public AS $$
BEGIN
    IF TG_OP <> 'INSERT' THEN
        PERFORM pg_notify('guild_applicants_changed', OLD.guild_id::text);
    END IF;
    IF TG_OP <> 'DELETE' AND (TG_OP = 'INSERT' OR NEW.guild_id IS DISTINCT FROM OLD.guild_id) THEN
        PERFORM pg_notify('guild_applicants_changed', NEW.guild_id::text);
    END IF;
    RETURN NULL;
END
$$;

CREATE TRIGGER guild_applicants_notify
    AFTER INSERT OR UPDATE OR DELETE ON guild_applicants
    FOR EACH ROW EXECUTE FUNCTION guild_applicants_notify();

-- Accepts a pending request atomically.
-- 0 accepted, 1 no pending request for this guild, 2 candidate already in a guild (stale request removed), 3 guild full.
CREATE FUNCTION guild_accept_applicant(target_guild integer, candidate integer)
RETURNS integer LANGUAGE plpgsql SET search_path = pg_catalog, public AS $$
DECLARE
    capacity integer;
    members integer;
BEGIN
    SELECT member_capacity INTO capacity FROM public.guilds WHERE id = target_guild FOR UPDATE;
    IF NOT FOUND THEN RETURN 1; END IF;

    PERFORM 1 FROM public.guild_applicants
        WHERE character_id = candidate AND guild_id = target_guild FOR UPDATE;
    IF NOT FOUND THEN RETURN 1; END IF;

    IF EXISTS (SELECT 1 FROM public.guild_members WHERE character_id = candidate) THEN
        DELETE FROM public.guild_applicants WHERE character_id = candidate;
        RETURN 2;
    END IF;

    SELECT COUNT(*) INTO members FROM public.guild_members WHERE guild_id = target_guild;
    IF members >= capacity THEN RETURN 3; END IF;

    INSERT INTO public.guild_members(character_id, guild_id, group_index) VALUES (candidate, target_guild, 3);
    RETURN 0;
END
$$;

REVOKE ALL ON FUNCTION guild_member_clear_applications(), guild_applicant_reject_members(), guild_applicants_notify() FROM PUBLIC;
REVOKE ALL ON FUNCTION guild_accept_applicant(integer, integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION guild_accept_applicant(integer, integer) TO cabal;

COMMIT;
