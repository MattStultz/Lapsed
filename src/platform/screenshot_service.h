/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <string>

namespace platform::screenshot {

struct CaptureResult {
    bool success{false};
    std::string path;
    std::string error;
};

CaptureResult capture_active_screen();

// Saves the active screen composited with the top layer (toasts, dialogs,
// screen-off overlay) to `path` as PNG. Used by the simulator test hook.
CaptureResult capture_composited(const std::string& path);

} // namespace platform::screenshot
