BEGIN;

ALTER TABLE public.guild_treasure_boxes ADD COLUMN IF NOT EXISTS created_time BIGINT;

UPDATE public.guild_treasure_boxes
SET created_time = expire_time - 108000,
    expire_time = CASE
        WHEN expire_time > extract(epoch FROM statement_timestamp()) THEN expire_time + 64800
        ELSE expire_time
    END
WHERE created_time IS NULL;

ALTER TABLE public.guild_treasure_boxes
    ALTER COLUMN created_time SET NOT NULL,
    ALTER COLUMN created_time SET DEFAULT floor(extract(epoch FROM statement_timestamp()))::bigint;

CREATE OR REPLACE FUNCTION public.guild_treasure_set_box_expiry()
RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
    NEW.expire_time := NEW.created_time + 172800;
    RETURN NEW;
END
$$;

DROP TRIGGER IF EXISTS guild_treasure_box_expiry ON public.guild_treasure_boxes;
CREATE TRIGGER guild_treasure_box_expiry BEFORE INSERT ON public.guild_treasure_boxes
    FOR EACH ROW EXECUTE FUNCTION public.guild_treasure_set_box_expiry();

COMMIT;
