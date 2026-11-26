#include "jpeg_image.h"

#include <algorithm>
#include <csetjmp>
#include <cstdio>

extern "C" {
#include <jpeglib.h>
}

namespace platform::jpeg {
namespace {

struct ErrorManager {
    jpeg_error_mgr base;
    std::jmp_buf jump;
    char message[JMSG_LENGTH_MAX];
};

void error_exit(j_common_ptr cinfo) {
    auto* manager = reinterpret_cast<ErrorManager*>(cinfo->err);
    (*cinfo->err->format_message)(cinfo, manager->message);
    std::longjmp(manager->jump, 1);
}

void silent_output(j_common_ptr) {}

struct FileCloser {
    FILE* file;
    ~FileCloser() {
        if (file) {
            std::fclose(file);
        }
    }
};

}  // namespace

bool decode_fit_argb8888(const std::filesystem::path& file,
                         int target_w,
                         int target_h,
                         uint32_t background_rgb,
                         std::vector<uint8_t>& out_pixels,
                         std::string* error) {
    if (target_w <= 0 || target_h <= 0) {
        return false;
    }
    FILE* input = std::fopen(file.c_str(), "rb");
    if (!input) {
        if (error) *error = "cannot open " + file.string();
        return false;
    }
    FileCloser closer{input};

    jpeg_decompress_struct cinfo{};
    ErrorManager err{};
    cinfo.err = jpeg_std_error(&err.base);
    err.base.error_exit = error_exit;
    err.base.output_message = silent_output;
    std::vector<uint8_t> rgb;

    if (setjmp(err.jump)) {
        jpeg_destroy_decompress(&cinfo);
        if (error) *error = err.message;
        return false;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_stdio_src(&cinfo, input);
    jpeg_read_header(&cinfo, TRUE);

    const int src_w = static_cast<int>(cinfo.image_width);
    const int src_h = static_cast<int>(cinfo.image_height);
    const double fit = std::min(static_cast<double>(target_w) / src_w,
                                static_cast<double>(target_h) / src_h);
    const int fit_w = std::max(1, static_cast<int>(src_w * fit + 0.5));
    const int fit_h = std::max(1, static_cast<int>(src_h * fit + 0.5));

    // Largest DCT downscale (1/8, 1/4, 1/2) that stays at or above the fit size.
    unsigned int denom = 1;
    for (unsigned int candidate : {8u, 4u, 2u}) {
        if (src_w / static_cast<int>(candidate) >= fit_w &&
            src_h / static_cast<int>(candidate) >= fit_h) {
            denom = candidate;
            break;
        }
    }
    cinfo.scale_num = 1;
    cinfo.scale_denom = denom;
    cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method = JDCT_IFAST;
    cinfo.do_fancy_upsampling = FALSE;
    jpeg_start_decompress(&cinfo);

    const int dec_w = static_cast<int>(cinfo.output_width);
    const int dec_h = static_cast<int>(cinfo.output_height);
    const int row_bytes = dec_w * static_cast<int>(cinfo.output_components);
    rgb.resize(static_cast<size_t>(row_bytes) * dec_h);
    while (cinfo.output_scanline < cinfo.output_height) {
        JSAMPROW row = rgb.data() + static_cast<size_t>(cinfo.output_scanline) * row_bytes;
        jpeg_read_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);

    // Fill background, then box-filter resample into the centered fit rect.
    out_pixels.assign(static_cast<size_t>(target_w) * target_h * 4, 0);
    const uint8_t bg_r = (background_rgb >> 16) & 0xFF;
    const uint8_t bg_g = (background_rgb >> 8) & 0xFF;
    const uint8_t bg_b = background_rgb & 0xFF;
    for (size_t i = 0; i < out_pixels.size(); i += 4) {
        out_pixels[i + 0] = bg_b;
        out_pixels[i + 1] = bg_g;
        out_pixels[i + 2] = bg_r;
        out_pixels[i + 3] = 0xFF;
    }

    const int offset_x = (target_w - fit_w) / 2;
    const int offset_y = (target_h - fit_h) / 2;
    const double scale_x = static_cast<double>(dec_w) / fit_w;
    const double scale_y = static_cast<double>(dec_h) / fit_h;
    for (int y = 0; y < fit_h; ++y) {
        const int sy0 = static_cast<int>(y * scale_y);
        const int sy1 = std::max(sy0 + 1, std::min(dec_h, static_cast<int>((y + 1) * scale_y)));
        for (int x = 0; x < fit_w; ++x) {
            const int sx0 = static_cast<int>(x * scale_x);
            const int sx1 = std::max(sx0 + 1, std::min(dec_w, static_cast<int>((x + 1) * scale_x)));
            unsigned int r = 0, g = 0, b = 0, n = 0;
            for (int sy = sy0; sy < sy1; ++sy) {
                const uint8_t* src = rgb.data() + static_cast<size_t>(sy) * row_bytes + sx0 * 3;
                for (int sx = sx0; sx < sx1; ++sx, src += 3) {
                    r += src[0];
                    g += src[1];
                    b += src[2];
                    ++n;
                }
            }
            uint8_t* dst = out_pixels.data() +
                           (static_cast<size_t>(y + offset_y) * target_w + (x + offset_x)) * 4;
            dst[0] = static_cast<uint8_t>(b / n);
            dst[1] = static_cast<uint8_t>(g / n);
            dst[2] = static_cast<uint8_t>(r / n);
            dst[3] = 0xFF;
        }
    }
    return true;
}

bool write_rgb888(const std::filesystem::path& file,
                  const uint8_t* rgb,
                  int width,
                  int height,
                  int quality,
                  std::string* error) {
    FILE* output = std::fopen(file.c_str(), "wb");
    if (!output) {
        if (error) *error = "cannot write " + file.string();
        return false;
    }
    FileCloser closer{output};

    jpeg_compress_struct cinfo{};
    ErrorManager err{};
    cinfo.err = jpeg_std_error(&err.base);
    err.base.error_exit = error_exit;
    err.base.output_message = silent_output;
    if (setjmp(err.jump)) {
        jpeg_destroy_compress(&cinfo);
        if (error) *error = err.message;
        return false;
    }

    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, output);
    cinfo.image_width = static_cast<JDIMENSION>(width);
    cinfo.image_height = static_cast<JDIMENSION>(height);
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);
    jpeg_start_compress(&cinfo, TRUE);
    const int row_bytes = width * 3;
    while (cinfo.next_scanline < cinfo.image_height) {
        JSAMPROW row = const_cast<uint8_t*>(rgb + static_cast<size_t>(cinfo.next_scanline) * row_bytes);
        jpeg_write_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    return true;
}

}  // namespace platform::jpeg
