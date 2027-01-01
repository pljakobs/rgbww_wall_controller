#include "ui/AppNavigator.h"
#include <SmingCore.h>

namespace {

inline uint32_t perfNowMs()
{
    return millis();
}

inline void logNavPerf(const char* label, uint32_t startedAtMs)
{
    debug_i("[ui-perf] %s took %lu ms", label, static_cast<unsigned long>(millis() - startedAtMs));
}

} // namespace

namespace lightinator::ui {

AppNavigator::AppNavigator(lv_obj_t* root, UiStateStore& state, core::HsvColor& currentColor,
                           const core::UiTheme& theme,
                           std::function<void(const String&)> onSelectController,
                           std::function<void(const String&)> onApplyPreset,
                           std::function<bool(const core::UiTheme&)> onSaveTheme,
                           std::function<std::vector<core::UiTheme>()> onThemeList,
                           std::function<void(const core::UiTheme&)> onApplyTheme,
                           std::function<void(int&, int&, bool&)> onLoadSettings,
                           std::function<bool(int, int, bool)> onSaveSettings,
                           std::function<void(int)> onPreviewBrightness,
                           std::function<bool(const core::TouchCalibrationCapture&)> onSaveTouchCalibration)
        : root_(root),
          factory_(state, currentColor, theme,
                   std::move(onSaveTheme), std::move(onThemeList), std::move(onApplyTheme),
                   std::move(onLoadSettings), std::move(onSaveSettings), std::move(onPreviewBrightness),
                   std::move(onSaveTouchCalibration)),
          onSelectController_(std::move(onSelectController)),
          onApplyPreset_(std::move(onApplyPreset))
{
}

void AppNavigator::clearRoot()
{
    if (root_ == nullptr) {
        return;
    }
    // Notify unbind before destroying the screen.
    if (networkInfoScreen_ && onNetworkInfoScreenChanged_) {
        onNetworkInfoScreenChanged_(nullptr);
    }
    if (controllerSelectionScreen_ && onControllerSelectionScreenChanged_) {
        onControllerSelectionScreenChanged_(nullptr);
    }
    if (presetsScreen_ && onPresetsScreenChanged_) {
        onPresetsScreenChanged_(nullptr);
    }
    lv_obj_clean(root_);
}

void AppNavigator::pushStateToActiveScreen()
{
    // No-op: ScreenFactory seeds initial state; live updates come via AppUi setters.
}

void AppNavigator::resetScreenInstances()
{
    mainScreen_.reset();
    colorPickerScreen_.reset();
    wifiConfigScreen_.reset();
    networkInfoScreen_.reset();
    controllerSelectionScreen_.reset();
    presetsScreen_.reset();
    themePreviewScreen_.reset();
    touchCalibrationScreen_.reset();
    settingsScreen_.reset();
    themeSelectorScreen_.reset();
    menuTestScreen_.reset();
}

void AppNavigator::showMainScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::Main;
    clearRoot();
    resetScreenInstances();
    mainScreen_ = factory_.createMainScreen(
        [this]() { showColorPickerScreen(); },
        [this]() { showNetworkInfoScreen(); },
        [this]() { showControllerSelectionScreen(); },
        [this]() { showPresetsScreen(); },
        [this]() { showThemeSelectorScreen(); });
    mainScreen_->setOnOpenSettingsRequested([this]() { showSettingsScreen(); });
    mainScreen_->setOnOpenMenuTestRequested([this]() { showMenuTestScreen(); });
    mainScreen_->mount(root_);
    logNavPerf("nav->main", t0);
}

void AppNavigator::showColorPickerScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::ColorPicker;
    clearRoot();
    resetScreenInstances();
    colorPickerScreen_ = factory_.createColorPickerScreen(
        [this]() { showMainScreen(); });
    colorPickerScreen_->mount(root_);
    logNavPerf("nav->color-picker", t0);
}

void AppNavigator::showNetworkInfoScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::NetworkInfo;
    clearRoot();
    resetScreenInstances();
    networkInfoScreen_ = factory_.createNetworkInfoScreen(
        [this]() { showMainScreen(); });
    networkInfoScreen_->mount(root_);
    if (onNetworkInfoScreenChanged_) {
        onNetworkInfoScreenChanged_(networkInfoScreen_.get());
    }
    logNavPerf("nav->network-info", t0);
}

void AppNavigator::showControllerSelectionScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::ControllerSelection;
    clearRoot();
    resetScreenInstances();
    controllerSelectionScreen_ = factory_.createControllerSelectionScreen(
        [this]() { showMainScreen(); },
        [this](const String& controllerId) {
            if (onSelectController_) {
                onSelectController_(controllerId);
            }
        });
    controllerSelectionScreen_->mount(root_);
    if (onControllerSelectionScreenChanged_) {
        onControllerSelectionScreenChanged_(controllerSelectionScreen_.get());
    }
    logNavPerf("nav->controller-selection", t0);
}

void AppNavigator::showPresetsScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::Presets;
    clearRoot();
    resetScreenInstances();
    presetsScreen_ = factory_.createPresetsScreen(
        [this]() { showMainScreen(); },
        [this](const String& presetId) {
            if (onApplyPreset_) {
                onApplyPreset_(presetId);
            }
        });
    presetsScreen_->mount(root_);
    if (onPresetsScreenChanged_) {
        onPresetsScreenChanged_(presetsScreen_.get());
    }
    logNavPerf("nav->presets", t0);
}

