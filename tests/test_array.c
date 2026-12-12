#include <CoreLib/Array.h>

int main(int argc, char **argv) {
    assert(argc == 2);
    Array array;
    if (strcmp(argv[1], "init") == 0) {
        UInt64 values[] = {11, 22, 33};
        ArrayInitialize(&array, sizeof(UInt64), (UInt8 *)values, 3);
        assert(array.Count == 3);
        assert(*(UInt64 *)ArrayGetElementAtIndex(&array, 2) == 33);
    } else {
        UInt64 value = 0x123456789abcdef0ULL;
        ArrayInitializeEmpty(&array, sizeof(value), 32);
        ArrayRemoveAllElements(&array, false);
        for (int i = 0; i < ARRAY_MIN_CAPACITY; ++i) {
            ArrayAppendElement(&array, (UInt8 *)&value);
        }
        assert(array.Count == ARRAY_MIN_CAPACITY);
        assert(*(UInt64 *)ArrayGetElementAtIndex(&array, ARRAY_MIN_CAPACITY-1) == value);
    }
    ArrayDeinitialize(&array);
    return 0;
}
