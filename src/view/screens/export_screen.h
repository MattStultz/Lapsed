#pragma once

#include "base_screen.h"

namespace screen {

// Export: Up/Down picks the playback frame rate; 4 exports a GIF, 8 an MP4.
class ExportScreen final : public BaseScreen {
public:
    ExportScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void handle_key(uint32_t key, bool long_pressed) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    lv_obj_t* caption_{nullptr};
    lv_obj_t* fps_box_{nullptr};
    lv_obj_t* fps_label_{nullptr};
    lv_obj_t* fps_arrows_{nullptr};
    lv_obj_t* duration_{nullptr};
    lv_obj_t* formats_{nullptr};
};

}  // namespace screen
