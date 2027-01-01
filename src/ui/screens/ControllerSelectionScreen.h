#pragma once

#include <memory>
#include <vector>

#include <lvgl.h>

#include "ui/core/Screen.h"
#include "ui/core/UiTheme.h"
#include "ui/screens/DecoratedScreen.h"

namespace lightinator::ui::screens {

class ControllerSelectionScreen : public core::Screen {
public:
    struct ControllerRow {
        String id;
        String name;
        String ip;
        bool online = false;
        bool selected = false;
    };

    explicit ControllerSelectionScreen(const core::UiTheme& theme);

    void mount(lv_obj_t* parent) override;

    void setOnCloseRequested(std::function<void()> callback);
    void setOnControllerSelected(std::function<void(const String&)> callback);
    void setControllers(const std::vector<ControllerRow>& controllers);
    void setSyncState(bool inProgress, const String& errorMessage);

private:
    struct ControllerBinding {
        lv_obj_t* button = nullptr;
        String id;
    };

    static void onControllerButtonEvent(lv_event_t* event);

    void refresh();

    core::UiTheme theme_;
    std::vector<ControllerRow> controllers_;
    std::vector<ControllerBinding> bindings_;
    bool syncInProgress_ = false;
    String errorMessage_;
    std::function<void()> onCloseRequested_;
    std::function<void(const String&)> onControllerSelected_;

    std::unique_ptr<DecoratedScreen> decorated_;
    lv_obj_t* body_ = nullptr;
    lv_obj_t* statusLabel_ = nullptr;
    lv_obj_t* list_ = nullptr;
};

} // namespace lightinator::ui::screens