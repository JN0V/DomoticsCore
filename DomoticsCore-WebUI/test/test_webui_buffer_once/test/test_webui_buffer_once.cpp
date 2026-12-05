/**
 * @file test_webui_buffer_once.cpp
 * @brief The update buffer and its lock of the WebUI component are one object
 *        each in the program, however many source files include WebUI.h.
 *
 * This suite is two translation units: this one, and other_unit.cpp, which
 * includes the same header and hands back the addresses it sees. That the
 * program links at all is the first scenario; the same addresses from both
 * files are the second.
 */

#include <unity.h>

#include "buffer_access.h"

// Defined in other_unit.cpp.
const void* updateBufferSeenByTheOtherUnit();
const void* updateLockSeenByTheOtherUnit();

void setUp() {}
void tearDown() {}

// Two source files
// Given two source files that both include WebUI.h,
// When they are linked,
// Then there is no duplicate-definition error: the program links, and both
// files reach the buffer.
void test_two_source_files_including_webui_link() {
    TEST_ASSERT_NOT_NULL(updateBufferAsSeenHere());
    TEST_ASSERT_NOT_NULL(updateBufferSeenByTheOtherUnit());
    TEST_ASSERT_NOT_NULL(updateLockAsSeenHere());
    TEST_ASSERT_NOT_NULL(updateLockSeenByTheOtherUnit());
}

// One buffer
// Given the two source files,
// When each reads the update buffer,
// Then both use the same buffer and lock.
void test_both_source_files_use_one_buffer_and_lock() {
    TEST_ASSERT_EQUAL_PTR_MESSAGE(updateBufferAsSeenHere(), updateBufferSeenByTheOtherUnit(),
                                  "each source file including WebUI.h carries its own update buffer");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(updateLockAsSeenHere(), updateLockSeenByTheOtherUnit(),
                                  "each source file including WebUI.h carries its own buffer lock");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_two_source_files_including_webui_link);
    RUN_TEST(test_both_source_files_use_one_buffer_and_lock);
    return UNITY_END();
}
