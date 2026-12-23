#pragma once
/**
 * @file buffer_access.h
 * @brief Reaches the update buffer and its lock of WebUIComponent from a test.
 *
 * Both are private statics, and a test reads where they live, not what they
 * hold. An explicit instantiation is not access-checked, which hands the
 * member's address out without touching the component. Everything is in an
 * unnamed namespace: each source file has its own copy of this helper, so the
 * helper itself never collides at link time.
 */

#include <DomoticsCore/WebUI.h>

namespace {

template <typename Tag, typename Tag::type Member>
struct Reach {
    friend typename Tag::type reach(Tag) { return Member; }
};

struct BufferTag {
    using type = char (*)[WEBUI_WS_BUFFER_SIZE];
    friend type reach(BufferTag);
};

struct LockTag {
    using type = DomoticsCore::HAL::Platform::RecursiveLock*;
    friend type reach(LockTag);
};

template struct Reach<BufferTag, &DomoticsCore::Components::WebUIComponent::wsBuffer_>;
template struct Reach<LockTag, &DomoticsCore::Components::WebUIComponent::bufferLock_>;

const void* updateBufferAsSeenHere() {
    char* first = *reach(BufferTag{});
    return first;
}

const void* updateLockAsSeenHere() {
    return reach(LockTag{});
}

}  // namespace
