#pragma once

#include <cstdint>
#include <filesystem>

namespace platform::storage {

// Bytes available to an unprivileged user on the filesystem holding `path`,
// or -1 if it cannot be determined.
int64_t free_bytes(const std::filesystem::path& path);

// Capture stops when free space falls below this (2 GB by default;
// override with LAPSED_MIN_FREE_MB for testing).
int64_t minimum_free_bytes();

}  // namespace platform::storage
