#pragma once

#include "base_widget.h"

namespace app {
class AssetManager;
}

namespace viewmodel {
class BaseViewModel;
}

namespace view::widgets {

// "A time lapse is still running" prompt shown when leaving the app:
//   4 = keep capturing in the background and exit
//   8 = stop capturing and exit
//   ESC = cancel
class ExitDialog : public BaseWidgets {
public:
    ExitDialog(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;
    void show();
    void hide();
    bool visible() const;

private:
    void apply_theme();

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* panel_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* body_{nullptr};
    lv_obj_t* keep_{nullptr};
    lv_obj_t* stop_{nullptr};
    lv_obj_t* cancel_{nullptr};
};

}  // namespace view::widgets
