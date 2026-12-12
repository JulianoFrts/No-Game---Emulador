-- Run against a disposable PostgreSQL database without the game schema.
\set ON_ERROR_STOP on
CREATE ROLE cabal;
CREATE TABLE accounts (account_id INTEGER PRIMARY KEY);
CREATE TABLE characters (id INTEGER PRIMARY KEY);
CREATE TABLE guilds (id INTEGER PRIMARY KEY);
CREATE FUNCTION unix_timestamp() RETURNS BIGINT LANGUAGE SQL
    AS $$ SELECT floor(extract(epoch FROM statement_timestamp()))::bigint $$;
\ir ../SQL/PostgreSQL/MasterDB/0066_guild_representative_bp.sql
\ir ../SQL/PostgreSQL/MasterDB/0074_guild_treasure_boxes.sql

INSERT INTO accounts VALUES (1), (2);
INSERT INTO characters VALUES (10), (20);
INSERT INTO guilds VALUES (77), (88);
INSERT INTO account_guild_representative (account_id, character_id, guild_id) VALUES (1,10,77),(2,20,88);
INSERT INTO guild_treasure_state (guild_id, treasure_exp) VALUES (77,19000);

SET ROLE cabal;
DO $$
DECLARE
    first RECORD;
    replay RECORD;
    second RECORD;
    refused RECORD;
BEGIN
    SELECT * INTO STRICT first FROM guild_treasure_create_box(1,10,77,'00000000-0000-0000-0000-000000000001',
        280625409,3550,6,ARRAY[20000,21000]::bigint[],108000);
    IF first.result <> 1 OR first.current_bp <> 6450 OR first.box_id <> 1 OR first.revision <> 1 THEN
        RAISE EXCEPTION 'first creation did not charge BP and store a box';
    END IF;
    IF NOT EXISTS (
        SELECT FROM guild_treasure_boxes WHERE guild_id=77 AND box_id=1 AND expire_time=first.saved_epoch+108000
    ) THEN RAISE EXCEPTION 'expiration differs from 30 hours'; END IF;
    IF NOT EXISTS (
        SELECT FROM guild_treasure_state WHERE guild_id=77 AND grade=2 AND treasure_exp=2550 AND gold_box_points=6
    ) THEN RAISE EXCEPTION 'incorrect guild progression'; END IF;

    SELECT * INTO STRICT replay FROM guild_treasure_create_box(1,10,77,'00000000-0000-0000-0000-000000000001',
        280625409,3550,6,ARRAY[20000,21000]::bigint[],108000);
    IF replay.result <> 1 OR replay.box_id <> first.box_id OR replay.revision <> first.revision THEN
        RAISE EXCEPTION 'retry did not return the saved box';
    END IF;

    SELECT * INTO STRICT second FROM guild_treasure_create_box(1,10,77,'00000000-0000-0000-0000-000000000002',
        280625409,3550,6,ARRAY[20000,21000]::bigint[],108000);
    IF second.result <> 1 OR second.current_bp <> 2900 OR second.box_id <> 2 THEN
        RAISE EXCEPTION 'second legit completion must create a different box';
    END IF;

    SELECT * INTO STRICT refused FROM guild_treasure_create_box(1,10,77,'00000000-0000-0000-0000-000000000003',
        280625409,3550,6,ARRAY[20000,21000]::bigint[],108000);
    IF refused.result <> 7 OR (SELECT count(*) FROM guild_treasure_boxes WHERE guild_id=77) <> 2 THEN
        RAISE EXCEPTION 'insufficient BP did not refuse creation';
    END IF;
    IF EXISTS (
        SELECT FROM guild_treasure_create_box(1,10,88,'00000000-0000-0000-0000-000000000004',
            280625409,3550,6,ARRAY[20000,21000]::bigint[],108000)
    ) THEN RAISE EXCEPTION 'cross-guild creation succeeded'; END IF;

    BEGIN
        PERFORM guild_treasure_create_box(1,10,77,'00000000-0000-0000-0000-000000000005',
            280625409,100,2147483647,ARRAY[20000,21000]::bigint[],108000);
        RAISE EXCEPTION 'expected transaction failure';
    EXCEPTION WHEN numeric_value_out_of_range THEN
        NULL;
    END;
    IF (SELECT count(*) FROM guild_treasure_boxes WHERE guild_id=77) <> 2
        OR (SELECT current_bp FROM account_guild_representative WHERE account_id=1) <> 2900 THEN
        RAISE EXCEPTION 'transaction left a partial update';
    END IF;
END
$$;

RESET ROLE;
INSERT INTO guild_treasure_boxes (guild_id, box_id, creator_character_id, completion_id, treasure_key, expire_time)
VALUES (88, 99, 20, '00000000-0000-0000-0000-000000000006', 280625409, unix_timestamp() - 1);
CREATE TEMP TABLE previous_expiry AS SELECT guild_id, box_id, expire_time FROM guild_treasure_boxes;
\ir ../SQL/PostgreSQL/MasterDB/0076_guild_treasure_box_lifetime.sql
\ir ../SQL/PostgreSQL/MasterDB/0076_guild_treasure_box_lifetime.sql

DO $$
DECLARE
    new_box RECORD;
BEGIN
    IF EXISTS (
        SELECT 1 FROM guild_treasure_boxes b JOIN previous_expiry old USING (guild_id, box_id)
        WHERE b.created_time <> old.expire_time - 108000
           OR b.expire_time <> old.expire_time + CASE WHEN b.guild_id = 77 THEN 64800 ELSE 0 END
    ) THEN RAISE EXCEPTION 'existing expiration was not migrated exactly once'; END IF;

    -- Older channels still pass the original 30-hour lifetime.
    SELECT * INTO STRICT new_box FROM guild_treasure_create_box(2,20,88,'00000000-0000-0000-0000-000000000007',
        280625409,3550,6,ARRAY[20000,21000]::bigint[],108000);
    IF NOT EXISTS (
        SELECT 1 FROM guild_treasure_boxes
        WHERE guild_id=88 AND box_id=new_box.box_id AND expire_time=created_time+172800
    ) THEN RAISE EXCEPTION 'new expiration differs from 48 hours'; END IF;
END
$$;

\connect :DBNAME
SET ROLE cabal;
DO $$
BEGIN
    IF (SELECT array_agg(box_id ORDER BY box_id DESC) FROM guild_treasure_boxes WHERE guild_id=77)
        IS DISTINCT FROM ARRAY[2,1]::bigint[] THEN
        RAISE EXCEPTION 'saved boxes missing in a new connection';
    END IF;
END
$$;
