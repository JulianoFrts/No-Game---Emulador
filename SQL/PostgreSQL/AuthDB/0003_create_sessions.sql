CREATE TABLE sessions (
    account_id INTEGER NOT NULL,

    online BOOLEAN NOT NULL DEFAULT FALSE,
    session_key VARCHAR(32) NOT NULL DEFAULT '',
    session_ip VARCHAR(15) NOT NULL DEFAULT '127.0.0.1',
    session_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (session_at >= 0),

    created_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (created_at >= 0),
    updated_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (updated_at >= 0),

    PRIMARY KEY (account_id)
);
