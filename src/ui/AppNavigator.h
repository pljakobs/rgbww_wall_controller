#pragma once

#include <lvgl.h>

#include <functional>
#include <memory>
#include <vector>

#include "ui/core/HsvColor.h"
#include "ui/core/TouchCalibrationData.h"
#include "ui/core/UiTheme.h"
#include "ui/UiStateStore.h"
#include "ui/ScreenFactory.h"
#include "ui/screens/MainScreen.h"
#include "ui/screens/ColorPickerScreen.h"
#include "ui/screens/ControllerSelectionScreen.h"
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
 * AppNavigator — screen transition logic only.
 *
 * Owns all screen instance pointers. Drives showX / clearRoot.
 * Delegates screen construction to ScreenFactory.
 * Exposes raw accessors for visible-screen gating.
 */
class AppNavigator {
public:
    AppNavigator(lv_obj_t* root, UiStateStore& state, core::HsvColor& currentColor,
                 const core::UiTheme& theme,
                 std::function<void(const String&)> onSelectController,
                 std::function<void(const String&)> onApplyPreset,
                 std::function<bool(const core::UiTheme&)> onSaveTheme,
                 std::function<std::vector<core::UiTheme>()> onThemeList,
                 std::function<void(const core::UiTheme&)> onApplyTheme,
                 std::function<void(int&, int&, bool&)> onLoadSettings,
                 std::function<bool(int, int, bool)> onSaveSettings,
                 std::function<void(int)> onPreviewBrightness,
                 std::function<bool(const core::TouchCalibrationCapture&)> onSaveTouchCalibration);

    void showMainScreen();
    void showColorPickerScreen();
    void showNetworkInfoScreen();
    void showControllerSelectionScreen();
    void showPresetsScreen();
    void showWifiConfigScreen();
    void closeWifiConfigScreen();
    void showThemePreviewScreen();
    void showTouchCalibrationScreen();
    void showSettingsScreen();
    void showThemeSelectorScreen();
    void showThemeEditorScreen(const core::UiTheme& themeToEdit, const String& suggestedName);
    void showMenuTestScreen();
    void setTheme(const core::UiTheme& theme);

    screens::WifiConfigScreen*   wifiConfigScreen();
    screens::MainScreen*         mainScreen();
    screens::NetworkInfoScreen*  networkInfoScreen();

    /// Push current store state to whichever screen is active (called after navigation).
    void pushStateToActiveScreen();

    /// Register a callback that fires with the active NetworkInfoScreen pointer when
    /// the screen is shown, or nullptr when it is hidden (navigated away).
    void setOnNetworkInfoScreenChanged(
        std::function<void(screens::NetworkInfoScreen*)> cb);
    void setOnControllerSelectionScreenChanged(
        std::function<void(screens::ControllerSelectionScreen*)> cb);
    void setOnPresetsScreenChanged(
        std::function<void(screens::PresetsScreen*)> cb);

private:
    enum class ActiveScreen {
        None,
        Main,
        ColorPicker,
        NetworkInfo,
        ControllerSelection,
        Presets,
        WifiConfig,
        ThemePreview,
        ThemeSelector,
        ThemeEditor,
        Settings,
        TouchCalibration,
        MenuTest,
    };

    void clearRoot();
    void resetScreenInstances();
    void remountActiveScreen();

    lv_obj_t*        root_;
    ScreenFactory    factory_;

    std::unique_ptr<screens::MainScreen>           mainScreen_;
    std::unique_ptr<screens::ColorPickerScreen>    colorPickerScreen_;
    std::unique_ptr<screens::WifiConfigScreen>     wifiConfigScreen_;
    std::unique_ptr<screens::NetworkInfoScreen>    networkInfoScreen_;
    std::unique_ptr<screens::ControllerSelectionScreen> controllerSelectionScreen_;
    std::unique_ptr<screens::PresetsScreen> presetsScreen_;
    std::unique_ptr<screens::ThemePreviewScreen>   themePreviewScreen_;
    std::unique_ptr<screens::TouchCalibrationScreen> touchCalibrationScreen_;
    std::unique_ptr<screens::SettingsScreen>         settingsScreen_;
    std::unique_ptr<screens::ThemeSelectorScreen>    themeSelectorScreen_;
    /// themePreviewScreen_ is reused as the editor in the new two-screen flow.
    std::unique_ptr<screens::MenuTestScreen>         menuTestScreen_;

    std::function<void(screens::NetworkInfoScreen*)> onNetworkInfoScreenChanged_;
    std::function<void(screens::ControllerSelectionScreen*)> onControllerSelectionScreenChanged_;
    std::function<void(screens::PresetsScreen*)> onPresetsScreenChanged_;
    std::function<void(const String&)> onSelectController_;
    std::function<void(const String&)> onApplyPreset_;
    ActiveScreen activeScreen_ = ActiveScreen::None;
};

} // namespace lightinator::ui
