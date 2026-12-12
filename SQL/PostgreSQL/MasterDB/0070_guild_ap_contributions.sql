BEGIN;

CREATE TABLE guild_member_ap_contributions (
    guild_id integer NOT NULL REFERENCES guilds(id) ON DELETE CASCADE,
    character_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    ap_earned bigint NOT NULL DEFAULT 0 CHECK (ap_earned >= 0),
    updated_at timestamptz NOT NULL DEFAULT clock_timestamp(),
    PRIMARY KEY (guild_id, character_id)
);

CREATE FUNCTION guild_credit_monster_ap(target_character integer, points_added bigint)
RETURNS bigint LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, public AS $$
DECLARE
    target_guild integer;
    current_points bigint;
BEGIN
    IF target_character IS NULL OR target_character <= 0 OR points_added IS NULL OR points_added <= 0 THEN
        RETURN 0;
    END IF;

    PERFORM 1 FROM public.characters
        WHERE id = target_character
        FOR KEY SHARE;
    IF NOT FOUND THEN RETURN 0; END IF;

    SELECT guild_id INTO target_guild
        FROM public.guild_members
        WHERE character_id = target_character;
    IF NOT FOUND THEN RETURN 0; END IF;

    SELECT guild_points INTO current_points
        FROM public.guilds
        WHERE id = target_guild
        FOR UPDATE;
    IF NOT FOUND THEN RETURN 0; END IF;

    -- Lock in the same guild-then-member order used by guild membership mutations.
    PERFORM 1 FROM public.guild_members
        WHERE character_id = target_character AND guild_id = target_guild
        FOR KEY SHARE;
    IF NOT FOUND OR points_added > 9223372036854775807 - current_points THEN RETURN 0; END IF;

    INSERT INTO public.guild_member_ap_contributions AS contribution (guild_id, character_id, ap_earned)
        VALUES (target_guild, target_character, points_added)
        ON CONFLICT (guild_id, character_id) DO UPDATE
            SET ap_earned = contribution.ap_earned + EXCLUDED.ap_earned,
                updated_at = clock_timestamp()
            WHERE contribution.ap_earned <= 9223372036854775807 - EXCLUDED.ap_earned;
    IF NOT FOUND THEN RETURN 0; END IF;

    UPDATE public.guilds
        SET guild_points = guild_points + points_added
        WHERE id = target_guild;
    RETURN points_added;
END
$$;

REVOKE ALL ON TABLE guild_member_ap_contributions FROM PUBLIC, cabal;
GRANT SELECT ON TABLE guild_member_ap_contributions TO cabal;
REVOKE ALL ON FUNCTION guild_credit_monster_ap(integer, bigint) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION guild_credit_monster_ap(integer, bigint) TO cabal;

COMMIT;