void AppNavigator::showWifiConfigScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::WifiConfig;
    clearRoot();
    resetScreenInstances();
    wifiConfigScreen_ = factory_.createWifiConfigScreen();
    wifiConfigScreen_->mount(root_);
    logNavPerf("nav->wifi-config", t0);
}

void AppNavigator::closeWifiConfigScreen()
{
    showMainScreen();
}

void AppNavigator::showThemePreviewScreen()
{
    showThemeSelectorScreen();
}

void AppNavigator::showThemeSelectorScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::ThemeSelector;
    clearRoot();
    resetScreenInstances();
    themeSelectorScreen_ = factory_.createThemeSelectorScreen(
        [this]() { showMainScreen(); },
        [this](const core::UiTheme& t, const String& name) {
            showThemeEditorScreen(t, name);
        });
    themeSelectorScreen_->mount(root_);
    logNavPerf("nav->theme-selector", t0);
}

void AppNavigator::showThemeEditorScreen(const core::UiTheme& themeToEdit,
                                          const String& suggestedName)
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::ThemeEditor;
    clearRoot();
    resetScreenInstances();
    themePreviewScreen_ = factory_.createThemeEditorScreen(
        themeToEdit, suggestedName,
        [this]() { showThemeSelectorScreen(); });
    themePreviewScreen_->mount(root_);
    logNavPerf("nav->theme-editor", t0);
}


void AppNavigator::showMenuTestScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::MenuTest;
    clearRoot();
    resetScreenInstances();
    menuTestScreen_ = factory_.createMenuTestScreen(
        [this]() { showMainScreen(); });
    menuTestScreen_->mount(root_);
    logNavPerf("nav->menu-test", t0);
}

void AppNavigator::showSettingsScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::Settings;
    clearRoot();
    resetScreenInstances();
    settingsScreen_ = factory_.createSettingsScreen(
        [this]() { showMainScreen(); },
        [this]() { showTouchCalibrationScreen(); });
    settingsScreen_->mount(root_);
    logNavPerf("nav->settings", t0);
}

void AppNavigator::showTouchCalibrationScreen()
{
    const uint32_t t0 = perfNowMs();
    activeScreen_ = ActiveScreen::TouchCalibration;
    clearRoot();
    resetScreenInstances();
    touchCalibrationScreen_ = factory_.createTouchCalibrationScreen(
        [this]() { showSettingsScreen(); });
    touchCalibrationScreen_->mount(root_);
    logNavPerf("nav->touch-calibration", t0);
}
screens::WifiConfigScreen* AppNavigator::wifiConfigScreen()
{
    return wifiConfigScreen_.get();
}

screens::MainScreen* AppNavigator::mainScreen()
{
    return mainScreen_.get();
}

screens::NetworkInfoScreen* AppNavigator::networkInfoScreen()
{
    return networkInfoScreen_.get();
}

void AppNavigator::setOnNetworkInfoScreenChanged(
    std::function<void(screens::NetworkInfoScreen*)> cb)
{
    onNetworkInfoScreenChanged_ = std::move(cb);
}

void AppNavigator::setOnControllerSelectionScreenChanged(
    std::function<void(screens::ControllerSelectionScreen*)> cb)
{
    onControllerSelectionScreenChanged_ = std::move(cb);
}

void AppNavigator::setOnPresetsScreenChanged(
    std::function<void(screens::PresetsScreen*)> cb)
{
    onPresetsScreenChanged_ = std::move(cb);
}

void AppNavigator::setTheme(const core::UiTheme& theme)
{
    factory_.setTheme(theme);

    // When theme changes are triggered from ThemePreviewScreen itself,
    // remounting here would destroy the current screen while its event
    // callback is still running. Apply the visual update in-place instead.
    if (activeScreen_ == ActiveScreen::ThemePreview) {
        if (themePreviewScreen_) {
            themePreviewScreen_->applyLiveTheme(theme);
        }
        return;
    }

    if (activeScreen_ == ActiveScreen::ThemeEditor) {
        if (themePreviewScreen_) {
            themePreviewScreen_->applyLiveTheme(theme);
        }
        return;
    }

    remountActiveScreen();
}

void AppNavigator::remountActiveScreen()
{
    switch (activeScreen_) {
    case ActiveScreen::Main:
        showMainScreen();
        break;
    case ActiveScreen::ColorPicker:
        showColorPickerScreen();
        break;
    case ActiveScreen::NetworkInfo:
        showNetworkInfoScreen();
        break;
    case ActiveScreen::ControllerSelection:
        showControllerSelectionScreen();
        break;
    case ActiveScreen::Presets:
        showPresetsScreen();
        break;
    case ActiveScreen::WifiConfig:
        showWifiConfigScreen();
        break;
    case ActiveScreen::ThemePreview:
        showThemeSelectorScreen();
        break;
    case ActiveScreen::ThemeSelector:
        showThemeSelectorScreen();
        break;
    case ActiveScreen::ThemeEditor:
        // Editor can't be remounted generically (needs theme + suggestedName);
        // fall back to selector.
        showThemeSelectorScreen();
        break;
    case ActiveScreen::Settings:
        showSettingsScreen();
        break;
    case ActiveScreen::TouchCalibration:
        showTouchCalibrationScreen();
        break;
    case ActiveScreen::MenuTest:
        showMenuTestScreen();
        break;
    case ActiveScreen::None:
    default:
        break;
    }
}

} // namespace lightinator::ui
