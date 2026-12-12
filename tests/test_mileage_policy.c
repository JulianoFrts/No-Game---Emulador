#include "Shared/MileagePolicy.h"
#include "WorldSvr/MileageSession.h"

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static struct MileagePolicyResult advance(
    struct MileagePolicyState state,
    int32_t day_key,
    uint64_t delta_ms,
    bool valid_clock,
    bool eligible
) {
    return MileagePolicyAdvance(
        state,
        day_key,
        delta_ms,
        valid_clock,
        eligible,
        60000,
        60000,
        1,
        60
    );
}

int main(void) {
    char first_session[37] = {0}, second_session[37] = {0};
    srand(100);
    assert(EnsureMileageSessionId(first_session));
    srand(100);
    assert(EnsureMileageSessionId(second_session));
    assert(strcmp(first_session, second_session) != 0);
    assert(strlen(first_session) == 36 && first_session[14] == '4');
    assert(strchr("89ab", first_session[19]) != NULL);
    char retry_session[37];
    memcpy(retry_session, first_session, sizeof(retry_session));
    assert(EnsureMileageSessionId(first_session));
    assert(strcmp(first_session, retry_session) == 0);
    const int32_t day1 = 20261103;
    const int32_t day2 = 20261104;
    struct MileagePolicyState empty = {0};
    struct MileagePolicyResult result;

    /* Eligible time accumulates across calls and safe zones pause it. */
    result = advance(empty, day1, 30000, true, true);
    assert(result.credit == 0);
    assert(result.next_state.day_key == day1);
    assert(result.next_state.progress_ms == 30000);

    /* Paused in safezone: progress unchanged */
    result = advance(result.next_state, day1, 30000, true, false);
    assert(result.credit == 0);
    assert(result.next_state.progress_ms == 30000);

    /* Active again: 30000 + 30000 = 60000 ms (1 minute) -> 1 point rewarded */
    result = advance(result.next_state, day1, 30000, true, true);
    assert(result.credit == 1);
    assert(result.next_state.earned_today == 1);
    assert(result.next_state.progress_ms == 0);

    /* Advance 58 more full minutes to reach 59 earned points */
    for (int n = 0; n < 58; ++n) {
        result = advance(result.next_state, day1, 60000, true, true);
        assert(result.credit == 1);
    }
    assert(result.next_state.earned_today == 59);

    /* 60th minute reaches daily cap (60) */
    result = advance(result.next_state, day1, 60000, true, true);
    assert(result.credit == 1);
    assert(result.next_state.earned_today == 60);
    assert(result.next_state.progress_ms == 0);

    /* At cap, more time is ignored and cannot be banked for tomorrow. */
    result = advance(result.next_state, day1, 60000, true, true);
    assert(result.credit == 0);
    assert(result.next_state.progress_ms == 0);

    /* Keep only the remainder present exactly when the cap is reached. */
    struct MileagePolicyState almost = { day1, 50000, 59 };
    result = advance(almost, day1, 20000, true, true);
    assert(result.credit == 1);
    assert(result.next_state.earned_today == 60);
    assert(result.next_state.progress_ms == 10000);
    result = advance(result.next_state, day2, 0, true, false);
    assert(result.credit == 0);
    assert(result.next_state.day_key == day2);
    assert(result.next_state.earned_today == 0);
    assert(result.next_state.progress_ms == 10000);

    /* A day transition resets the daily award and drops crossing-day time. */
    struct MileagePolicyState prior = { day1, 30000, 0 };
    result = advance(prior, day2, 60000, true, true);
    assert(result.credit == 0);
    assert(result.next_state.day_key == day2);
    assert(result.next_state.progress_ms == 30000);
    assert(result.next_state.earned_today == 0);

    /* Invalid clocks, excessive gaps and clock/day regressions discard time. */
    result = advance(prior, day1, 1000, false, true);
    assert(result.next_state.progress_ms == prior.progress_ms);
    result = advance(prior, day1, 60001, true, true);
    assert(result.next_state.progress_ms == prior.progress_ms);
    result = advance(prior, day1 - 1, 1000, true, true);
    assert(result.next_state.day_key == prior.day_key);
    assert(result.next_state.progress_ms == prior.progress_ms);

    /* Invalid tuning parameters do not grant or mutate accrual state. */
    result = MileagePolicyAdvance(prior, day1, 30000, true, true, 60000, 0, 1, 60);
    assert(result.credit == 0);
    assert(result.next_state.progress_ms == prior.progress_ms);
    result = MileagePolicyAdvance(prior, day1, 30000, true, true, 60000, 60000, 0, 60);
    assert(result.credit == 0);
    assert(result.next_state.progress_ms == prior.progress_ms);
    result = MileagePolicyAdvance(prior, day1, 30000, true, true, 60000, 60000, 1, 0);
    assert(result.credit == 0);
    assert(result.next_state.progress_ms == prior.progress_ms);
    result = MileagePolicyAdvance(prior, day1, 30000, true, true, 0, 60000, 1, 60);
    assert(result.credit == 0);
    assert(result.next_state.progress_ms == prior.progress_ms);
    result = advance(prior, 0, 30000, true, true);
    assert(result.next_state.day_key == prior.day_key);
    assert(result.next_state.progress_ms == prior.progress_ms);

    /* Arithmetic remains defined at uint64 limits. */
    struct MileagePolicyState huge = { day1, UINT64_MAX - 11, 0 };
    result = MileagePolicyAdvance(huge, day1, 20, true, true, 20, UINT64_MAX, 1, 60);
    assert(result.credit == 1);
    assert(result.next_state.progress_ms == 9);
    return 0;
}
