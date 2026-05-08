#include <SmingCore.h>
#include <esp_log.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "builtin_themes.h"
#include "ui/AppUi.h"
#include "ui/core/UiTheme.h"
#include "ui/WifiConfigFlow.h"
#include "networking.h"
#include "WallPanelApiServer.h"
#include "ControllerSyncService.h"
#include "NetworkUiBinder.h"
#include "HardwareInitService.h"
#include "UiRuntimeService.h"
#include "DisplaySettingsService.h"
#include "SyslogService.h"
#include <Storage/SysMem.h>
#include <Storage/ProgMem.h>
#include <Storage/Debug.h>
#include <LittleFS.h>
#include <app-config.h>
#include <app-data.h>
#include <MultiOutputStream.h>

static const char* TAG = "APP";

static lightinator::ui::AppUi               s_ui;
static lightinator::HardwareInitService     s_hw;
static lightinator::UiRuntimeService        s_ui_runtime;
static std::unique_ptr<AppConfig>           s_cfg;
static std::unique_ptr<AppData>             s_data;
static std::unique_ptr<AppWIFI>             s_wifi;
static WallPanelApiServer                    s_wall_panel_api;
static std::unique_ptr<lightinator::ui::WifiConfigFlow> s_wifi_flow;
static std::unique_ptr<lightinator::ControllerSyncService> s_controller_sync;
static std::unique_ptr<lightinator::NetworkUiBinder>    s_net_ui_binder;
static MultiOutputStream                    s_log_out;
static lightinator::SyslogService           s_syslog;
bool fsMounted = false;

#ifndef SMING_RELEASE
size_t debugStreamOutputCallback(const char* buffer, unsigned int length)
{
    if (buffer == nullptr || length == 0) {
        return 0;
    }

    // Never write redirected logs from ISR context: Serial/UART path is not
    // safe here and can collide with UART ISR internals.
    if (xPortInIsrContext()) {
        return length;
    }

    // Drop ESP-IDF formatted log lines ("I (123) tag: ...") from the
    // redirected path to avoid high-volume WiFi driver chatter feeding back
    // into the Sming UART stream handling.
    if (length >= 3 && (buffer[1] == ' ' && buffer[2] == '(') &&
        (buffer[0] == 'I' || buffer[0] == 'W' || buffer[0] == 'E' ||
         buffer[0] == 'D' || buffer[0] == 'V')) {
        return length;
    }

    return s_log_out.write(reinterpret_cast<const uint8_t*>(buffer), length);
}
#endif

namespace {

using lightinator::ui::core::UiTheme;
using lightinator::ui::core::TouchCalibrationCapture;
constexpr uint16_t kDefaultSyslogPort = 5514;

String colorToHexString(lv_color_t color)
{
    const uint32_t color32 = lv_color_to32(color);
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X",
                  static_cast<unsigned>((color32 >> 16U) & 0xFFU),
                  static_cast<unsigned>((color32 >> 8U) & 0xFFU),
                  static_cast<unsigned>(color32 & 0xFFU));
    return String(buf);
}

int fontSizeFromPtr(const lv_font_t* font)
{
    if (font == &lv_font_montserrat_14) return 14;
    if (font == &lv_font_montserrat_16) return 16;
    if (font == &lv_font_montserrat_22) return 22;
    if (font == &lv_font_montserrat_24) return 24;
    if (font == &lv_font_montserrat_34) return 34;
    if (font == &lv_font_montserrat_36) return 36;
    return 16;
}

String slugFromName(const String& name)
{
    String out;
    out.reserve(name.length());
    bool prevUnderscore = false;
    for (size_t i = 0; i < name.length(); ++i) {
        const char c = name[i];
        if (std::isalnum(static_cast<unsigned char>(c))) {
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            prevUnderscore = false;
        } else if (!prevUnderscore) {
            out += '_';
            prevUnderscore = true;
        }
    }
    out.trim();
    while (out.startsWith("_")) {
        out.remove(0, 1);
    }
    while (out.endsWith("_")) {
        out.remove(out.length() - 1, 1);
    }
    if (out.length() == 0) {
        out = "custom_theme";
    }
    return out;
}

