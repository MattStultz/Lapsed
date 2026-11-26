#include "project_screen.h"

#include "jpeg_image.h"
#include "keys.h"
#include "lapse_project.h"
#include "ui_kit.h"

#include "src/misc/cache/instance/lv_image_cache.h"

#include <cstdio>
#include <ctime>
#include <string>

namespace screen {
namespace {

constexpr int32_t kPhotoWidth = 210;  // 16:9 in the 118 px content area
constexpr int32_t kPhotoHeight = 118;
constexpr int32_t kPanelX = kPhotoWidth + 6;
constexpr int32_t kPanelWidth = view::kScreenWidth - kPanelX - 4;

}  // namespace

ProjectScreen::ProjectScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

ProjectScreen::~ProjectScreen() {
    if (countdown_timer_) {
        lv_timer_delete(countdown_timer_);
        countdown_timer_ = nullptr;
    }
}

void ProjectScreen::build_content(lv_obj_t* content) {
    photo_frame_ = view::ui::box(content, kPhotoWidth, kPhotoHeight);
    lv_obj_set_pos(photo_frame_, 0, 0);
    lv_obj_set_style_bg_opa(photo_frame_, LV_OPA_COVER, 0);

    photo_ = lv_image_create(photo_frame_);
    lv_obj_set_pos(photo_, 0, 0);
    lv_obj_add_flag(photo_, LV_OBJ_FLAG_HIDDEN);

    placeholder_ = view::ui::label(photo_frame_, view::ui::font(assets(), 12),
                                   LV_SYMBOL_IMAGE "\nNo photos yet");
    lv_obj_set_style_text_align(placeholder_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(placeholder_);

    rec_badge_ = view::ui::label(photo_frame_, view::ui::font(assets(), 10, true), LV_SYMBOL_VIDEO " REC");
    lv_obj_set_style_bg_opa(rec_badge_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(rec_badge_, 3, 0);
    lv_obj_set_style_pad_hor(rec_badge_, 4, 0);
    lv_obj_set_style_pad_ver(rec_badge_, 1, 0);
    lv_obj_set_style_text_color(rec_badge_, lv_color_white(), 0);
    lv_obj_set_pos(rec_badge_, 4, 4);

    // Live camera view under the countdown (written by the capture worker).
    preview_ = lv_image_create(photo_frame_);
    lv_obj_set_pos(preview_, 0, 0);
    lv_obj_add_flag(preview_, LV_OBJ_FLAG_HIDDEN);

    // "Get ready" countdown shown over the photo before the first shot.
    countdown_ = view::ui::box(photo_frame_, kPhotoWidth, kPhotoHeight);
    lv_obj_set_style_bg_color(countdown_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(countdown_, LV_OPA_70, 0);
    countdown_number_ = view::ui::label(countdown_, view::ui::font(assets(), 28, true));
    lv_obj_set_style_text_font(countdown_number_, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(countdown_number_, lv_color_white(), 0);
    lv_obj_align(countdown_number_, LV_ALIGN_CENTER, 0, -10);
    countdown_caption_ = view::ui::label(countdown_, view::ui::font(assets(), 12),
                                         "Position the camera");
    lv_obj_set_style_text_color(countdown_caption_, lv_color_white(), 0);
    lv_obj_align(countdown_caption_, LV_ALIGN_CENTER, 0, 22);
    // Small dark pills keep the text readable over a bright live view.
    for (auto* label : {countdown_number_, countdown_caption_}) {
        lv_obj_set_style_bg_color(label, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(label, LV_OPA_50, 0);
        lv_obj_set_style_radius(label, 4, 0);
        lv_obj_set_style_pad_hor(label, 6, 0);
    }
    lv_obj_add_flag(countdown_, LV_OBJ_FLAG_HIDDEN);
    countdown_timer_ = lv_timer_create(countdown_timer_cb, 200, this);

    auto* panel = view::ui::box(content, kPanelWidth, kPhotoHeight);
    lv_obj_set_pos(panel, kPanelX, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_top(panel, 4, 0);
    lv_obj_set_style_pad_row(panel, 2, 0);

    const lv_font_t* body = view::ui::font(assets(), 12);
    status_ = view::ui::label(panel, view::ui::font(assets(), 14, true));
    frames_ = view::ui::label(panel, body);
    interval_ = view::ui::label(panel, body);
    timing_ = view::ui::label(panel, body);
    storage_ = view::ui::label(panel, body);

    progress_ = lv_bar_create(panel);
    lv_obj_set_size(progress_, kPanelWidth - 6, 6);
    lv_bar_set_range(progress_, 0, 100);

    message_ = view::ui::label(panel, view::ui::font(assets(), 10));
    lv_label_set_long_mode(message_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(message_, kPanelWidth);

    for (auto* label : {status_, frames_, interval_, timing_, storage_}) {
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_width(label, kPanelWidth);
    }
}

void ProjectScreen::refresh() {
    auto& vm = view_model();
    const auto colors = view::palette(vm.is_dark_mode());
    const auto& state = vm.project_state();
    const auto& exp = vm.export_state();

    lv_obj_set_style_bg_color(photo_frame_, lv_color_black(), 0);
    lv_obj_set_style_text_color(placeholder_, colors.text_disabled, 0);
    for (auto* label : {frames_, interval_, timing_, storage_}) {
        lv_obj_set_style_text_color(label, colors.text, 0);
    }

    // Status line
    if (vm.capturing()) {
        lv_label_set_text(status_, "Recording");
        lv_obj_set_style_text_color(status_, colors.error, 0);
    } else if (vm.exporting()) {
        const std::string text = std::string("Export ") + model::export_format_label(exp.format) + " " +
                                 std::to_string(exp.progress) + "%";
        lv_label_set_text(status_, text.c_str());
        lv_obj_set_style_text_color(status_, colors.info, 0);
    } else {
        lv_label_set_text(status_, "Stopped");
        lv_obj_set_style_text_color(status_, colors.text_disabled, 0);
    }

    const std::string frames =
        std::to_string(state.frames) + (state.frames == 1 ? " photo" : " photos");
    lv_label_set_text(frames_, frames.c_str());
    static constexpr const char* kShortUnits[] = {"s", "min", "h", "d"};
    const std::string every = "every " + std::to_string(state.interval.value) + " " +
                              kShortUnits[static_cast<int>(state.interval.unit)];
    lv_label_set_text(interval_, every.c_str());

    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    std::string timing;
    if (vm.capturing() && state.next_capture > 0) {
        const int64_t wait = state.next_capture - now;
        const bool first = now < state.countdown_until;
        timing = wait > 0 ? (first ? "first in " : "next in ") + model::format_duration(wait)
                          : "taking photo...";
    } else if (state.frames > 0) {
        char clip[48] = {};
        std::snprintf(clip, sizeof(clip), "clip %.1fs @24fps", state.frames / 24.0);
        timing = clip;
    }
    lv_label_set_text(timing_, timing.c_str());

    const int64_t free = vm.free_bytes();
    lv_label_set_text(storage_, free >= 0 ? (model::format_bytes(free) + " free").c_str() : "");

    // Progress bar only while exporting.
    if (vm.exporting()) {
        lv_obj_remove_flag(progress_, LV_OBJ_FLAG_HIDDEN);
        lv_bar_set_value(progress_, exp.progress, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(progress_, colors.border, LV_PART_MAIN);
        lv_obj_set_style_bg_color(progress_, colors.info, LV_PART_INDICATOR);
    } else {
        lv_obj_add_flag(progress_, LV_OBJ_FLAG_HIDDEN);
    }

    // Message: stop reason / camera error first, then the last export result.
    std::string message = state.message;
    lv_color_t message_color = colors.warning;
    if (message.empty() && !vm.exporting() && !vm.capturing()) {
        if (exp.status == model::ExportStatus::Done) {
            message = "Saved " + exp.output;
            message_color = colors.success;
        } else if (exp.status == model::ExportStatus::Failed) {
            message = "Export failed: " + exp.message;
            message_color = colors.error;
        }
    }
    lv_label_set_text(message_, message.c_str());
    lv_obj_set_style_text_color(message_, message_color, 0);

    // Blinking REC badge while capturing.
    blink_ = !blink_;
    lv_obj_set_style_bg_color(rec_badge_, colors.error, 0);
    if (vm.capturing()) {
        lv_obj_remove_flag(rec_badge_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(rec_badge_, blink_ ? LV_OPA_COVER : LV_OPA_60, 0);
    } else {
        lv_obj_add_flag(rec_badge_, LV_OBJ_FLAG_HIDDEN);
    }

    update_photo();
    update_soft_keys();
    update_countdown();
}

void ProjectScreen::update_countdown() {
    const auto& state = view_model().project_state();
    const int64_t remaining = state.countdown_until - static_cast<int64_t>(std::time(nullptr));
    const bool counting_down = view_model().capturing() && remaining > 0;
    update_preview(counting_down);
    if (!counting_down) {
        lv_obj_add_flag(countdown_, LV_OBJ_FLAG_HIDDEN);
        if (shown_frame_.empty()) {
            lv_obj_remove_flag(placeholder_, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    lv_obj_add_flag(placeholder_, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(countdown_number_, std::to_string(remaining).c_str());
    lv_label_set_text(timing_, ("first in " + std::to_string(remaining) + "s").c_str());
    lv_obj_remove_flag(countdown_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(countdown_);
}

void ProjectScreen::update_preview(bool counting_down) {
    namespace fs = std::filesystem;
    const fs::path file = view_model().project_dir() / model::kPreviewFile;
    std::error_code ec;
    if (!counting_down) {
        if (preview_shown_) {
            lv_obj_add_flag(preview_, LV_OBJ_FLAG_HIDDEN);
            preview_shown_ = false;
        }
        lv_obj_set_style_bg_opa(countdown_, LV_OPA_70, 0);
        return;
    }
    // Only decode when the worker has written a new frame (and the screen is
    // on). Once the worker hands the camera over for the first photo the
    // file disappears; keep showing the last frame until the countdown ends.
    const auto stamp = fs::exists(file, ec) ? fs::last_write_time(file, ec) : preview_stamp_;
    if (!ec && fs::exists(file, ec) && (stamp != preview_stamp_ || !preview_shown_) && view_model().screen_on()) {
        std::vector<uint8_t> pixels;
        if (platform::jpeg::decode_fit_argb8888(file, kPhotoWidth, kPhotoHeight, 0x000000, pixels)) {
            preview_stamp_ = stamp;
            preview_pixels_ = std::move(pixels);
            lv_image_cache_drop(&preview_dsc_);
            preview_dsc_ = {};
            preview_dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
            preview_dsc_.header.cf = LV_COLOR_FORMAT_ARGB8888;
            preview_dsc_.header.w = kPhotoWidth;
            preview_dsc_.header.h = kPhotoHeight;
            preview_dsc_.header.stride = kPhotoWidth * 4;
            preview_dsc_.data_size = static_cast<uint32_t>(preview_pixels_.size());
            preview_dsc_.data = preview_pixels_.data();
            lv_image_set_src(preview_, &preview_dsc_);
            lv_obj_invalidate(preview_);
            lv_obj_remove_flag(preview_, LV_OBJ_FLAG_HIDDEN);
            preview_shown_ = true;
        }
    }
    // Light veil so the live view stays visible behind the number.
    lv_obj_set_style_bg_opa(countdown_, preview_shown_ ? LV_OPA_20 : LV_OPA_70, 0);
}

void ProjectScreen::countdown_timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<ProjectScreen*>(lv_timer_get_user_data(timer));
    if (self) {
        self->update_countdown();
    }
}

void ProjectScreen::update_photo() {
    const auto& state = view_model().project_state();
    if (state.last_frame.empty()) {
        lv_obj_add_flag(photo_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(placeholder_, LV_OBJ_FLAG_HIDDEN);
        shown_frame_.clear();
        return;
    }
    // Decoding costs CPU; skip it while the screen is off and catch up on wake.
    if (state.last_frame == shown_frame_ || !view_model().screen_on()) {
        return;
    }
    std::vector<uint8_t> pixels;
    if (!platform::jpeg::decode_fit_argb8888(view_model().project_dir() / state.last_frame,
                                             kPhotoWidth, kPhotoHeight, 0x000000, pixels)) {
        return;  // keep showing the previous frame
    }
    photo_pixels_ = std::move(pixels);
    shown_frame_ = state.last_frame;

    lv_image_cache_drop(&photo_dsc_);
    photo_dsc_ = {};
    photo_dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
    photo_dsc_.header.cf = LV_COLOR_FORMAT_ARGB8888;
    photo_dsc_.header.w = kPhotoWidth;
    photo_dsc_.header.h = kPhotoHeight;
    photo_dsc_.header.stride = kPhotoWidth * 4;
    photo_dsc_.data_size = static_cast<uint32_t>(photo_pixels_.size());
    photo_dsc_.data = photo_pixels_.data();
    lv_image_set_src(photo_, &photo_dsc_);
    lv_obj_invalidate(photo_);
    lv_obj_remove_flag(photo_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(placeholder_, LV_OBJ_FLAG_HIDDEN);
}

void ProjectScreen::update_soft_keys() {
    auto& vm = view_model();
    auto& keys = soft_keys();
    if (vm.can_start()) {
        keys.set_key(0, LV_SYMBOL_PLAY, "Start", view::widgets::SoftKeyTone::Primary);
    } else {
        keys.clear_key(0);
    }
    if (vm.can_export()) {
        keys.set_key(1, LV_SYMBOL_UPLOAD, "Export");
    } else {
        keys.clear_key(1);
    }
    if (vm.can_start()) {
        keys.set_key(2, LV_SYMBOL_PLUS, "New");
    } else {
        keys.clear_key(2);
    }
    if (vm.can_view()) {
        keys.set_key(3, LV_SYMBOL_PLAY, "View");
    } else {
        keys.clear_key(3);
    }
    if (vm.can_stop()) {
        keys.set_key(4, LV_SYMBOL_STOP, "Stop", view::widgets::SoftKeyTone::Danger);
    } else {
        keys.clear_key(4);
    }
}

void ProjectScreen::handle_key(uint32_t key, bool long_pressed) {
    if (long_pressed) {
        return;
    }
    switch (view::keys::classify(key)) {
        case view::keys::Action::Soft1:
            view_model().start_capture();
            break;
        case view::keys::Action::Soft2:
            view_model().open_export();
            break;
        case view::keys::Action::Soft3:
            if (view_model().can_start()) {
                view_model().open_new_lapse();
            }
            break;
        case view::keys::Action::Soft4:
            view_model().open_player();
            break;
        case view::keys::Action::Soft5:
            view_model().stop_capture();
            break;
        default:
            break;
    }
}

}  // namespace screen
