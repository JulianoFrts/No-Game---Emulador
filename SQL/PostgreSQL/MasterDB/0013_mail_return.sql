-- Return mail: a mail whose attachments were taken (items or Alz) cannot be returned; a returned mail arrives to the original
-- sender with category 3 (returned icon).
ALTER TABLE character_mail ADD COLUMN IF NOT EXISTS attachments_taken boolean NOT NULL DEFAULT false;
ALTER TABLE character_mail ADD COLUMN IF NOT EXISTS returned boolean NOT NULL DEFAULT false;