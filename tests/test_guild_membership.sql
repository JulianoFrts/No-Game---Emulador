\set ON_ERROR_STOP on
BEGIN;

INSERT INTO characters (
    account_id, id, name, "index",
    character_data, equipment_data, inventory_data, skillslot_data, quickslot_data,
    quest_data, questflag_data, achievement_data, essence_data, blended_data,
    honormedal_data, overlord_data, transform_data, transcendence_data, mercenary_data, craft_data
)
SELECT id, id, name, 0, '', '', decode('01000000', 'hex'), '', '', '', '', '', '', '', '', '', '', '', '', ''
FROM (VALUES (100, 'GuildMaster'), (101, 'GuildOfficer'), (102, 'GuildMember'), (103, 'GuildOutside')) AS fixture(id, name);

SET LOCAL ROLE cabal;

DO $$
DECLARE
    guild_a integer;
    guild_b integer;
BEGIN
    guild_a := guild_create(100, 'Alfa', 3);
    guild_b := guild_create(103, 'Beta', 1);
    ASSERT guild_a IS NOT NULL AND guild_b IS NOT NULL AND guild_a <> guild_b;
    ASSERT guild_create(100, 'Outra', 3) IS NULL;
    ASSERT guild_create(101, 'ALFA', 3) IS NULL;
    ASSERT guild_invite(guild_b, 103, 102, interval '1 minute');
    ASSERT guild_join(guild_b, 102) IS FALSE;
    ASSERT guild_invite(guild_a, 103, 101, interval '1 minute') IS FALSE;
    ASSERT guild_join(guild_a, 101) IS FALSE;
    ASSERT guild_invite(guild_a, 100, 101, interval '1 minute');
    ASSERT guild_join(guild_a, 101);
    ASSERT guild_join(guild_a, 101) IS FALSE;
    ASSERT guild_invite(guild_a, 101, 102, interval '1 minute') IS FALSE;
    ASSERT guild_set_officer(guild_a, 100, 101, true);
    ASSERT guild_invite(guild_a, 101, 102, interval '1 minute');
    ASSERT guild_decline_invite(guild_a, 102);
    ASSERT guild_join(guild_a, 102) IS FALSE;
    ASSERT guild_invite(guild_a, 101, 102, interval '1 minute');
    UPDATE guild_invites SET expires_at = clock_timestamp() - interval '1 second'
        WHERE guild_id = guild_a AND character_id = 102;
    ASSERT guild_join(guild_a, 102) IS FALSE;
    ASSERT guild_invite(guild_a, 101, 102, interval '1 minute');
    ASSERT guild_set_officer(guild_a, 100, 101, false);
    ASSERT guild_join(guild_a, 102) IS FALSE;
    ASSERT guild_set_officer(guild_a, 100, 101, true);
    ASSERT guild_invite(guild_a, 101, 102, interval '1 minute');
    ASSERT guild_join(guild_a, 102);
    ASSERT guild_invite(guild_b, 103, 102, interval '1 minute') IS FALSE;
    ASSERT guild_use_progression_item(100, 100, 3417, 0, decode('01000000','hex'), decode('02000000','hex')) = 0;
    ASSERT guild_use_progression_item(101, 101, 2846, 800, decode('01000000','hex'), decode('02000000','hex')) = 1;
    ASSERT guild_use_progression_item(101, 101, 2846, 800, decode('01000000','hex'), decode('02000000','hex')) = -1;
    ASSERT guild_use_progression_item(100, 100, 3417, 0, decode('01000000','hex'), decode('02000000','hex')) = 0;
    ASSERT guild_use_progression_item(101, 101, 2846, 1, decode('02000000','hex'), decode('03000000','hex')) = 1;
    ASSERT guild_use_progression_item(101, 101, 3417, 0, decode('03000000','hex'), decode('04000000','hex')) = 0;
    ASSERT guild_use_progression_item(100, 100, 3418, 0, decode('01000000','hex'), decode('02000000','hex')) = 0;
    ASSERT guild_use_progression_item(100, 100, 3417, 0, decode('01000000','hex'), decode('02000000','hex')) = 1;
    ASSERT (SELECT level = 2 AND guild_points = 801 AND member_capacity = 60 FROM guilds WHERE id = guild_a);
    ASSERT guild_credit_monster_ap(101, 2) = 2;
    ASSERT guild_credit_monster_ap(101, 1) = 1;
    ASSERT guild_credit_monster_ap(101, 0) = 0;
    ASSERT (SELECT guild_points = 804 FROM guilds WHERE id = guild_a);
    ASSERT (SELECT ap_earned = 3 FROM guild_member_ap_contributions
        WHERE guild_id = guild_a AND character_id = 101);
    ASSERT (SELECT inventory_data = decode('02000000','hex') FROM characters WHERE id = 100);
    ASSERT (SELECT inventory_data = decode('03000000','hex') FROM characters WHERE id = 101);
    ASSERT guild_remove_member(guild_a, 101, 100) IS FALSE;
    ASSERT guild_remove_member(guild_a, 100, 100) IS FALSE;
    ASSERT guild_transfer_master(guild_a, 100, 103) IS FALSE;
    ASSERT guild_transfer_master(guild_a, 101, 102) IS FALSE;
    ASSERT guild_transfer_master(guild_a, 100, 101);
    ASSERT (SELECT master_character_id = 101 FROM guilds WHERE id = guild_a);
    ASSERT delete_owned_character(100, 101) = 0;
    ASSERT delete_owned_character(101, 101) = 2;
    ASSERT guild_rename(guild_a, 100, 'Nova') IS FALSE;
    ASSERT guild_rename(guild_a, 101, 'BETA') IS FALSE;
    ASSERT guild_rename(guild_a, 101, 'Nova');
    BEGIN
        DELETE FROM characters WHERE id = 101;
        SET CONSTRAINTS guild_master_is_member IMMEDIATE;
        RAISE EXCEPTION 'Guild master deletion should have been rejected';
    EXCEPTION WHEN foreign_key_violation THEN
        NULL;
    END;
    ASSERT guild_remove_member(guild_a, 102, 102);
    ASSERT guild_invite(guild_a, 101, 102, interval '1 minute');
    ASSERT guild_join(guild_a, 102);
    ASSERT delete_owned_character(102, 102) = 1;
    ASSERT delete_owned_character(102, 102) = 0;
    ASSERT NOT EXISTS (SELECT 1 FROM guild_members WHERE character_id = 102);
    ASSERT guild_disband(guild_a, 100) IS FALSE;
    ASSERT guild_disband(guild_a, 101);
    ASSERT delete_owned_character(101, 101) = 1;
    ASSERT NOT EXISTS (SELECT 1 FROM guild_members WHERE guild_id = guild_a);
    ASSERT EXISTS (SELECT 1 FROM guild_members WHERE guild_id = guild_b AND character_id = 103);
    ASSERT delete_owned_character(103, 103) = 2;
    ASSERT EXISTS (SELECT 1 FROM guild_audit WHERE guild_id = guild_a AND entity = 'guilds'
        AND operation = 'UPDATE' AND before_data->>'name' = 'Alfa' AND after_data->>'name' = 'Nova');
    ASSERT EXISTS (SELECT 1 FROM guild_audit WHERE guild_id = guild_a AND entity = 'guilds'
        AND operation = 'DELETE' AND before_data->>'name' = 'Nova' AND after_data IS NULL);
    ASSERT (SELECT count(*) FROM guild_audit WHERE guild_id = guild_a AND entity = 'guild_members'
        AND operation = 'DELETE' AND before_data->>'character_id' = '101') = 1;
    ASSERT NOT has_table_privilege('guild_audit', 'DELETE');
END
$$;

SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
