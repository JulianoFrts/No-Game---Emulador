-- Inbox (C2S 2124 send, 2117/2119 read). Text mails only for now: attachments (items and Alz) are refused until the receive
-- packets are captured from the official server.
CREATE TABLE IF NOT EXISTS character_mail (
    id serial PRIMARY KEY,
    sender_id integer NOT NULL,
    sender_name text NOT NULL DEFAULT '',
    recipient_id integer NOT NULL,
    title text NOT NULL DEFAULT '',
    body text NOT NULL DEFAULT '',
    alz bigint NOT NULL DEFAULT 0,
    sent_at timestamptz NOT NULL DEFAULT now(),
    is_read boolean NOT NULL DEFAULT false,
    deleted boolean NOT NULL DEFAULT false
);
CREATE INDEX IF NOT EXISTS character_mail_recipient ON character_mail (recipient_id) WHERE NOT deleted;
GRANT SELECT, INSERT, UPDATE ON character_mail TO cabal;
GRANT USAGE, SELECT ON SEQUENCE character_mail_id_seq TO cabal;
