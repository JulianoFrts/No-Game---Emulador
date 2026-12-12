BEGIN;

ALTER TABLE public.guild_treasure_boxes
    ADD COLUMN IF NOT EXISTS gold_box_points INTEGER NOT NULL DEFAULT 0;

UPDATE public.guild_treasure_boxes b
SET gold_box_points = CASE
    WHEN (SELECT count(*) FROM public.guild_treasure_boxes b2 WHERE b2.guild_id = b.guild_id) = 1 THEN
        GREATEST(1, COALESCE((SELECT g.gold_box_points FROM public.guild_treasure_state g WHERE g.guild_id = b.guild_id), 1))
    ELSE 1
END
WHERE b.gold_box_points = 0;

CREATE OR REPLACE FUNCTION public.guild_treasure_create_box(
    p_account INTEGER, p_character INTEGER, p_guild INTEGER, p_completion UUID,
    p_key NUMERIC, p_cost INTEGER, p_points INTEGER, p_grade_exp BIGINT[], p_lifetime INTEGER
) RETURNS TABLE (result INTEGER, current_bp INTEGER, saved_epoch BIGINT, revision BIGINT, box_id BIGINT)
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, public AS $$
DECLARE
    rep public.account_guild_representative%ROWTYPE;
    treasure public.guild_treasure_state%ROWTYPE;
    existing_box BIGINT;
    now_epoch BIGINT := floor(extract(epoch FROM statement_timestamp()))::bigint;
    remaining_bp INTEGER;
BEGIN
    IF p_cost NOT BETWEEN 1 AND 10000 OR p_points < 0 OR p_lifetime <= 0 OR
       p_key NOT BETWEEN 1 AND 18446744073709551615 OR p_completion IS NULL THEN
        RETURN;
    END IF;

    SELECT * INTO rep FROM public.account_guild_representative AS r
        WHERE r.account_id = p_account AND r.character_id = p_character AND r.guild_id = p_guild
        FOR UPDATE;
    IF NOT FOUND THEN RETURN; END IF;

    now_epoch := GREATEST(now_epoch, rep.bp_updated_at);
    remaining_bp := LEAST(10000, rep.current_bp + GREATEST(0, now_epoch - rep.bp_updated_at) / 4);
    SELECT b.box_id INTO existing_box FROM public.guild_treasure_boxes AS b
        WHERE b.creator_character_id = p_character AND b.completion_id = p_completion
          AND b.guild_id = p_guild AND b.treasure_key = p_key;
    IF FOUND THEN
        RETURN QUERY SELECT 1, remaining_bp, rep.bp_updated_at, rep.bp_revision, existing_box;
        RETURN;
    END IF;
    IF remaining_bp < p_cost THEN
        RETURN QUERY SELECT 7, remaining_bp, rep.bp_updated_at, rep.bp_revision, 0::bigint;
        RETURN;
    END IF;

    INSERT INTO public.guild_treasure_state (guild_id) VALUES (p_guild) ON CONFLICT DO NOTHING;
    SELECT * INTO STRICT treasure FROM public.guild_treasure_state AS g WHERE g.guild_id = p_guild FOR UPDATE;
    treasure.treasure_exp := treasure.treasure_exp + p_cost;
    WHILE treasure.grade < 30 AND p_grade_exp[treasure.grade] > 0
        AND treasure.treasure_exp >= p_grade_exp[treasure.grade] LOOP
        treasure.treasure_exp := treasure.treasure_exp - p_grade_exp[treasure.grade];
        treasure.grade := treasure.grade + 1;
    END LOOP;

    INSERT INTO public.guild_treasure_boxes
        (guild_id, box_id, creator_character_id, completion_id, treasure_key, expire_time, gold_box_points)
        VALUES (p_guild, treasure.next_box_id, p_character, p_completion, p_key, now_epoch + p_lifetime, p_points);
    UPDATE public.guild_treasure_state AS g SET
        grade = treasure.grade, treasure_exp = treasure.treasure_exp,
        gold_box_points = treasure.gold_box_points + p_points,
        next_box_id = treasure.next_box_id + 1, updated_at = statement_timestamp()
        WHERE g.guild_id = p_guild;
    UPDATE public.account_guild_representative AS r SET
        current_bp = remaining_bp - p_cost, bp_updated_at = now_epoch,
        bp_revision = rep.bp_revision + 1, updated_at = statement_timestamp()
        WHERE r.account_id = p_account;

    PERFORM pg_notify('guild_treasure_changed', p_guild::text || ':' || p_character::text || ':' || (mod(p_key, 256::numeric))::text);

    RETURN QUERY SELECT 1, remaining_bp - p_cost, now_epoch, rep.bp_revision + 1, treasure.next_box_id;
END
$$;

REVOKE ALL ON FUNCTION guild_treasure_create_box(INTEGER, INTEGER, INTEGER, UUID, NUMERIC, INTEGER, INTEGER, BIGINT[], INTEGER) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION guild_treasure_create_box(INTEGER, INTEGER, INTEGER, UUID, NUMERIC, INTEGER, INTEGER, BIGINT[], INTEGER) TO cabal;

COMMIT;
