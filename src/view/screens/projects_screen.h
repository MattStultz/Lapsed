#pragma once

#include "base_screen.h"

#include <vector>

namespace screen {

// Existing projects, newest first.
class ProjectsScreen final : public BaseScreen {
public:
    ProjectsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    ~ProjectsScreen() override;

    void handle_key(uint32_t key, bool long_pressed) override;
    bool handle_back() override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    struct Row {
        lv_obj_t* box{nullptr};
        lv_obj_t* title{nullptr};
        lv_obj_t* detail{nullptr};
        lv_obj_t* badge{nullptr};
    };
    void rebuild_rows();
    void build_confirm();
    void show_confirm();
    void hide_confirm();
    bool confirm_visible() const;

    lv_obj_t* list_{nullptr};
    lv_obj_t* empty_{nullptr};
    std::vector<Row> rows_;
    int scrolled_to_{-1};

    // "Delete project?" confirmation, drawn on the top layer over everything.
    lv_obj_t* confirm_{nullptr};
    lv_obj_t* confirm_panel_{nullptr};
    lv_obj_t* confirm_title_{nullptr};
    lv_obj_t* confirm_name_{nullptr};
    lv_obj_t* confirm_detail_{nullptr};
    lv_obj_t* confirm_warning_{nullptr};
    lv_obj_t* confirm_cancel_{nullptr};
    lv_obj_t* confirm_delete_{nullptr};
};

}  // namespace screen
