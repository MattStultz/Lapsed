#pragma once

#include "base_screen.h"

#include <filesystem>
#include <string>
#include <vector>

namespace screen {

// One project: shows the most recent photo plus live status, with soft keys
// 4 = Start, 5 = Export (when stopped and there are photos), 6 = New time
// lapse (when stopped), 8 = Stop. Each start shows a 10 s countdown first.
class ProjectScreen final : public BaseScreen {
public:
    ProjectScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~ProjectScreen() override;

    void handle_key(uint32_t key, bool long_pressed) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    void update_photo();
    void update_soft_keys();
    void update_countdown();
    void update_preview(bool counting_down);
    static void countdown_timer_cb(lv_timer_t* timer);

    lv_obj_t* photo_frame_{nullptr};
    lv_obj_t* photo_{nullptr};
    lv_obj_t* placeholder_{nullptr};
    lv_obj_t* rec_badge_{nullptr};
    lv_obj_t* status_{nullptr};
    lv_obj_t* frames_{nullptr};
    lv_obj_t* interval_{nullptr};
    lv_obj_t* timing_{nullptr};
    lv_obj_t* storage_{nullptr};
    lv_obj_t* message_{nullptr};
    lv_obj_t* progress_{nullptr};
    lv_obj_t* countdown_{nullptr};
    lv_obj_t* countdown_number_{nullptr};
    lv_obj_t* countdown_caption_{nullptr};
    lv_timer_t* countdown_timer_{nullptr};
    lv_obj_t* preview_{nullptr};
    lv_image_dsc_t preview_dsc_{};
    std::vector<uint8_t> preview_pixels_;
    std::filesystem::file_time_type preview_stamp_{};
    bool preview_shown_{false};

    lv_image_dsc_t photo_dsc_{};
    std::vector<uint8_t> photo_pixels_;
    std::string shown_frame_;
    bool blink_{false};
};

}  // namespace screen
