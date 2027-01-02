-- The sender deletes a mail from the Sent tab without removing it for the recipient (C2S 2129)
ALTER TABLE character_mail ADD COLUMN IF NOT EXISTS sender_deleted boolean NOT NULL DEFAULT false;
