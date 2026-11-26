#pragma once

#include "base_screen.h"

#include <array>

namespace screen {

// First screen: start a new time lapse or open an existing project.
class HomeScreen final : public BaseScreen {
public:
    HomeScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void handle_key(uint32_t key, bool long_pressed) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    struct Row {
        lv_obj_t* box{nullptr};
        lv_obj_t* icon{nullptr};
        lv_obj_t* title{nullptr};
        lv_obj_t* subtitle{nullptr};
    };
    std::array<Row, 2> rows_{};
};

}  // namespace screen
