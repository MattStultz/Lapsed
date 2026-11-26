#pragma once

#include "base_screen.h"

namespace screen {

// Choose the capture interval: a number (1-999) and a unit (seconds, minutes,
// hours, days). Up/Down changes the focused field (hold to repeat), Left/Right
// moves between them, 4 starts the time lapse.
class IntervalScreen final : public BaseScreen {
public:
    IntervalScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~IntervalScreen() override;

    void handle_key(uint32_t key, bool long_pressed) override;
    void handle_release(uint32_t key) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    static void repeat_timer_cb(lv_timer_t* timer);
    void begin_repeat(uint32_t key, int direction);
    void end_repeat();

    lv_obj_t* caption_{nullptr};
    lv_obj_t* hint_{nullptr};
    lv_obj_t* value_box_{nullptr};
    lv_obj_t* value_label_{nullptr};
    lv_obj_t* value_arrows_{nullptr};
    lv_obj_t* unit_box_{nullptr};
    lv_obj_t* unit_label_{nullptr};
    lv_obj_t* unit_arrows_{nullptr};
    lv_obj_t* estimate_{nullptr};

    lv_timer_t* repeat_timer_{nullptr};
    uint32_t repeat_key_{0};
    int repeat_direction_{0};
    int repeat_count_{0};
};

}  // namespace screen
