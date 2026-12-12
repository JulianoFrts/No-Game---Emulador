#include "CoreLib/CoreLib.h"
#include <assert.h>
#include <time.h>

int main(void) {
    Timestamp start = GetMonotonicMilliseconds();
    clock_t cpu = clock();
    for (int i = 0; i < 20; i++) {
        Timestamp frame = GetMonotonicMilliseconds();
        WaitForNextTick(frame, 5);
    }
    Timestamp elapsed = GetMonotonicMilliseconds() - start;
    double cpu_ms = 1000.0 * (clock() - cpu) / CLOCKS_PER_SEC;
    printf("20 idle ticks: wall=%" PRIu64 " ms, CPU=%.3f ms\n", (UInt64)elapsed, cpu_ms);
    assert(elapsed >= 90);
    assert(cpu_ms < elapsed / 2.0);
    // A frame already over budget must not pay the entire interval again.
    start = GetMonotonicMilliseconds();
    WaitForNextTick(start - 1000, 500);
    assert(GetMonotonicMilliseconds() - start < 250);
    return 0;
}
