#include "storage.h"

#include <cstdlib>

#include <sys/statvfs.h>

namespace platform::storage {

int64_t free_bytes(const std::filesystem::path& path) {
    struct statvfs info {};
    if (statvfs(path.c_str(), &info) != 0) {
        return -1;
    }
    return static_cast<int64_t>(info.f_bavail) * static_cast<int64_t>(info.f_frsize);
}

int64_t minimum_free_bytes() {
    constexpr int64_t kMiB = 1024LL * 1024LL;
    if (const char* override_mb = std::getenv("LAPSED_MIN_FREE_MB")) {
        char* end = nullptr;
        const long long value = std::strtoll(override_mb, &end, 10);
        if (end && *end == '\0' && value >= 0) {
            return value * kMiB;
        }
    }
    return 2048 * kMiB;
}

}  // namespace platform::storage
