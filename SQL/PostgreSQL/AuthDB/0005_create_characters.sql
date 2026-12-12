CREATE TABLE characters (
    account_id INTEGER NOT NULL,

    server_id SMALLINT NOT NULL CHECK (server_id BETWEEN 0 AND 255),
    character_count SMALLINT NOT NULL CHECK (character_count BETWEEN 0 AND 255),

    created_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (created_at >= 0),
    updated_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (updated_at >= 0),

    PRIMARY KEY (account_id, server_id)
);
