#pragma once

#include "base_screen.h"
#include "video_decoder.h"

#include <filesystem>
#include <memory>

namespace screen {

// Full-screen playback of a project's exported GIF/MP4 files, looping.
// Enter/Space pauses, Left/Right switches between exports, ESC goes back.
class PlayerScreen final : public BaseScreen {
public:
    PlayerScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~PlayerScreen() override;

    void handle_key(uint32_t key, bool long_pressed) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    void start_file();
    void show_overlay();
    void update_overlay_text();
    void tick();
    static void frame_timer_cb(lv_timer_t* timer);
    static void hide_timer_cb(lv_timer_t* timer);

    lv_obj_t* stage_{nullptr};
    lv_obj_t* video_{nullptr};
    lv_obj_t* status_{nullptr};
    lv_obj_t* top_bar_{nullptr};
    lv_obj_t* file_label_{nullptr};
    lv_obj_t* bottom_bar_{nullptr};
    lv_obj_t* hint_label_{nullptr};

    lv_timer_t* frame_timer_{nullptr};
    lv_timer_t* hide_timer_{nullptr};
    lv_image_dsc_t frame_dsc_{};
    std::vector<uint8_t> shown_;
    std::unique_ptr<platform::video::Decoder> decoder_;
    std::filesystem::path file_;
    bool paused_{false};
    bool use_hardware_{true};
    int fps_{10};
};

}  // namespace screen
