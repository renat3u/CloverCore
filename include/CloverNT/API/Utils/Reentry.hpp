#pragma once

#include <cstdint>
#include <mutex>
#include <utility>

#if defined(CloverNT_SYSTEM_MACOS) && !defined(CloverNT_CORE_BUILD) && !defined(CloverNT_API_STATIC)
#include <pthread.h>
#include <system_error>
#endif

namespace CloverNT::Utils::Detail {

// Track nested calls on the calling thread. The stack frames and their identities
// are borrowed only until the corresponding invocation returns.
class ReentryScope final {
public:
    explicit ReentryScope(const void* identity) : mIdentity(identity), mPrevious(current()) {
        set(this);
    }

    ~ReentryScope() {
        set(mPrevious);
    }

    ReentryScope(ReentryScope const&)            = delete;
    ReentryScope& operator=(ReentryScope const&) = delete;

    [[nodiscard]] static auto depth(const void* identity) -> std::int32_t {
        std::int32_t result = 0;
        for (auto* frame = current(); frame; frame = frame->mPrevious) {
            if (frame->mIdentity == identity) {
                ++result;
            }
        }
        return result;
    }

private:
    const void*   mIdentity;
    ReentryScope* mPrevious;

#if defined(CloverNT_SYSTEM_MACOS) && !defined(CloverNT_CORE_BUILD) && !defined(CloverNT_API_STATIC)
    // Mach-O thread-local variables can keep a plugin mapped after dlclose.
    // A single pthread key holds only the top stack address. No thread-exit
    // callback can outlive the plugin, and unloading releases the key.
    struct Key {
        pthread_key_t value{};
        Key() {
            if (const int error = ::pthread_key_create(&value, nullptr); error != 0) {
                throw std::system_error(error, std::generic_category(), "cannot create plugin thread key");
            }
        }
        ~Key() {
            (void) ::pthread_key_delete(value);
        }
    };

    [[nodiscard]] static auto key() -> pthread_key_t {
        static Key slot;
        return slot.value;
    }

    [[nodiscard]] static auto current() -> ReentryScope* {
        return static_cast<ReentryScope*>(::pthread_getspecific(key()));
    }

    static void set(ReentryScope* frame) {
        if (const int error = ::pthread_setspecific(key(), frame); error != 0) {
            throw std::system_error(error, std::generic_category(), "cannot set plugin thread context");
        }
    }
#else
    [[nodiscard]] static auto current() noexcept -> ReentryScope*& {
        static thread_local ReentryScope* top = nullptr;
        return top;
    }

    static void set(ReentryScope* frame) noexcept {
        current() = frame;
    }
#endif
};

// Recursive type graphs can refer back to a descriptor while it is being built.
// Only the initializing thread may see the partially populated descriptor.
template <class Init>
void InitializeOnce(std::once_flag& flag, Init&& init) {
    if (ReentryScope::depth(&flag) == 0) {
        std::call_once(flag, [&] {
            ReentryScope scope(&flag);
            std::forward<Init>(init)();
        });
    }
}

} // namespace CloverNT::Utils::Detail
