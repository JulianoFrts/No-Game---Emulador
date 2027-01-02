-- Audit trail of the cash shop editor (web panel): every change of tabs, products and packages with the data before and after.
CREATE TABLE IF NOT EXISTS cashshop_audit (
    id serial PRIMARY KEY,
    created_at timestamptz NOT NULL DEFAULT now(),
    action text NOT NULL,
    target text NOT NULL,
    before_data jsonb,
    after_data jsonb
);
GRANT SELECT, INSERT ON cashshop_audit TO cabal;
GRANT USAGE, SELECT ON SEQUENCE cashshop_audit_id_seq TO cabal;
