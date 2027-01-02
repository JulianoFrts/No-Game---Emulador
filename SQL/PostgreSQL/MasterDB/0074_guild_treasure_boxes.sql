BEGIN;

ALTER TABLE account_guild_representative ADD COLUMN bp_revision BIGINT NOT NULL DEFAULT 0;
ALTER TABLE guild_treasure_state ADD COLUMN next_box_id BIGINT NOT NULL DEFAULT 1
    CHECK (next_box_id BETWEEN 1 AND 4294967296);

CREATE TABLE guild_treasure_boxes (
    guild_id INTEGER NOT NULL REFERENCES guilds(id) ON DELETE CASCADE,
    box_id BIGINT NOT NULL CHECK (box_id BETWEEN 1 AND 4294967295),
    creator_character_id INTEGER NOT NULL,
    completion_id UUID NOT NULL,
    treasure_key NUMERIC(20,0) NOT NULL CHECK (treasure_key BETWEEN 1 AND 18446744073709551615),
    expire_time BIGINT NOT NULL,
    PRIMARY KEY (guild_id, box_id),
    UNIQUE (creator_character_id, completion_id)
);
CREATE INDEX guild_treasure_boxes_expiry_idx ON guild_treasure_boxes (guild_id, expire_time);

GRANT SELECT ON TABLE guild_treasure_boxes TO cabal;

-- Result codes match GUILD_TREASURE_CREATE. Each call commits all three updates together.
CREATE FUNCTION guild_treasure_create_box(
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
        (guild_id, box_id, creator_character_id, completion_id, treasure_key, expire_time)
        VALUES (p_guild, treasure.next_box_id, p_character, p_completion, p_key, now_epoch + p_lifetime);
    UPDATE public.guild_treasure_state AS g SET
        grade = treasure.grade, treasure_exp = treasure.treasure_exp,
        gold_box_points = treasure.gold_box_points + p_points,
        next_box_id = treasure.next_box_id + 1, updated_at = statement_timestamp()
        WHERE g.guild_id = p_guild;
    UPDATE public.account_guild_representative AS r SET
        current_bp = remaining_bp - p_cost, bp_updated_at = now_epoch,
        bp_revision = rep.bp_revision + 1, updated_at = statement_timestamp()
        WHERE r.account_id = p_account;

    RETURN QUERY SELECT 1, remaining_bp - p_cost, now_epoch, rep.bp_revision + 1, treasure.next_box_id;
END
$$;

REVOKE ALL ON FUNCTION guild_treasure_create_box(INTEGER, INTEGER, INTEGER, UUID, NUMERIC, INTEGER, INTEGER, BIGINT[], INTEGER) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION guild_treasure_create_box(INTEGER, INTEGER, INTEGER, UUID, NUMERIC, INTEGER, INTEGER, BIGINT[], INTEGER) TO cabal;

COMMIT;
