#ifndef STATEMENT
#define STATEMENT(__NAME__, __QUERY__)
#endif

STATEMENT(
    AUTHDB_INSERT_ACCOUNT, 
    "INSERT INTO `accounts` (`username`, `email`, `salt`, `hash`) VALUES(?, ?, ?, ?);"
)

STATEMENT(
    AUTHDB_SELECT_ACCOUNT_BY_ID, 
    "SELECT * FROM `accounts` WHERE `id` = ? AND `deleted_at` IS NULL;"
)

STATEMENT(
    AUTHDB_SELECT_ACCOUNT_BY_USERNAME,
    "SELECT * FROM `accounts` WHERE `username` = ? AND `deleted_at` IS NULL;"
)

STATEMENT(
    AUTHDB_SELECT_SESSION,
    "SELECT * FROM `sessions` WHERE `account_id` = ?;"
)

#ifdef CABAL_DATABASE_POSTGRESQL
STATEMENT(AUTHDB_CLAIM_SESSION_INSERT,
    "INSERT INTO `sessions` (`account_id`, `online`, `session_key`, `session_ip`, `session_at`) VALUES (?, TRUE, ?, ?, UNIX_TIMESTAMP(CURRENT_TIMESTAMP)) ON CONFLICT (`account_id`) DO NOTHING;"
)
#else
STATEMENT(AUTHDB_CLAIM_SESSION_INSERT,
    "INSERT IGNORE INTO `sessions` (`account_id`, `online`, `session_key`, `session_ip`, `session_at`) VALUES (?, TRUE, ?, ?, UNIX_TIMESTAMP(CURRENT_TIMESTAMP));"
)
#endif
STATEMENT(AUTHDB_CLAIM_SESSION_UPDATE,
    "UPDATE `sessions` SET `online` = TRUE, `session_key` = ?, `session_ip` = ?, `session_at` = UNIX_TIMESTAMP(CURRENT_TIMESTAMP) WHERE `account_id` = ? AND `online` = FALSE;"
)
STATEMENT(AUTHDB_RELEASE_SESSION,
    "UPDATE `sessions` SET `online` = FALSE WHERE `account_id` = ? AND `online` = TRUE AND `session_key` = ?;"
)
STATEMENT(AUTHDB_RELEASE_ALL_SESSIONS,
    "UPDATE `sessions` SET `online` = FALSE WHERE `online` = TRUE;"
)

STATEMENT(
    AUTHDB_INSERT_BLACKLIST_ACCOUNT,
    "INSERT INTO `blacklists` (`account_id`, `description`) VALUES (?, ?);"
)

STATEMENT(
    AUTHDB_INSERT_BLACKLIST_ADDRESS,
    "INSERT INTO `blacklists` (`address_ip`, `description`) VALUES (?, ?);"
)

STATEMENT(
    AUTHDB_SELECT_BLACKLIST_BY_ID,
    "SELECT * FROM `blacklists` WHERE `account_id` = ?;"
)

STATEMENT(
    AUTHDB_SELECT_BLACKLIST_BY_IP,
    "SELECT * FROM `blacklists` WHERE `address_ip` = ?;"
)

#ifdef CABAL_DATABASE_POSTGRESQL
STATEMENT(
    AUTHDB_UPSERT_CHARACTER,
    "INSERT INTO `characters` (`account_id`, `server_id`, `character_count`) VALUES (?, ?, ?) ON CONFLICT (`account_id`, `server_id`) DO UPDATE SET `character_count` = ?;"
)
#else
STATEMENT(
    AUTHDB_UPSERT_CHARACTER,
    "INSERT INTO `characters` (`account_id`, `server_id`, `character_count`) VALUES (?, ?, ?) ON DUPLICATE KEY UPDATE `character_count` = ?;"
)
#endif

STATEMENT(
    AUTHDB_SELECT_CHARACTER_BY_ID,
    "SELECT * FROM `characters` WHERE `account_id` = ?;"
)

#undef STATEMENT
