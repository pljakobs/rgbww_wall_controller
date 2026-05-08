#pragma once

#include <cstdint>
#include <functional>
#include <memory>

#include <lvgl.h>

#include "ui/core/Screen.h"
#include "ui/core/UiTheme.h"
#include "ui/screens/DecoratedScreen.h"

namespace lightinator::ui::screens {

class SettingsScreen : public core::Screen {
public:
    explicit SettingsScreen(const core::UiTheme& theme);

    void mount(lv_obj_t* parent) override;
    void setOnCloseRequested(std::function<void()> callback);
    void setOnSaveRequested(std::function<bool(int brightness, int timeout, bool rsyslogEnabled)> callback);
    void setOnBrightnessPreviewRequested(std::function<void(int brightness)> callback);
    void setOnOpenTouchCalibrationRequested(std::function<void()> callback);
    void setInitialValues(int brightness, int timeout, bool rsyslogEnabled);

private:
    static void onOkButtonEvent(lv_event_t* event);
    static void onCancelButtonEvent(lv_event_t* event);
    static void onSliderEvent(lv_event_t* event);
    static void onOpenCalibrationEvent(lv_event_t* event);
    static void onRsyslogSwitchEvent(lv_event_t* event);

    void emitBrightnessPreview(bool force);
    bool saveSettings(bool closeOnSuccess);
    void refreshValueLabels();
    static int timeoutSliderValueForSeconds(int timeout);
    static int timeoutSecondsForSliderValue(int sliderValue);

    core::UiTheme theme_;
    std::function<void()> onCloseRequested_;

    std::function<bool(int brightness, int timeout, bool rsyslogEnabled)> onSaveRequested_;
    std::function<void(int brightness)> onBrightnessPreviewRequested_;
    std::function<void()> onOpenTouchCalibrationRequested_;

    int brightness_ = 80;
    int timeout_ = 30;
    bool rsyslogEnabled_ = false;
    int initialBrightness_ = 80;
    int initialTimeout_ = 30;
    bool initialRsyslogEnabled_ = false;
    uint32_t lastBrightnessPreviewTick_ = 0;
    int lastPreviewBrightness_ = -1;

    lv_obj_t* brightnessSlider_ = nullptr;
    lv_obj_t* timeoutSlider_ = nullptr;
    lv_obj_t* rsyslogSwitch_ = nullptr;
    lv_obj_t* brightnessValueLabel_ = nullptr;
    lv_obj_t* timeoutValueLabel_ = nullptr;
    lv_obj_t* statusLabel_ = nullptr;
    lv_obj_t* footer_ = nullptr;

    std::unique_ptr<DecoratedScreen> decorated_;
};

} // namespace lightinator::ui::screens
