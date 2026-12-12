#pragma once
/* A connected account at character selection is editable after its final save. */
static inline int EditorPresenceKeepLease(int active, int saving, int loading) { return active || saving || loading; }
static inline int EditorPresenceCanPublishReady(int databaseHealthy, int registered) { return databaseHealthy && registered; }
