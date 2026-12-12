CREATE TABLE IF NOT EXISTS event_template_drafts (
    template_key text PRIMARY KEY,
    revision integer NOT NULL DEFAULT 1 CHECK (revision > 0),
    settings jsonb NOT NULL CHECK (jsonb_typeof(settings) = 'object')
);

GRANT SELECT, INSERT, UPDATE ON event_template_drafts TO cabal;
