#include "player_screen.h"

#include "keys.h"
#include "ui_kit.h"

#include "src/misc/cache/instance/lv_image_cache.h"

#include <string>

namespace screen {
namespace {

// 16:9 at the full 170 px screen height.
constexpr int32_t kVideoWidth = 302;
constexpr int32_t kVideoHeight = 170;
constexpr uint32_t kOverlayVisibleMs = 3000;

}  // namespace

PlayerScreen::PlayerScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

PlayerScreen::~PlayerScreen() {
    if (frame_timer_) {
        lv_timer_delete(frame_timer_);
    }
    if (hide_timer_) {
        lv_timer_delete(hide_timer_);
    }
    decoder_.reset();  // stops ffmpeg
}

void PlayerScreen::build_content(lv_obj_t* content) {
    // Cover the whole display (title bar and soft keys included).
    stage_ = view::ui::box(lv_obj_get_parent(content), view::kScreenWidth, view::kScreenHeight);
    lv_obj_set_pos(stage_, 0, 0);
    lv_obj_set_style_bg_color(stage_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(stage_, LV_OPA_COVER, 0);

    video_ = lv_image_create(stage_);
    lv_obj_align(video_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(video_, LV_OBJ_FLAG_HIDDEN);

    status_ = view::ui::label(stage_, view::ui::font(assets(), 14), "Loading...");
    lv_obj_set_style_text_color(status_, lv_color_white(), 0);
    lv_obj_set_style_text_align(status_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(status_);

    top_bar_ = view::ui::box(stage_, view::kScreenWidth, 22);
    lv_obj_set_pos(top_bar_, 0, 0);
    lv_obj_set_style_bg_color(top_bar_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(top_bar_, LV_OPA_60, 0);
    file_label_ = view::ui::label(top_bar_, view::ui::font(assets(), 12, true));
    lv_obj_set_style_text_color(file_label_, lv_color_white(), 0);
    lv_obj_align(file_label_, LV_ALIGN_LEFT_MID, 8, 0);

    bottom_bar_ = view::ui::box(stage_, view::kScreenWidth, 20);
    lv_obj_align(bottom_bar_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(bottom_bar_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(bottom_bar_, LV_OPA_60, 0);
    hint_label_ = view::ui::label(bottom_bar_, view::ui::font(assets(), 10));
    lv_obj_set_style_text_color(hint_label_, lv_color_white(), 0);
    lv_obj_center(hint_label_);

    frame_timer_ = lv_timer_create(frame_timer_cb, 100, this);
    hide_timer_ = lv_timer_create(hide_timer_cb, kOverlayVisibleMs, this);
    lv_timer_set_repeat_count(hide_timer_, 1);
    lv_timer_set_auto_delete(hide_timer_, false);
}

void PlayerScreen::refresh() {
    // Start (or switch to) whichever export the view model points at.
    const auto file = view_model().player_file();
    if (file.empty()) {
        lv_label_set_text(status_, "No exports yet");
        return;
    }
    if (file != file_) {
        file_ = file;
        start_file();
    }
    update_overlay_text();
}

void PlayerScreen::start_file() {
    fps_ = platform::video::frame_rate_for(file_);
    if (!decoder_) {
        decoder_ = std::make_unique<platform::video::Decoder>();
    }
    std::string error;
    use_hardware_ = true;
    if (!decoder_->open(file_, kVideoWidth, kVideoHeight, use_hardware_, &error)) {
        lv_label_set_text(status_, ("Can't play this file\n" + error).c_str());
        lv_obj_remove_flag(status_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(video_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    paused_ = false;
    lv_label_set_text(status_, "Loading...");
    lv_obj_remove_flag(status_, LV_OBJ_FLAG_HIDDEN);
    lv_timer_set_period(frame_timer_, static_cast<uint32_t>(1000 / std::max(1, fps_)));
    lv_timer_resume(frame_timer_);
    show_overlay();
}

void PlayerScreen::tick() {
    if (!decoder_ || paused_) {
        return;
    }
    if (decoder_->poll_frame()) {
        shown_ = decoder_->frame();
        lv_image_cache_drop(&frame_dsc_);
        frame_dsc_ = {};
        frame_dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
        frame_dsc_.header.cf = LV_COLOR_FORMAT_ARGB8888;
        frame_dsc_.header.w = kVideoWidth;
        frame_dsc_.header.h = kVideoHeight;
        frame_dsc_.header.stride = kVideoWidth * 4;
        frame_dsc_.data_size = static_cast<uint32_t>(shown_.size());
        frame_dsc_.data = shown_.data();
        lv_image_set_src(video_, &frame_dsc_);
        lv_obj_invalidate(video_);
        lv_obj_remove_flag(video_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(status_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (decoder_->ended()) {
        if (decoder_->failed() && decoder_->using_hardware()) {
            // Hardware decoder unavailable or refused this file: use software.
            use_hardware_ = false;
            std::string error;
            decoder_->open(file_, kVideoWidth, kVideoHeight, use_hardware_, &error);
            return;
        }
        if (decoder_->failed()) {
            lv_label_set_text(status_, "Can't play this file");
            lv_obj_remove_flag(status_, LV_OBJ_FLAG_HIDDEN);
            lv_timer_pause(frame_timer_);
            return;
        }
        // Loop: keep the last frame on screen while ffmpeg restarts.
        std::string error;
        decoder_->open(file_, kVideoWidth, kVideoHeight, use_hardware_, &error);
    }
}

void PlayerScreen::show_overlay() {
    update_overlay_text();
    lv_obj_remove_flag(top_bar_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(bottom_bar_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(top_bar_);
    lv_obj_move_foreground(bottom_bar_);
    if (!paused_) {
        lv_timer_set_repeat_count(hide_timer_, 1);
        lv_timer_reset(hide_timer_);
        lv_timer_resume(hide_timer_);
    }
}

void PlayerScreen::update_overlay_text() {
    const auto& exports = view_model().exports();
    std::string top = file_.filename().string();
    if (exports.size() > 1) {
        top += "   " + std::to_string(view_model().player_index() + 1) + " / " + std::to_string(exports.size());
    }
    if (paused_) {
        top = LV_SYMBOL_PAUSE "  " + top;
    }
    lv_label_set_text(file_label_, top.c_str());
    std::string hints = paused_ ? "ENTER play" : "ENTER pause";
    if (exports.size() > 1) {
        hints += "   " LV_SYMBOL_LEFT LV_SYMBOL_RIGHT " other export";
    }
    hints += "   ESC back";
    lv_label_set_text(hint_label_, hints.c_str());
}

void PlayerScreen::handle_key(uint32_t key, bool long_pressed) {
    if (long_pressed) {
        return;
    }
    switch (view::keys::classify(key)) {
        case view::keys::Action::Enter:
            paused_ = !paused_;
            if (!paused_) {
                lv_timer_resume(frame_timer_);
            }
            break;
        case view::keys::Action::Left:
            view_model().player_step(-1);
            break;
        case view::keys::Action::Right:
            view_model().player_step(1);
            break;
        default:
            break;
    }
    show_overlay();  // any key brings the controls back
}

void PlayerScreen::frame_timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<PlayerScreen*>(lv_timer_get_user_data(timer));
    if (self) {
        self->tick();
    }
}

void PlayerScreen::hide_timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<PlayerScreen*>(lv_timer_get_user_data(timer));
    if (self && !self->paused_) {
        lv_obj_add_flag(self->top_bar_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(self->bottom_bar_, LV_OBJ_FLAG_HIDDEN);
    }
}

}  // namespace screen
