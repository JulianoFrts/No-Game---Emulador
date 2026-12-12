BEGIN;

-- ChatSvr listens on guild_changed and pushes S2C 502 to the online members as soon as points, level or capacity change
-- (e.g. guild_credit_monster_ap on every AP earned). The notification is delivered on commit.
CREATE FUNCTION guild_notify_changed()
RETURNS trigger LANGUAGE plpgsql SET search_path = pg_catalog, public AS $$
BEGIN
    PERFORM pg_notify('guild_changed', NEW.id::text);
    RETURN NULL;
END
$$;

CREATE TRIGGER guild_changed_notify
    AFTER UPDATE OF guild_points, level, member_capacity ON guilds
    FOR EACH ROW
    WHEN (OLD.guild_points IS DISTINCT FROM NEW.guild_points
       OR OLD.level IS DISTINCT FROM NEW.level
       OR OLD.member_capacity IS DISTINCT FROM NEW.member_capacity)
    EXECUTE FUNCTION guild_notify_changed();

REVOKE ALL ON FUNCTION guild_notify_changed() FROM PUBLIC;

COMMIT;
