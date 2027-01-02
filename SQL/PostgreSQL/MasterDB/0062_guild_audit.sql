BEGIN;

CREATE TABLE guild_audit (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    guild_id integer NOT NULL,
    entity text NOT NULL CHECK (entity IN ('guilds', 'guild_members', 'guild_invites')),
    operation text NOT NULL CHECK (operation IN ('INSERT', 'UPDATE', 'DELETE')),
    before_data jsonb,
    after_data jsonb,
    occurred_at timestamptz NOT NULL DEFAULT clock_timestamp()
);

CREATE INDEX guild_audit_guild_order ON guild_audit (guild_id, id DESC);

CREATE FUNCTION record_guild_change()
RETURNS trigger LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, public AS $$
DECLARE
    old_data jsonb;
    new_data jsonb;
    source_row jsonb;
BEGIN
    IF TG_TABLE_SCHEMA <> 'public' OR TG_TABLE_NAME NOT IN ('guilds', 'guild_members', 'guild_invites') THEN
        RAISE EXCEPTION 'Invalid Guild audit source';
    END IF;
    IF TG_OP <> 'INSERT' THEN old_data := to_jsonb(OLD); END IF;
    IF TG_OP <> 'DELETE' THEN new_data := to_jsonb(NEW); END IF;
    IF old_data IS NOT DISTINCT FROM new_data THEN RETURN NULL; END IF;
    source_row := coalesce(new_data, old_data);

    INSERT INTO public.guild_audit (guild_id, entity, operation, before_data, after_data)
        VALUES (coalesce(source_row->>'guild_id', source_row->>'id')::integer,
                TG_TABLE_NAME, TG_OP, old_data, new_data);
    RETURN NULL;
END
$$;

CREATE TRIGGER guild_audit_guild
    AFTER INSERT OR UPDATE OR DELETE ON guilds FOR EACH ROW EXECUTE FUNCTION record_guild_change();
CREATE TRIGGER guild_audit_member
    AFTER INSERT OR UPDATE OR DELETE ON guild_members FOR EACH ROW EXECUTE FUNCTION record_guild_change();
CREATE TRIGGER guild_audit_invite
    AFTER INSERT OR UPDATE OR DELETE ON guild_invites FOR EACH ROW EXECUTE FUNCTION record_guild_change();

REVOKE EXECUTE ON FUNCTION record_guild_change() FROM PUBLIC, cabal;
GRANT SELECT ON guild_audit TO cabal;

COMMIT;
