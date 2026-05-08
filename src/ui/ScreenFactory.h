#pragma once

#include <lvgl.h>

#include <functional>
#include <memory>
#include <vector>

#include "ui/core/HsvColor.h"
#include "ui/core/TouchCalibrationData.h"
#include "ui/core/UiTheme.h"
#include "ui/UiStateStore.h"
#include "ui/screens/ColorPickerScreen.h"
#include "ui/screens/ControllerSelectionScreen.h"
#include "ui/screens/MainScreen.h"
#include "ui/screens/NetworkInfoScreen.h"
#include "ui/screens/PresetsScreen.h"
#include "ui/screens/ThemePreviewScreen.h"
#include "ui/screens/ThemeSelectorScreen.h"
#include "ui/screens/WifiConfigScreen.h"
#include "ui/screens/TouchCalibrationScreen.h"
#include "ui/screens/SettingsScreen.h"
#include "ui/screens/MenuTestScreen.h"

namespace lightinator::ui {

/**
 * ScreenFactory — screen construction and callback injection only.
 *
 * Each create* method allocates a screen, wires all callbacks, and
 * returns the fully-ready unique_ptr. Mounting is left to the caller
 * (AppNavigator) so factory and mount-point remain decoupled.
 */
class ScreenFactory {
public:
    ScreenFactory(UiStateStore& state, core::HsvColor& currentColor, const core::UiTheme& theme,
                  std::function<bool(const core::UiTheme&)> onSaveTheme,
                  std::function<std::vector<core::UiTheme>()> onThemeList,
                  std::function<void(const core::UiTheme&)> onApplyTheme,
                  std::function<void(int&, int&, bool&)> onLoadSettings,
                  std::function<bool(int, int, bool)> onSaveSettings,
                  std::function<void(int)> onPreviewBrightness,
                  std::function<bool(const core::TouchCalibrationCapture&)> onSaveTouchCalibration);

    void setTheme(const core::UiTheme& theme);

    std::unique_ptr<screens::MainScreen> createMainScreen(
        std::function<void()> onOpenColorPicker,
        std::function<void()> onOpenNetworkInfo,
        std::function<void()> onOpenControllerSelection,
        std::function<void()> onOpenPresets,
        std::function<void()> onOpenThemePreview);

    std::unique_ptr<screens::ColorPickerScreen> createColorPickerScreen(
        std::function<void()> onClose);

    std::unique_ptr<screens::NetworkInfoScreen> createNetworkInfoScreen(
        std::function<void()> onClose);

    std::unique_ptr<screens::ControllerSelectionScreen> createControllerSelectionScreen(
        std::function<void()> onClose,
        std::function<void(const String&)> onSelectController);

    std::unique_ptr<screens::PresetsScreen> createPresetsScreen(
        std::function<void()> onClose,
        std::function<void(const String&)> onPresetSelected);

    std::unique_ptr<screens::WifiConfigScreen> createWifiConfigScreen();

    std::unique_ptr<screens::ThemePreviewScreen> createThemePreviewScreen(
        std::function<void()> onClose);

    std::unique_ptr<screens::TouchCalibrationScreen> createTouchCalibrationScreen(
        std::function<void()> onClose);

    std::unique_ptr<screens::SettingsScreen> createSettingsScreen(
        std::function<void()> onClose,
        std::function<void()> onOpenTouchCalibration);

    std::unique_ptr<screens::ThemeSelectorScreen> createThemeSelectorScreen(
        std::function<void()> onClose,
        std::function<void(const core::UiTheme&, const String&)> onEdit);

    std::unique_ptr<screens::ThemePreviewScreen> createThemeEditorScreen(
        const core::UiTheme& themeToEdit,
        const String& suggestedName,
        std::function<void()> onClose);

    std::unique_ptr<screens::MenuTestScreen> createMenuTestScreen(
        std::function<void()> onClose);

private:
    UiStateStore&      state_;
    core::HsvColor&    currentColor_;
    core::UiTheme      theme_;
    std::function<bool(const core::UiTheme&)> onSaveTheme_;
    std::function<std::vector<core::UiTheme>()> onThemeList_;
    std::function<void(const core::UiTheme&)> onApplyTheme_;
    std::function<void(int&, int&, bool&)> onLoadSettings_;
    std::function<bool(int, int, bool)> onSaveSettings_;
    std::function<void(int)> onPreviewBrightness_;
    std::function<bool(const core::TouchCalibrationCapture&)> onSaveTouchCalibration_;
};

} // namespace lightinator::ui
