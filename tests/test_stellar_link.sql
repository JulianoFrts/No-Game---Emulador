-- Isolated schema in a rollback-only transaction; public game rows are untouched.
\set ON_ERROR_STOP on
BEGIN;
CREATE SCHEMA stellar_link_regression;
SET LOCAL search_path=stellar_link_regression;
CREATE TABLE characters(id integer PRIMARY KEY,account_id integer NOT NULL,inventory_data bytea NOT NULL);
\ir ../SQL/PostgreSQL/MasterDB/0049_character_stellar_link.sql
INSERT INTO characters VALUES(1,10,decode('00000000','hex'));
DO $$
DECLARE payload bytea := decode('010100039c0000000300000001000000','hex'); r bigint;
BEGIN
    r:=stellar_link_commit(11,1,0,decode('00000000','hex'),decode('01000000','hex'),1,payload);
    IF r<>-1 OR EXISTS(SELECT FROM character_stellar_link) THEN RAISE EXCEPTION 'ownership failure'; END IF;
    r:=stellar_link_commit(10,1,0,decode('01000000','hex'),decode('02000000','hex'),1,payload);
    IF r<>-1 THEN RAISE EXCEPTION 'stale inventory accepted'; END IF;
    r:=stellar_link_commit(10,1,0,decode('00000000','hex'),decode('01000000','hex'),2,payload||payload);
    IF r<>-1 THEN RAISE EXCEPTION 'duplicate slot accepted'; END IF;
    r:=stellar_link_commit(10,1,0,decode('00000000','hex'),decode('01000000','hex'),1,payload);
    IF r<>1 OR (SELECT inventory_data FROM characters WHERE id=1)<>decode('01000000','hex') THEN
        RAISE EXCEPTION 'atomic commit failed'; END IF;
    r:=stellar_link_commit(10,1,0,decode('01000000','hex'),decode('02000000','hex'),1,payload);
    IF r<>-1 OR (SELECT revision FROM character_stellar_link)<>1 THEN RAISE EXCEPTION 'revision replay accepted'; END IF;
END $$;
-- A full character survives all 40 unlocks and 200 subsequent color changes.
INSERT INTO characters VALUES(2,10,decode('00000000','hex'));
DO $$
DECLARE payload bytea := ''::bytea; slot bytea; old_inventory bytea := decode('00000000','hex');
        next_inventory bytea; rev bigint := 0; count integer := 0; line integer; position integer; color integer; r bigint;
BEGIN
    FOR line IN 1..5 LOOP
        FOR position IN 0..2*line+1 LOOP
            slot:=set_byte(set_byte(decode('010100039c0000000300000001000000','hex'),1,line),2,position);
            payload:=payload||slot;count:=count+1;
            next_inventory:=decode(lpad(to_hex(rev+1),8,'0'),'hex');
            r:=stellar_link_commit(10,2,rev,old_inventory,next_inventory,count,payload);
            IF r<>rev+1 THEN RAISE EXCEPTION 'full unlock failed at %/%',line,position; END IF;
            rev:=r;old_inventory:=next_inventory;
        END LOOP;
    END LOOP;
    FOR position IN 0..39 LOOP
        FOR color IN 1..5 LOOP
            payload:=set_byte(payload,position*16+3,color);
            next_inventory:=decode(lpad(to_hex(rev+1),8,'0'),'hex');
            r:=stellar_link_commit(10,2,rev,old_inventory,next_inventory,40,payload);
            IF r<>rev+1 THEN RAISE EXCEPTION 'full conversion failed'; END IF;
            rev:=r;old_inventory:=next_inventory;
        END LOOP;
    END LOOP;
    IF (SELECT revision FROM character_stellar_link WHERE character_id=2)<>240 OR
       (SELECT slots FROM character_stellar_link WHERE character_id=2)<>payload OR
       (SELECT inventory_data FROM characters WHERE id=2)<>old_inventory THEN RAISE EXCEPTION 'full reload mismatch'; END IF;
END $$;
CREATE FUNCTION reject_inventory() RETURNS trigger LANGUAGE plpgsql AS $$ BEGIN RAISE EXCEPTION 'injected write failure'; END $$;
CREATE TRIGGER reject_inventory BEFORE UPDATE ON characters FOR EACH ROW EXECUTE FUNCTION reject_inventory();
DO $$
BEGIN
    BEGIN
        PERFORM stellar_link_commit(10,1,1,decode('01000000','hex'),decode('02000000','hex'),1,
                                   decode('010100039c0000000400000001000000','hex'));
        RAISE EXCEPTION 'expected write failure did not occur';
    EXCEPTION WHEN raise_exception THEN
        IF SQLERRM <> 'injected write failure' THEN RAISE; END IF;
    END;
    IF (SELECT revision FROM character_stellar_link WHERE character_id=1)<>1 OR
       (SELECT inventory_data FROM characters WHERE id=1)<>decode('01000000','hex') THEN RAISE EXCEPTION 'rollback failed'; END IF;
END $$;
ROLLBACK;
