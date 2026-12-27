#include <CloverNT/API/Reflect/Marshal.hpp>
#include <CloverNT/API/Utils/Reentry.hpp>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

namespace {

struct Record {
    std::int32_t value{};
};

} // namespace

extern "C" CloverNT_EXPORT int clover_test_reentry() {
    using namespace CloverNT::Utils::Detail;
    static std::atomic<int> calls{0};
    static int              first, second;
    if (ReentryScope::depth(&first) != 0) {
        return -1;
    }
    {
        ReentryScope outer(&first);
        ReentryScope inner(&second);
        ReentryScope nested(&first);
        if (ReentryScope::depth(&first) != 2 || ReentryScope::depth(&second) != 1) {
            return -2;
        }
        bool separate = false;
        std::thread worker([&] { separate = ReentryScope::depth(&first) == 0; });
        worker.join();
        if (!separate) {
            return -3;
        }
    }
    if (ReentryScope::depth(&first) != 0 || ReentryScope::depth(&second) != 0) {
        return -4;
    }

    std::once_flag flag;
    try {
        InitializeOnce(flag, [] { throw 42; });
    } catch (int) {}
    int initialized = 0;
    InitializeOnce(flag, [&] {
        ++initialized;
        InitializeOnce(flag, [&] { ++initialized; });
    });
    InitializeOnce(flag, [&] { ++initialized; });
    const auto* schema = CloverNT::Reflect::SchemaOf<Record>();
    if (initialized != 1 || schema == nullptr || schema->fields.size() != 1) {
        return -5;
    }
    return ++calls;
}
