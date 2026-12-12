-- Runs in a disposable schema and leaves the database unchanged.
\set ON_ERROR_STOP on
BEGIN;
CREATE SCHEMA announcement_regression;
SET LOCAL search_path TO announcement_regression;
CREATE TABLE characters(id integer PRIMARY KEY);
\ir ../SQL/PostgreSQL/MasterDB/0054_character_announcement_permit.sql
INSERT INTO characters VALUES (1),(2),(3);
INSERT INTO character_announcement_permit(character_id,role,nation,war_channel,expires_at) VALUES
 (1,1,1,5,now()+interval '1 hour'),
 (2,2,1,5,now()+interval '1 hour'),
 (3,1,2,NULL,now()+interval '1 hour');
DO $test$
BEGIN
  BEGIN
    INSERT INTO character_announcement_permit(character_id,role,nation,expires_at)
        VALUES (3,2,1,now()+interval '1 hour');
    RAISE EXCEPTION 'Guardian without a war channel was accepted';
  EXCEPTION WHEN check_violation THEN NULL;
  END;
  BEGIN
    INSERT INTO character_announcement_permit(character_id,role,nation,expires_at)
        VALUES (3,3,1,now()+interval '1 hour');
    RAISE EXCEPTION 'Reserved GM style was accepted as a player role';
  EXCEPTION WHEN check_violation THEN NULL;
  END;
  BEGIN
    UPDATE character_announcement_permit SET expires_at=valid_from WHERE character_id=2;
    RAISE EXCEPTION 'Invalid validity window was accepted';
  EXCEPTION WHEN check_violation THEN NULL;
  END;
END;
$test$;
DELETE FROM characters WHERE id=2;
DO $test$
BEGIN
 IF EXISTS (SELECT 1 FROM character_announcement_permit WHERE character_id=2) THEN
    RAISE EXCEPTION 'Deleted character retained its Guardian permit';
 END IF;
END;
$test$;
ROLLBACK;
