ALTER TABLE characters ADD COLUMN IF NOT EXISTS nation smallint NOT NULL DEFAULT 0 CHECK (nation BETWEEN 0 AND 3);
ALTER TABLE IF EXISTS editor_audit DROP CONSTRAINT IF EXISTS editor_audit_field_check;
ALTER TABLE IF EXISTS editor_audit ADD CONSTRAINT editor_audit_field_check
    CHECK (field IN ('character_data','inventory_data','equipment_data','nation'));
