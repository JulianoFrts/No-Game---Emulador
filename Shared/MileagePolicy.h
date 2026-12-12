#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Persist this account-scoped state atomically with any wallet credit. */
struct MileagePolicyState {
    int32_t day_key;       /* Local YYYYMMDD supplied by the caller; zero means uninitialized. */
    uint64_t progress_ms;  /* Eligible time modulo period_ms. */
    uint64_t earned_today;
};

struct MileagePolicyResult {
    struct MileagePolicyState next_state;
    uint64_t credit;
};

/*
 * Advances an account's daily mileage accrual without reading a clock or doing
 * I/O. The caller supplies monotonic elapsed time and a local day key. Samples
 * that cross a day boundary, regress in day_key, have an invalid clock, or are
 * larger than max_sample_delta_ms are discarded conservatively.
 */
static inline struct MileagePolicyResult MileagePolicyAdvance(
    struct MileagePolicyState state,
    int32_t day_key,
    uint64_t monotonic_delta_ms,
    bool valid_clock,
    bool eligible,
    uint64_t max_sample_delta_ms,
    uint64_t period_ms,
    uint64_t reward,
    uint64_t daily_cap
) {
    struct MileagePolicyResult result = { state, 0 };

    if (day_key <= 0 || state.day_key < 0) return result;
    if (state.day_key > 0 && day_key < state.day_key) return result;

    if (state.day_key == 0) {
        result.next_state.day_key = day_key;
    } else if (day_key > state.day_key) {
        result.next_state.day_key = day_key;
        result.next_state.earned_today = 0;
        /* Keep the partial period; the sample straddling midnight is dropped. */
        return result;
    }

    if (!max_sample_delta_ms || !period_ms || !reward || !daily_cap ||
        !valid_clock || !eligible || !monotonic_delta_ms ||
        monotonic_delta_ms > max_sample_delta_ms ||
        result.next_state.earned_today >= daily_cap ||
        result.next_state.progress_ms >= period_ms) {
        return result;
    }

    uint64_t needed = period_ms - result.next_state.progress_ms;
    if (monotonic_delta_ms < needed) {
        result.next_state.progress_ms += monotonic_delta_ms;
        return result;
    }

    uint64_t after_first_credit = monotonic_delta_ms - needed;
    uint64_t thresholds = after_first_credit / period_ms + 1;
    uint64_t available = daily_cap - result.next_state.earned_today;
    uint64_t thresholds_to_cap = available / reward + (available % reward != 0);

    if (thresholds >= thresholds_to_cap) {
        /* The remainder is measured at the precise threshold that fills the cap. */
        result.credit = available;
        result.next_state.earned_today = daily_cap;
        result.next_state.progress_ms = after_first_credit - (thresholds_to_cap - 1) * period_ms;
        return result;
    }

    result.credit = thresholds * reward;
    result.next_state.earned_today += result.credit;
    result.next_state.progress_ms = after_first_credit % period_ms;
    return result;
}