bool saveThemeSchema(UiTheme theme)
{
    if (!s_cfg || !s_data) {
        return false;
    }
    theme.name.trim();
    if (theme.name.length() == 0) {
        return false;
    }
    theme.id = slugFromName(theme.name);

    AppData::Root dataRoot(*s_data);
    if (auto update = dataRoot.update()) {
        auto& themes = update.themes;
        unsigned existingIndex = themes.getItemCount();
        for (unsigned i = 0; i < themes.getItemCount(); ++i) {
            const auto item = themes[i];
            if (item.getId() == theme.id || item.getName() == theme.name) {
                existingIndex = i;
                break;
            }
        }

        auto item = (existingIndex < themes.getItemCount()) ? themes[existingIndex] : themes.addItem();
        item.setId(theme.id);
        item.setName(theme.name);
        item.setMode(theme.mode.equalsIgnoreCase("light") ? 0 : 1);
        item.setHeaderHeight(static_cast<int32_t>(theme.headerHeight));

        item.colors.setHeaderBg(colorToHexString(theme.colors.headerBg));
        item.colors.setHeaderFg(colorToHexString(theme.colors.headerFg));
        item.colors.setContentBg(colorToHexString(theme.colors.contentBg));
        item.colors.setContentFg(colorToHexString(theme.colors.contentFg));
        item.colors.setButtonBg(colorToHexString(theme.colors.buttonBg));
        item.colors.setButtonFg(colorToHexString(theme.colors.buttonFg));
        item.colors.setShadow(colorToHexString(theme.colors.shadow));
        item.colors.setDangerBg(colorToHexString(theme.colors.dangerBg));
        item.colors.setDangerFg(colorToHexString(theme.colors.dangerFg));

        item.fonts.setHeader(fontSizeFromPtr(theme.fonts.header));
        item.fonts.setSubheader(fontSizeFromPtr(theme.fonts.subheader));
        item.fonts.setContentHeader(fontSizeFromPtr(theme.fonts.contentHeader));
        item.fonts.setContentSubheader(fontSizeFromPtr(theme.fonts.contentSubheader));
        item.fonts.setContent(fontSizeFromPtr(theme.fonts.content));
    } else {
        return false;
    }

    AppConfig::Root configRoot(*s_cfg);
    if (auto cfgUpdate = configRoot.update()) {
        cfgUpdate.setActiveTheme(theme.id);
    } else {
        return false;
    }

    s_ui.setTheme(theme);
    return true;
}

bool setActiveThemeId(const String& themeId)
{
    if (!s_cfg || themeId.length() == 0) {
        return false;
    }

    AppConfig::Root configRoot(*s_cfg);
    if (auto cfgUpdate = configRoot.update()) {
        cfgUpdate.setActiveTheme(themeId);
        return true;
    }
    return false;
}

std::vector<UiTheme> loadThemeSchemas()
{
    // Start with built-in themes (flash JSON, always present).
    std::vector<UiTheme> out = loadBuiltinThemes();

    if (!s_data) {
        return out;
    }

    // Overlay with user-edited themes from ConfigDB.
    // A ConfigDB entry with a matching id replaces the built-in;
    // entries with new ids are appended.
    AppData::Root dataRoot(*s_data);
    for (auto t : dataRoot.themes) {
        UiTheme theme = lightinator::ui::core::nordicDarkTheme();
        theme.id           = t.getId();
        theme.name         = t.getName();
        theme.mode         = (t.getMode() == 0) ? "light" : "dark";
        theme.headerHeight = static_cast<lv_coord_t>(t.getHeaderHeight());
        theme.colors.headerBg  = lightinator::ui::core::colorFromHexString(t.colors.getHeaderBg(),  theme.colors.headerBg);
        theme.colors.headerFg  = lightinator::ui::core::colorFromHexString(t.colors.getHeaderFg(),  theme.colors.headerFg);
        theme.colors.contentBg = lightinator::ui::core::colorFromHexString(t.colors.getContentBg(), theme.colors.contentBg);
        theme.colors.contentFg = lightinator::ui::core::colorFromHexString(t.colors.getContentFg(), theme.colors.contentFg);
        theme.colors.buttonBg  = lightinator::ui::core::colorFromHexString(t.colors.getButtonBg(),  theme.colors.buttonBg);
        theme.colors.buttonFg  = lightinator::ui::core::colorFromHexString(t.colors.getButtonFg(),  theme.colors.buttonFg);
        theme.colors.shadow    = lightinator::ui::core::colorFromHexString(t.colors.getShadow(),    theme.colors.shadow);
        theme.colors.dangerBg  = lightinator::ui::core::colorFromHexString(t.colors.getDangerBg(),  theme.colors.dangerBg);
        theme.colors.dangerFg  = lightinator::ui::core::colorFromHexString(t.colors.getDangerFg(),  theme.colors.dangerFg);
        theme.fonts.header           = lightinator::ui::core::montserratFont(t.fonts.getHeader());
        theme.fonts.subheader        = lightinator::ui::core::montserratFont(t.fonts.getSubheader());
        theme.fonts.contentHeader    = lightinator::ui::core::montserratFont(t.fonts.getContentHeader());
        theme.fonts.contentSubheader = lightinator::ui::core::montserratFont(t.fonts.getContentSubheader());
        theme.fonts.content          = lightinator::ui::core::montserratFont(t.fonts.getContent());

        // Replace matching built-in, or append as a new user theme.
        auto it = std::find_if(out.begin(), out.end(),
            [&](const UiTheme& b) { return b.id == theme.id; });
        if (it != out.end()) {
            *it = theme;
        } else {
            out.push_back(theme);
        }
    }

    return out;
}

