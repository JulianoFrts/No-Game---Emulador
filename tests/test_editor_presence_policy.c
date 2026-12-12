#include <assert.h>
#include "WorldSvr/EditorPresencePolicy.h"
int main(void) {
    assert(EditorPresenceKeepLease(1, 0, 0));
    assert(EditorPresenceKeepLease(0, 1, 0));
    assert(EditorPresenceKeepLease(0, 0, 1));
    /* Account connected at selection: no character/loading/save, so editable. */
    assert(!EditorPresenceKeepLease(0, 0, 0));
    assert(!EditorPresenceCanPublishReady(0, 1));
    assert(!EditorPresenceCanPublishReady(1, 0));
    assert(EditorPresenceCanPublishReady(1, 1));
    return 0;
}
