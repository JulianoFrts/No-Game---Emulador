-- Keep what was sent: the Sent tab shows the original Alz and items even after the recipient received them.
-- `alz` stays the Alz still to be received; `claimed` marks items already received (rows are no longer deleted).
ALTER TABLE character_mail ADD COLUMN IF NOT EXISTS sent_alz bigint NOT NULL DEFAULT 0;
UPDATE character_mail SET sent_alz = alz WHERE sent_alz = 0 AND alz > 0;
ALTER TABLE character_mail_item ADD COLUMN IF NOT EXISTS claimed boolean NOT NULL DEFAULT false;