lightinator::SyslogService::Config loadSyslogConfigFromDb()
{
    lightinator::SyslogService::Config config;
    config.port = kDefaultSyslogPort;

    if (!s_cfg) {
        return config;
    }

    AppConfig::Network network(*s_cfg);
    const String configuredHost = network.rsyslog.getHost();
    if (configuredHost.length() != 0) {
        config.host = configuredHost;
    }

    const int32_t configuredPort = network.rsyslog.getPort();
    if (configuredPort > 0 && configuredPort <= 65535) {
        config.port = static_cast<uint16_t>(configuredPort);
    }

    config.enabled = network.rsyslog.getEnabled();
    return config;
}

bool persistDiscoveredSyslogTarget(const String& host, uint16_t port)
{
    if (!s_cfg || host.length() == 0) {
        return false;
    }

    AppConfig::Network network(*s_cfg);
    const String existingHost = network.rsyslog.getHost();
    const int32_t existingPort = network.rsyslog.getPort();
    const bool existingEnabled = network.rsyslog.getEnabled();

    bool changed = false;
    if (auto update = network.update()) {
        if (existingHost != host) {
            update.rsyslog.setHost(host);
            changed = true;
        }
        if (existingPort != static_cast<int32_t>(port)) {
            update.rsyslog.setPort(static_cast<int32_t>(port));
            changed = true;
        }
        if (!existingEnabled) {
            update.rsyslog.setEnabled(true);
            changed = true;
        }
    } else {
        return false;
    }

    return changed;
}

} // namespace

