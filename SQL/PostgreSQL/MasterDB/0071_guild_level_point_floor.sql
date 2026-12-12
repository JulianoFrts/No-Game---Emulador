BEGIN;

-- Guild points are cumulative: a guild at level N must hold at least the threshold that unlocks level N.
CREATE FUNCTION guild_level_point_floor(guild_level smallint)
RETURNS bigint LANGUAGE sql STABLE SET search_path = pg_catalog, public AS $$
    SELECT COALESCE((SELECT point_threshold FROM public.guild_promotion_rules WHERE target_level = guild_level), 0);
$$;

-- Guilds promoted outside the promotion item keep what they already earned on top of the level floor.
UPDATE guilds g
    SET guild_points = r.point_threshold + g.guild_points
    FROM guild_promotion_rules r
    WHERE r.target_level = g.level AND g.guild_points < r.point_threshold;

CREATE FUNCTION guild_enforce_level_point_floor()
RETURNS trigger LANGUAGE plpgsql SET search_path = pg_catalog, public AS $$
DECLARE
    floor_points bigint := public.guild_level_point_floor(NEW.level);
BEGIN
    IF NEW.guild_points < floor_points THEN
        NEW.guild_points := floor_points;
    END IF;
    RETURN NEW;
END
$$;

CREATE TRIGGER guild_level_point_floor
    BEFORE INSERT OR UPDATE OF level, guild_points ON guilds
    FOR EACH ROW EXECUTE FUNCTION guild_enforce_level_point_floor();

REVOKE ALL ON FUNCTION guild_enforce_level_point_floor() FROM PUBLIC;
GRANT EXECUTE ON FUNCTION guild_level_point_floor(smallint) TO cabal;

COMMIT;
