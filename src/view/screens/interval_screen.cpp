#include "interval_screen.h"

#include "keys.h"
#include "lapse_project.h"
#include "ui_kit.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace screen {
namespace {

constexpr uint32_t kRepeatDelayMs = 400;
constexpr uint32_t kRepeatPeriodMs = 70;
constexpr int kFastRepeatAfter = 12;  // then step by 10
// A 1920x1080 JPEG at quality 90 is roughly this big.
constexpr double kMegabytesPerFrame = 0.45;

std::string estimate_text(const model::Interval& interval) {
    const double seconds = static_cast<double>(interval.seconds());
    const char* period = "hour";
    double period_seconds = 3600.0;
    if (seconds >= 3600.0) {
        period = "day";
        period_seconds = 86400.0;
    }
    if (seconds >= 86400.0) {
        period = "week";
        period_seconds = 7 * 86400.0;
    }
    const double photos = period_seconds / seconds;
    const double megabytes = photos * kMegabytesPerFrame;
    char buffer[96] = {};
    if (megabytes >= 1024.0) {
        std::snprintf(buffer, sizeof(buffer), "~%.0f photos / %s  -  ~%.1f GB / %s", photos, period,
                      megabytes / 1024.0, period);
    } else if (photos >= 10.0) {
        std::snprintf(buffer, sizeof(buffer), "~%.0f photos / %s  -  ~%.0f MB / %s", photos, period,
                      megabytes, period);
    } else {
        std::snprintf(buffer, sizeof(buffer), "~%.1f photos / %s  -  ~%.1f MB / %s", photos, period,
                      megabytes, period);
    }
    return buffer;
}

}  // namespace

IntervalScreen::IntervalScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

IntervalScreen::~IntervalScreen() {
    if (repeat_timer_) {
        lv_timer_delete(repeat_timer_);
        repeat_timer_ = nullptr;
    }
}

void IntervalScreen::build_content(lv_obj_t* content) {
    caption_ = view::ui::label(content, view::ui::font(assets(), 14, true), "Take a photo every");
    lv_obj_set_pos(caption_, 16, 6);

    hint_ = view::ui::label(content, view::ui::font(assets(), 10),
                            LV_SYMBOL_UP LV_SYMBOL_DOWN " change   " LV_SYMBOL_LEFT LV_SYMBOL_RIGHT " move");
    lv_obj_align(hint_, LV_ALIGN_TOP_RIGHT, -16, 9);

    value_box_ = view::ui::box(content, 104, 54);
    lv_obj_set_pos(value_box_, 16, 30);
    value_label_ = view::ui::label(value_box_, view::ui::font(assets(), 28, true));
    lv_obj_align(value_label_, LV_ALIGN_CENTER, -8, 0);
    value_arrows_ = view::ui::label(value_box_, &lv_font_montserrat_10, LV_SYMBOL_UP "\n\n" LV_SYMBOL_DOWN);
    lv_obj_set_style_text_line_space(value_arrows_, -2, 0);
    lv_obj_align(value_arrows_, LV_ALIGN_RIGHT_MID, -6, 0);

    unit_box_ = view::ui::box(content, 172, 54);
    lv_obj_set_pos(unit_box_, 132, 30);
    unit_label_ = view::ui::label(unit_box_, view::ui::font(assets(), 22, true));
    lv_obj_align(unit_label_, LV_ALIGN_CENTER, -8, 0);
    unit_arrows_ = view::ui::label(unit_box_, &lv_font_montserrat_10, LV_SYMBOL_UP "\n\n" LV_SYMBOL_DOWN);
    lv_obj_set_style_text_line_space(unit_arrows_, -2, 0);
    lv_obj_align(unit_arrows_, LV_ALIGN_RIGHT_MID, -6, 0);

    estimate_ = view::ui::label(content, view::ui::font(assets(), 12));
    lv_obj_set_width(estimate_, LV_PCT(100));
    lv_obj_set_style_text_align(estimate_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(estimate_, 0, 94);

    soft_keys().set_key(0, LV_SYMBOL_PLAY, "Start", view::widgets::SoftKeyTone::Primary);

    repeat_timer_ = lv_timer_create(repeat_timer_cb, kRepeatDelayMs, this);
    lv_timer_pause(repeat_timer_);
}

void IntervalScreen::refresh() {
    const auto colors = view::palette(view_model().is_dark_mode());
    const auto& interval = view_model().draft_interval();
    const int focus = view_model().interval_focus();

    lv_label_set_text(value_label_, std::to_string(interval.value).c_str());
    lv_label_set_text(unit_label_, model::unit_label(interval.unit, interval.value != 1));
    lv_label_set_text(estimate_, estimate_text(interval).c_str());

    view::ui::set_selected(value_box_, focus == 0, colors);
    view::ui::set_selected(unit_box_, focus == 1, colors);
    lv_obj_set_style_text_color(value_label_, colors.text, 0);
    lv_obj_set_style_text_color(unit_label_, colors.text, 0);
    lv_obj_set_style_text_color(value_arrows_, colors.primary, 0);
    lv_obj_set_style_text_color(unit_arrows_, colors.primary, 0);
    lv_obj_set_style_opa(value_arrows_, focus == 0 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_opa(unit_arrows_, focus == 1 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(caption_, colors.text, 0);
    lv_obj_set_style_text_color(hint_, colors.text_disabled, 0);
    lv_obj_set_style_text_color(estimate_, colors.text_disabled, 0);
}

void IntervalScreen::handle_key(uint32_t key, bool long_pressed) {
    if (long_pressed) {
        return;
    }
    switch (view::keys::classify(key)) {
        case view::keys::Action::Up:
            view_model().interval_step(1);
            begin_repeat(key, 1);
            break;
        case view::keys::Action::Down:
            view_model().interval_step(-1);
            begin_repeat(key, -1);
            break;
        case view::keys::Action::Left:
            end_repeat();
            view_model().interval_focus_move(-1);
            break;
        case view::keys::Action::Right:
            end_repeat();
            view_model().interval_focus_move(1);
            break;
        case view::keys::Action::Enter:
        case view::keys::Action::Soft1:
            end_repeat();
            view_model().start_new_lapse();
            break;
        default:
            break;
    }
}

void IntervalScreen::handle_release(uint32_t key) {
    if (key == repeat_key_) {
        end_repeat();
    }
}

void IntervalScreen::begin_repeat(uint32_t key, int direction) {
    // Units only have four values; repeating them is more confusing than useful.
    if (view_model().interval_focus() != 0 || !repeat_timer_) {
        return;
    }
    repeat_key_ = key;
    repeat_direction_ = direction;
    repeat_count_ = 0;
    lv_timer_set_period(repeat_timer_, kRepeatDelayMs);
    lv_timer_reset(repeat_timer_);
    lv_timer_resume(repeat_timer_);
}

void IntervalScreen::end_repeat() {
    repeat_key_ = 0;
    repeat_direction_ = 0;
    if (repeat_timer_) {
        lv_timer_pause(repeat_timer_);
    }
}

void IntervalScreen::repeat_timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<IntervalScreen*>(lv_timer_get_user_data(timer));
    if (!self || self->repeat_direction_ == 0) {
        return;
    }
    lv_timer_set_period(timer, kRepeatPeriodMs);
    ++self->repeat_count_;
    const int step = self->repeat_count_ > kFastRepeatAfter ? 10 : 1;
    self->view_model().interval_step(self->repeat_direction_ * step);
}

}  // namespace screen
