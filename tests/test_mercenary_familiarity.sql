\set ON_ERROR_STOP on
BEGIN;
CREATE SCHEMA mercenary_state_regression;
SET LOCAL search_path=mercenary_state_regression;
CREATE TABLE characters(id integer PRIMARY KEY,account_id integer NOT NULL,inventory_data bytea NOT NULL);
\ir ../SQL/PostgreSQL/MasterDB/0050_character_mercenary_state.sql
\ir ../SQL/PostgreSQL/MasterDB/0057_mercenary_familiarity_commit.sql
INSERT INTO characters VALUES(1,10,decode('00000000','hex'));
DO $$
DECLARE roster bytea:=decode('070000000101','hex'); groups bytea:=decode(repeat('00',80),'hex'); r bigint;
BEGIN
    r:=mercenary_state_commit(11,1,0,decode('00000000','hex'),decode('01000000','hex'),1,roster,groups);
    IF r<>-1 OR EXISTS(SELECT FROM character_mercenary_state) THEN RAISE EXCEPTION 'ownership failure'; END IF;
    r:=mercenary_state_commit(10,1,0,decode('01000000','hex'),decode('02000000','hex'),1,roster,groups);
    IF r<>-1 THEN RAISE EXCEPTION 'stale inventory accepted'; END IF;
    r:=mercenary_state_commit(10,1,0,decode('00000000','hex'),decode('01000000','hex'),2,roster||roster,groups);
    IF r<>-1 THEN RAISE EXCEPTION 'duplicate mercenary accepted'; END IF;
    r:=mercenary_state_commit(10,1,0,decode('00000000','hex'),decode('01000000','hex'),1,roster,groups);
    IF r<>1 OR (SELECT inventory_data FROM characters)<>decode('01000000','hex') THEN RAISE EXCEPTION 'registration commit failed'; END IF;
    r:=mercenary_state_commit(10,1,0,decode('01000000','hex'),decode('02000000','hex'),1,roster,groups);
    IF r<>-1 THEN RAISE EXCEPTION 'repeated revision accepted'; END IF;
    r:=mercenary_state_commit(10,1,1,decode('01000000','hex'),decode('02000000','hex'),1,roster,groups);
    IF r<>2 THEN RAISE EXCEPTION 'summon cost commit failed'; END IF;
END $$;
-- A first crafted card changes inventory before any mercenary is registered.
INSERT INTO characters VALUES(2,10,decode('00000000','hex'));
DO $$ DECLARE r bigint; BEGIN
    r:=mercenary_state_commit(10,2,0,decode('00000000','hex'),decode('01000000','hex'),0,''::bytea,decode(repeat('00',80),'hex'));
    IF r<>1 OR (SELECT owned_count FROM character_mercenary_state WHERE character_id=2)<>0 OR
       (SELECT inventory_data FROM characters WHERE id=2)<>decode('01000000','hex') THEN RAISE EXCEPTION 'empty roster craft failed'; END IF;
END $$;
DELETE FROM characters WHERE id=2;
DO $$ DECLARE r bigint; groups bytea:=decode(repeat('00',80),'hex'); BEGIN
    groups:=set_byte(groups,1,1);
    r:=mercenary_familiarity_commit(11,1,2,decode('070000000101','hex'),groups);
    IF r<>-1 THEN RAISE EXCEPTION 'familiarity ownership failure'; END IF;
    r:=mercenary_familiarity_commit(10,1,2,decode('080000000101','hex'),groups);
    IF r<>-1 THEN RAISE EXCEPTION 'familiarity roster mismatch accepted'; END IF;
    r:=mercenary_familiarity_commit(10,1,2,decode('070000000101','hex'),groups);
    IF r<>3 OR (SELECT inventory_data FROM characters WHERE id=1)<>decode('02000000','hex') THEN RAISE EXCEPTION 'familiarity commit changed inventory'; END IF;
    r:=mercenary_familiarity_commit(10,1,2,decode('070000000101','hex'),groups);
    IF r<>-1 THEN RAISE EXCEPTION 'familiarity stale revision accepted'; END IF;
END $$;
CREATE FUNCTION reject_inventory() RETURNS trigger LANGUAGE plpgsql AS $$ BEGIN RAISE EXCEPTION 'injected failure'; END $$;
CREATE TRIGGER reject_inventory BEFORE UPDATE ON characters FOR EACH ROW EXECUTE FUNCTION reject_inventory();
DO $$ BEGIN
    BEGIN
        PERFORM mercenary_state_commit(10,1,3,decode('02000000','hex'),decode('03000000','hex'),1,
            decode('070000000101','hex'),decode(repeat('00',80),'hex'));
        RAISE EXCEPTION 'missing failure';
    EXCEPTION WHEN raise_exception THEN IF SQLERRM<>'injected failure' THEN RAISE; END IF;
    END;
    IF (SELECT revision FROM character_mercenary_state)<>3 OR
       (SELECT inventory_data FROM characters)<>decode('02000000','hex') THEN RAISE EXCEPTION 'rollback failure'; END IF;
END $$;
DO $$ DECLARE r bigint; BEGIN
    r:=mercenary_familiarity_commit(10,1,3,decode('070000000101','hex'),decode(repeat('00',80),'hex'));
    IF r<>4 THEN RAISE EXCEPTION 'familiarity unnecessarily writes inventory'; END IF;
END $$;
ROLLBACK;
