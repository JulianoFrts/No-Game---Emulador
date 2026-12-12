CREATE TABLE subpasswords (
    account_id INTEGER NOT NULL,

    equipment_password VARCHAR(11) DEFAULT NULL,
    equipment_question BIGINT NOT NULL DEFAULT 0 CHECK (equipment_question BETWEEN 0 AND 4294967295),
    equipment_answer VARCHAR(17) DEFAULT NULL,
    equipment_locked BOOLEAN DEFAULT FALSE,

    warehouse_password VARCHAR(11) DEFAULT NULL,
    warehouse_question BIGINT NOT NULL DEFAULT 0 CHECK (warehouse_question BETWEEN 0 AND 4294967295),
    warehouse_answer VARCHAR(17) DEFAULT NULL,
    warehouse_locked BOOLEAN DEFAULT FALSE,

    created_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (created_at >= 0),
    updated_at BIGINT NOT NULL DEFAULT unix_timestamp() CHECK (updated_at >= 0),

    PRIMARY KEY (account_id)
);
