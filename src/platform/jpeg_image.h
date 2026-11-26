#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace platform::jpeg {

// Decodes `file` and fits it ("contain") into a target_w x target_h canvas
// filled with `background_rgb`. Uses libjpeg DCT scaling so a 1080p frame
// decodes in a few milliseconds. Output is LVGL ARGB8888 (B,G,R,A bytes).
bool decode_fit_argb8888(const std::filesystem::path& file,
                         int target_w,
                         int target_h,
                         uint32_t background_rgb,
                         std::vector<uint8_t>& out_pixels,
                         std::string* error = nullptr);

// Encodes packed RGB888 pixels to a JPEG file.
bool write_rgb888(const std::filesystem::path& file,
                  const uint8_t* rgb,
                  int width,
                  int height,
                  int quality,
                  std::string* error = nullptr);

}  // namespace platform::jpeg
