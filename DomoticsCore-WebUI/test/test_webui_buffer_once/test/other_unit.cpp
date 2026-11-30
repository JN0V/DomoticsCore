/**
 * @file other_unit.cpp
 * @brief The second source file of test_webui_buffer_once: it includes WebUI.h
 *        and hands back where it sees the update buffer and its lock.
 */

#include "buffer_access.h"

const void* updateBufferSeenByTheOtherUnit() {
    return updateBufferAsSeenHere();
}

const void* updateLockSeenByTheOtherUnit() {
    return updateLockAsSeenHere();
}
