-- The war service issues and revokes these grants. The start/end times apply in and out of TG.
CREATE TABLE IF NOT EXISTS character_announcement_permit (
    character_id integer NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    role smallint NOT NULL CHECK (role IN (1,2)),
    nation smallint NOT NULL CHECK (nation IN (1,2)),
    war_channel smallint CHECK (war_channel BETWEEN 1 AND 255),
    valid_from timestamptz NOT NULL DEFAULT now(),
    expires_at timestamptz NOT NULL,
    PRIMARY KEY (character_id, role),
    CHECK (expires_at > valid_from),
    CHECK (role <> 2 OR war_channel IS NOT NULL)
);
GRANT SELECT ON character_announcement_permit TO cabal;
