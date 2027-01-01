#pragma once

#include <memory>
#include <vector>

#include <lvgl.h>

#include "ui/UiStateStore.h"
#include "ui/core/Screen.h"
#include "ui/core/UiTheme.h"
#include "ui/screens/DecoratedScreen.h"
#include "lvgl_runtime_adapter/lvgl_object.hpp"

namespace lightinator::ui::screens {

class PresetsScreen : public core::Screen {
public:
    explicit PresetsScreen(const core::UiTheme& theme);
    ~PresetsScreen();

    void mount(lv_obj_t* parent) override;

    void setOnCloseRequested(std::function<void()> callback);
    void setOnPresetSelected(std::function<void(const String&)> callback);
    void setSelectedControllerName(const String& controllerName);
    void setPresets(const std::vector<UiStateStore::PresetViewModel>& presets);
    void setSyncState(bool inProgress, const String& errorMessage);

private:
    struct PresetBinding {
        lightinator::ui::lvgl_runtime::LvglObject tile;
        String id;
        void* renderedBuffer = nullptr;
        bool rendered = false;
        
        PresetBinding(lv_obj_t* parent)
            : tile(parent, lightinator::ui::lvgl_runtime::LvObjectType::CANVAS) {}
    };

    static void onPresetTileEvent(lv_event_t* event);
    static void onGridScrollEvent(lv_event_t* event);
    void renderTile(size_t index);
    void renderVisibleTiles();
    void clearRenderedTiles();
    void refreshActivePresetBorder();
    void refresh();

    core::UiTheme theme_;
    String controllerName_;
    std::vector<UiStateStore::PresetViewModel> presets_;
    bool syncInProgress_ = false;
    String errorMessage_;
    std::function<void()> onCloseRequested_;
    std::function<void(const String&)> onPresetSelected_;

    std::unique_ptr<DecoratedScreen> decorated_;
    lv_obj_t* body_ = nullptr;
    lv_obj_t* contextLabel_ = nullptr;
    lv_obj_t* statusLabel_ = nullptr;
    lv_obj_t* grid_ = nullptr;
    lv_coord_t tileWidth_ = 0;
    lv_coord_t tileHeight_ = 96;
    String selectedPresetId_;
    std::vector<PresetBinding> presetBindings_;
};

} // namespace lightinator::ui::screens