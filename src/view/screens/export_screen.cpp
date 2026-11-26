#include "export_screen.h"

#include "capture_service.h"
#include "export_service.h"
#include "keys.h"
#include "ui_kit.h"

#include <cstdio>
#include <string>

namespace screen {

ExportScreen::ExportScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void ExportScreen::build_content(lv_obj_t* content) {
    caption_ = view::ui::label(content, view::ui::font(assets(), 14, true), "Playback speed");
    lv_obj_set_pos(caption_, 16, 6);

    fps_box_ = view::ui::box(content, 132, 50);
    lv_obj_set_pos(fps_box_, 16, 30);
    fps_label_ = view::ui::label(fps_box_, view::ui::font(assets(), 22, true));
    lv_obj_align(fps_label_, LV_ALIGN_CENTER, -8, 0);
    fps_arrows_ = view::ui::label(fps_box_, &lv_font_montserrat_10, LV_SYMBOL_UP "\n\n" LV_SYMBOL_DOWN);
    lv_obj_set_style_text_line_space(fps_arrows_, -2, 0);
    lv_obj_align(fps_arrows_, LV_ALIGN_RIGHT_MID, -6, 0);

    duration_ = view::ui::label(content, view::ui::font(assets(), 12));
    lv_obj_set_pos(duration_, 162, 34);
    lv_obj_set_width(duration_, 146);
    lv_label_set_long_mode(duration_, LV_LABEL_LONG_WRAP);

    formats_ = view::ui::label(content, view::ui::font(assets(), 10));
    lv_obj_set_pos(formats_, 16, 92);
    lv_obj_set_width(formats_, 292);
    char formats[128] = {};
    std::snprintf(formats, sizeof(formats), "GIF: %d px wide, loops      MP4: %dx%d H.264",
                  platform::exporter::kGifWidth, platform::capture::kFrameWidth,
                  platform::capture::kFrameHeight);
    lv_label_set_text(formats_, formats);

    soft_keys().set_key(0, LV_SYMBOL_IMAGE, "GIF", view::widgets::SoftKeyTone::Primary);
    soft_keys().set_key(4, LV_SYMBOL_VIDEO, "MP4", view::widgets::SoftKeyTone::Primary);
}

void ExportScreen::refresh() {
    const auto colors = view::palette(view_model().is_dark_mode());
    const int fps = view_model().export_fps();
    const int frames = view_model().project_state().frames;

    lv_label_set_text(fps_label_, (std::to_string(fps) + " fps").c_str());
    const double seconds = static_cast<double>(frames) / fps;
    char text[96] = {};
    std::snprintf(text, sizeof(text), "%d photos\nplay for %.1f s", frames, seconds);
    lv_label_set_text(duration_, text);

    view::ui::set_selected(fps_box_, true, colors);
    lv_obj_set_style_text_color(fps_label_, colors.text, 0);
    lv_obj_set_style_text_color(fps_arrows_, colors.primary, 0);
    lv_obj_set_style_text_color(caption_, colors.text, 0);
    lv_obj_set_style_text_color(duration_, colors.text, 0);
    lv_obj_set_style_text_color(formats_, colors.text_disabled, 0);
}

void ExportScreen::handle_key(uint32_t key, bool long_pressed) {
    if (long_pressed) {
        return;
    }
    switch (view::keys::classify(key)) {
        case view::keys::Action::Up:
            view_model().export_fps_step(1);
            break;
        case view::keys::Action::Down:
            view_model().export_fps_step(-1);
            break;
        case view::keys::Action::Soft1:
            view_model().start_export(model::ExportFormat::Gif);
            break;
        case view::keys::Action::Soft5:
            view_model().start_export(model::ExportFormat::Mp4);
            break;
        default:
            break;
    }
}

}  // namespace screen
