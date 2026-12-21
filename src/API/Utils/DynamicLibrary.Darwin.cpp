#include <CloverNT/API/Utils/DynamicLibrary.hpp>

#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>

#include <dlfcn.h>

namespace CloverNT::Utils {

namespace {

    [[nodiscard]] auto asciiLower(const std::string_view text) -> std::string {
        std::string out;
        out.reserve(text.size());
        for (const char ch: text) {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        }
        return out;
    }

    [[nodiscard]] bool isManagedUnresolvedError(const std::string_view err) noexcept {
        const auto lower = asciiLower(err);
        if (!lower.contains("symbol not found") && !lower.contains("undefined symbol")) {
            return false;
        }
        return err.contains("2v8") || err.contains("4node") || err.contains("5cppgc") || err.contains("12v8_inspector") ||
               err.contains("_uv_") || err.contains("_napi_") || err.contains("_node_");
    }

} // namespace

auto DynamicLibrary::load(std::filesystem::path const& path, std::filesystem::path const& searchDirectory)
        -> Expected<void> {
    (void) searchDirectory;
    if (mHandle != nullptr) {
        return unexpected(
                ErrorCategory::DynamicLibrary, CommonErrorCode::AlreadyLoaded, "dynamic library is already loaded");
    }

    // Installed plugins are read-only here. Preserve signatures and macOS approval metadata.
    void* const handle = ::dlopen(path.c_str(), RTLD_NOW);
    if (handle == nullptr) {
        const char* const message = ::dlerror();
        const std::string err = message != nullptr ? message : "dlopen failed";
        if (isManagedUnresolvedError(err)) {
            if (void* const lazyHandle = ::dlopen(path.c_str(), RTLD_LAZY); lazyHandle != nullptr) {
                mHandle = lazyHandle;
                return {};
            }
        }
        return unexpected(ErrorCategory::DynamicLibrary, CommonErrorCode::OperationFailed, err);
    }
    mHandle = handle;
    return {};
}

auto DynamicLibrary::close() -> Expected<void> {
    if (mHandle == nullptr) {
        return {};
    }
    if (::dlclose(mHandle) != 0) {
        if (auto const* message = ::dlerror(); message != nullptr) {
            return unexpected(ErrorCategory::DynamicLibrary, CommonErrorCode::OperationFailed, message);
        }
        return unexpected(ErrorCategory::DynamicLibrary, CommonErrorCode::OperationFailed, "dlclose failed");
    }
    mHandle = nullptr;
    return {};
}

auto DynamicLibrary::getSymbolAddress(const std::string_view name) const -> Expected<void*> {
    if (mHandle == nullptr) {
        return unexpected(ErrorCategory::DynamicLibrary, CommonErrorCode::NotLoaded, "dynamic library is not loaded");
    }
    ::dlerror();
    auto* address = ::dlsym(mHandle, std::string(name).c_str());
    if (auto const* message = ::dlerror(); message != nullptr) {
        return unexpected(ErrorCategory::DynamicLibrary, CommonErrorCode::NotFound, message);
    }
    return address;
}

} // namespace CloverNT::Utils