void init()
{
#ifdef UART_ID_SERIAL_USB_JTAG
    // Optional JTAG-USB serial port selection can be enabled here if needed.
    // Serial.setPort(UART_ID_SERIAL_USB_JTAG);
#endif
    Serial.begin(SERIAL_BAUD_RATE);
    Serial.systemDebugOutput(true);

    ESP_LOGI(TAG, "=== init() start ===");

#ifndef SMING_RELEASE
    // Attach sinks first so redirected debug output is not lost during startup.
    s_log_out.addStream(&Serial);
    s_syslog.init(&s_log_out);
#endif

    auto part = Storage::findPartition(F("lfs"));
    if(part) {
        if(lfs_mount(part)) {
            fsMounted = true;
        } 
    }

    // Compose application modules.
    s_cfg       = std::make_unique<AppConfig>("app-config");
    s_data      = std::make_unique<AppData>("app-data");

#ifndef SMING_RELEASE
    s_syslog.configure(loadSyslogConfigFromDb());
#endif

    // Load active theme from ConfigDB, falling back to built-in Nordic Dark.
    {
        using namespace lightinator::ui::core;
        UiTheme theme = nordicDarkTheme();
        AppConfig::Root cfgRoot(*s_cfg);
        String activeId = cfgRoot.getActiveTheme();
        if (activeId.length() != 0) {
            const auto allThemes = loadThemeSchemas();
            for (const auto& candidate : allThemes) {
                if (candidate.id == activeId) {
                    theme = candidate;
                    break;
                }
            }
        }
        s_ui.setTheme(theme);
    }
    s_ui.setOnThemeSaveRequested([](const UiTheme& theme) {
        return saveThemeSchema(theme);
    });
    s_ui.setOnThemeListRequested([]() {
        return loadThemeSchemas();
    });
    s_ui.setOnThemeApplyRequested([](const UiTheme& theme) {
        setActiveThemeId(theme.id);
    });
    s_ui.setOnSettingsLoadRequested([](int& brightness, int& timeout, bool& rsyslogEnabled) {
        lightinator::loadUiSettings(s_cfg.get(), brightness, timeout, rsyslogEnabled);
    });
    s_ui.setOnSettingsSaveRequested([](int brightness, int timeout, bool rsyslogEnabled) {
        const bool saved = lightinator::saveDisplaySettings(s_cfg.get(), s_hw, brightness, timeout, rsyslogEnabled);
#ifndef SMING_RELEASE
        if (saved) {
            s_syslog.setEnabled(rsyslogEnabled);
        }
#endif
        return saved;
    });
    s_ui.setOnBrightnessPreviewRequested([](int brightness) {
        lightinator::previewBacklightBrightness(s_hw, brightness);
    });
    s_ui.setOnTouchCalibrationSaveRequested([](const TouchCalibrationCapture& capture) {
        return lightinator::saveTouchCalibration(s_cfg.get(), s_hw, capture);
    });

    s_wifi      = std::make_unique<AppWIFI>(*s_cfg);
    s_wifi->setLogCollectorDiscoveredCallback([](const String& host, uint16_t port) {
        const bool changed = persistDiscoveredSyslogTarget(host, port);
#ifndef SMING_RELEASE
        if (changed) {
            debug_i("application: mdns discovered syslog target %s:%u", host.c_str(), static_cast<unsigned>(port));
            s_syslog.configure(loadSyslogConfigFromDb());
        }
#endif
    });
    s_controller_sync = std::make_unique<lightinator::ControllerSyncService>(
        *s_data, *s_wifi, s_ui, s_ui_runtime);
    s_ui.setOnControllerSelectedRequested([](const String& controllerId) {
        if (s_controller_sync) {
            s_controller_sync->requestControllerSelection(controllerId);
        }
    });
    s_ui.setOnPresetSelectedRequested([](const String& presetId) {
        if (s_controller_sync) {
            s_controller_sync->requestPresetApply(presetId);
        }
    });
    s_wifi_flow = std::make_unique<lightinator::ui::WifiConfigFlow>(s_ui, *s_wifi);
    s_net_ui_binder = std::make_unique<lightinator::NetworkUiBinder>(
        s_ui, *s_wifi, s_wifi_flow.get(), s_ui_runtime, s_controller_sync.get());

    const lightinator::DisplaySettings displaySettings = lightinator::loadDisplaySettings(s_cfg.get());
    lightinator::HardwareInitOptions hwOptions = {};
    hwOptions.brightnessPercent = displaySettings.brightness;
    hwOptions.backlightTimeoutSeconds = displaySettings.timeout;
    hwOptions.touchStablePressMs = displaySettings.touchStablePressMs;
    hwOptions.touchCalibration = displaySettings.calibration;

    // Bring up hardware (backlight, display, touch).
    const auto caps = s_hw.init(hwOptions);
    if (!caps.displayOk) {
        ESP_LOGE(TAG, "Hardware init failed — display not ready");
        return;
    }

    // Initialise LVGL UI under lock.
    s_ui_runtime.runOnUiThread([&]() {
        if (!s_ui.init()) {
            ESP_LOGE(TAG, "UI init failed");
        }
    });

    // Drain pre-network buffered messages once IP is acquired.
    WifiEvents.onStationGotIP([](IpAddress ip, IpAddress netmask, IpAddress gateway) {
        (void)netmask;
        (void)gateway;
        ESP_LOGI(TAG, "Got IP: %s", ip.toString().c_str());
        s_syslog.onGotIp();
    });

    // Register WiFi->UI callbacks, start networking, sync initial state.
    s_net_ui_binder->bind();
    s_wifi->init();
    s_wall_panel_api.start(80);
    s_ui_runtime.runOnUiThread([&]() { s_net_ui_binder->syncState(); });
    s_controller_sync->start();

    if (s_wifi_flow) {
        s_wifi_flow->startIfNeeded();
    }

    // Start UI runtime lifecycle.
    s_ui_runtime.start();

    ESP_LOGI(TAG, "=== init() complete ===");
}

