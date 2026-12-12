CREATE TABLE accounts (
    account_id INTEGER NOT NULL,

    session_ip VARCHAR(15) NOT NULL DEFAULT '127.0.0.1',
    session_timeout BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (session_timeout >= 0),

    character_slot_id INTEGER NOT NULL DEFAULT 0,
    -- 0x0123456789ABCDEF
    character_slot_order BIGINT NOT NULL DEFAULT 81985529216486895 CHECK (character_slot_order >= 0),
    character_slot_flags BIGINT NOT NULL DEFAULT 63 CHECK (character_slot_flags BETWEEN 0 AND 4294967295),
    character_password VARCHAR(11) DEFAULT NULL,
    character_question BIGINT NOT NULL DEFAULT 0 CHECK (character_question BETWEEN 0 AND 4294967295),
    character_answer VARCHAR(17) DEFAULT NULL,

    achievement_data BYTEA NOT NULL,
    warehouse_data BYTEA NOT NULL,
    merit_data BYTEA NOT NULL,
    collection_data BYTEA NOT NULL,

    created_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (created_at >= 0),
    updated_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (updated_at >= 0),

    PRIMARY KEY (account_id)
);
