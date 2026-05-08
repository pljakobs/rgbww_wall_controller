#include "ui/screens/MainScreen.h"
#include <SmingCore.h>

namespace {

constexpr bool kShowMenuBenchmarkUi = false;
constexpr bool kEmitMenuPerfLogs = false;

inline uint32_t perfNowMs()
{
    return millis();
}

inline void logUiPerf(const char* label, uint32_t startedAtMs)
{
    if (!kEmitMenuPerfLogs) {
        return;
    }
    debug_i("[ui-perf] %s took %lu ms", label, static_cast<unsigned long>(millis() - startedAtMs));
}

} // namespace

namespace lightinator::ui::screens {

MainScreen::MainScreen(core::HsvColor color, const core::UiTheme& theme)
    : color_(core::clampHsv(color)), theme_(theme)
{
}

MainScreen::~MainScreen()
{
    if (benchmarkTimer_ != nullptr) {
        lv_timer_del(benchmarkTimer_);
        benchmarkTimer_ = nullptr;
    }
}

void MainScreen::mount(lv_obj_t* parent)
{
    HeaderOptions header = {};
    header.text = "Lightinator";
    header.showClose = false;
    header.showBurger = true;
    header.height = theme_.headerHeight;
    header.color  = theme_.colors.headerBg;
    header.font   = theme_.fonts.header;

    decorated_ = std::make_unique<DecoratedScreen>(header);
    decorated_->setOnBurgerTapped([this]() {
        if (!benchmarkRunning_) {
            showBurgerMenu();
        }
    });
    decorated_->mount(parent);
    decorated_->setHeaderStatusIcon(LV_SYMBOL_WIFI, wifiConnected_);
    decorated_->setOnHeaderStatusIconTapped([this]() {
        if(onOpenNetworkInfoRequested_) {
            onOpenNetworkInfoRequested_();
        }
    });
    setRoot(decorated_->root());

    lv_obj_t* body = decorated_->bodySlot();
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* backgroundImage = lv_img_create(body);
    backgroundImage_.attach(backgroundImage);
    lv_img_set_src(backgroundImage, &antares_bg);
    lv_obj_add_flag(backgroundImage, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_clear_flag(backgroundImage, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(backgroundImage);

    lv_obj_t* spacer = lv_obj_create(body);
    lv_obj_set_width(spacer, lv_pct(100));
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(spacer, 0, 0);
    lv_obj_set_style_pad_all(spacer, 0, 0);

    if (kShowMenuBenchmarkUi) {
        lv_obj_t* benchmarkStrip = lv_obj_create(body);
        lv_obj_set_width(benchmarkStrip, lv_pct(100));
        lv_obj_set_height(benchmarkStrip, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(benchmarkStrip, theme_.colors.headerBg, 0);
        lv_obj_set_style_bg_opa(benchmarkStrip, LV_OPA_60, 0);
        lv_obj_set_style_border_width(benchmarkStrip, 0, 0);
        lv_obj_set_style_radius(benchmarkStrip, 18, 0);
        lv_obj_set_style_pad_all(benchmarkStrip, 16, 0);
        lv_obj_set_style_pad_row(benchmarkStrip, 10, 0);
        lv_obj_set_flex_flow(benchmarkStrip, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(benchmarkStrip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t* benchmarkHint = lv_label_create(benchmarkStrip);
        lv_label_set_text_static(benchmarkHint, "Run the 20x menu show/hide benchmark");
        lv_obj_set_width(benchmarkHint, lv_pct(100));
        lv_obj_set_style_text_align(benchmarkHint, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(benchmarkHint, theme_.fonts.content, 0);
        lv_obj_set_style_text_color(benchmarkHint, theme_.colors.buttonFg, 0);

        benchmarkStatusLabel_ = lv_label_create(benchmarkStrip);
        lv_label_set_text_static(benchmarkStatusLabel_, "Last run: none");
        lv_obj_set_width(benchmarkStatusLabel_, lv_pct(100));
        lv_obj_set_style_text_align(benchmarkStatusLabel_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(benchmarkStatusLabel_, theme_.fonts.content, 0);
        lv_obj_set_style_text_color(benchmarkStatusLabel_, theme_.colors.buttonFg, 0);

        benchmarkButton_ = lv_btn_create(benchmarkStrip);
        lv_obj_set_width(benchmarkButton_, lv_pct(100));
        lv_obj_set_height(benchmarkButton_, 60);
        lv_obj_set_style_radius(benchmarkButton_, 18, 0);
        lv_obj_set_style_bg_color(benchmarkButton_, theme_.colors.buttonBg, 0);
        lv_obj_set_style_bg_opa(benchmarkButton_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(benchmarkButton_, 0, 0);
        lv_obj_set_style_shadow_width(benchmarkButton_, 18, 0);
        lv_obj_set_style_shadow_opa(benchmarkButton_, LV_OPA_30, 0);
        lv_obj_set_style_shadow_color(benchmarkButton_, theme_.colors.shadow, 0);
        lv_obj_add_event_cb(benchmarkButton_, onBenchmarkButtonEvent, LV_EVENT_CLICKED, this);

        benchmarkButtonLabel_ = lv_label_create(benchmarkButton_);
        lv_label_set_text_static(benchmarkButtonLabel_, "Run Menu Benchmark");
        lv_obj_set_style_text_font(benchmarkButtonLabel_, theme_.fonts.contentSubheader, 0);
        lv_obj_set_style_text_color(benchmarkButtonLabel_, theme_.colors.buttonFg, 0);
        lv_obj_center(benchmarkButtonLabel_);
    }
}

void MainScreen::onBenchmarkButtonEvent(lv_event_t* event)
{
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }

    self->startMenuBenchmark();
}

void MainScreen::onBenchmarkTimer(lv_timer_t* timer)
{
    auto* self = static_cast<MainScreen*>(timer->user_data);
    if (self == nullptr) {
        return;
    }

    self->runMenuBenchmarkStep();
}

void MainScreen::startMenuBenchmark()
{
    if (!kShowMenuBenchmarkUi) {
        return;
    }

    if (benchmarkRunning_) {
        return;
    }

    if (benchmarkTimer_ != nullptr) {
        lv_timer_del(benchmarkTimer_);
        benchmarkTimer_ = nullptr;
    }

    if (lv_obj_t* overlay = burgerMenuOverlay_.get()) {
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    }

    benchmarkRunning_ = true;
    benchmarkMenuVisible_ = false;
    benchmarkIteration_ = 0;
    benchmarkOpenSamples_.fill(0);
    benchmarkHideSamples_.fill(0);

    if (benchmarkButton_ != nullptr) {
        lv_obj_add_state(benchmarkButton_, LV_STATE_DISABLED);
    }
    if (benchmarkButtonLabel_ != nullptr) {
        lv_label_set_text_static(benchmarkButtonLabel_, "Benchmark Running...");
        lv_obj_center(benchmarkButtonLabel_);
    }

    if (kEmitMenuPerfLogs) {
        debug_i("[ui-bench] menu benchmark start cycles=%u interval=%lu ms",
                static_cast<unsigned>(kBenchmarkCycles),
                static_cast<unsigned long>(kBenchmarkIntervalMs));
    }
    setBenchmarkStatus("Running benchmark: cycle 1/20");

    benchmarkTimer_ = lv_timer_create(onBenchmarkTimer, kBenchmarkIntervalMs, this);
}

void MainScreen::runMenuBenchmarkStep()
{
    if (!benchmarkRunning_ || benchmarkIteration_ >= kBenchmarkCycles) {
        finishMenuBenchmark();
        return;
    }

    const uint32_t t0 = perfNowMs();
    if (!benchmarkMenuVisible_) {
        showBurgerMenu();
        const uint32_t elapsed = perfNowMs() - t0;
        benchmarkOpenSamples_[benchmarkIteration_] = elapsed;
        benchmarkMenuVisible_ = true;
        setBenchmarkStatus(String("Cycle ") + String(benchmarkIteration_ + 1) + "/" + String(kBenchmarkCycles) +
                           String(": open ") + String(elapsed) + " ms");
        return;
    }

    hideBurgerMenu();
    const uint32_t elapsed = perfNowMs() - t0;
    benchmarkHideSamples_[benchmarkIteration_] = elapsed;
    benchmarkMenuVisible_ = false;
    benchmarkIteration_++;

    if (benchmarkIteration_ >= kBenchmarkCycles) {
        finishMenuBenchmark();
        return;
    }

    setBenchmarkStatus(String("Cycle ") + String(benchmarkIteration_) + "/" + String(kBenchmarkCycles) +
                       " complete");
}

void MainScreen::finishMenuBenchmark()
{
    if (benchmarkTimer_ != nullptr) {
        lv_timer_del(benchmarkTimer_);
        benchmarkTimer_ = nullptr;
    }

    if (!benchmarkRunning_) {
        return;
    }

    benchmarkRunning_ = false;
    benchmarkMenuVisible_ = false;
    if (lv_obj_t* overlay = burgerMenuOverlay_.get()) {
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    }

    auto summarize = [](const std::array<uint32_t, kBenchmarkCycles>& samples,
                        uint32_t& minOut,
                        uint32_t& maxOut,
                        uint32_t& avgOut,
                        uint32_t& spreadOut) {
        uint32_t minValue = samples[0];
        uint32_t maxValue = samples[0];
        uint32_t sum = 0;
        for (uint32_t value : samples) {
            if (value < minValue) {
                minValue = value;
            }
            if (value > maxValue) {
                maxValue = value;
            }
            sum += value;
        }
        minOut = minValue;
        maxOut = maxValue;
        avgOut = sum / kBenchmarkCycles;
        spreadOut = maxValue - minValue;
    };

    uint32_t openMin = 0;
    uint32_t openMax = 0;
    uint32_t openAvg = 0;
    uint32_t openSpread = 0;
    uint32_t hideMin = 0;
    uint32_t hideMax = 0;
    uint32_t hideAvg = 0;
    uint32_t hideSpread = 0;
    summarize(benchmarkOpenSamples_, openMin, openMax, openAvg, openSpread);
    summarize(benchmarkHideSamples_, hideMin, hideMax, hideAvg, hideSpread);

        if (kEmitMenuPerfLogs) {
        debug_i("[ui-bench] menu-open cycles=%u avg=%lu ms min=%lu ms max=%lu ms spread=%lu ms",
            static_cast<unsigned>(kBenchmarkCycles),
            static_cast<unsigned long>(openAvg),
            static_cast<unsigned long>(openMin),
            static_cast<unsigned long>(openMax),
            static_cast<unsigned long>(openSpread));
        debug_i("[ui-bench] menu-hide cycles=%u avg=%lu ms min=%lu ms max=%lu ms spread=%lu ms",
            static_cast<unsigned>(kBenchmarkCycles),
            static_cast<unsigned long>(hideAvg),
            static_cast<unsigned long>(hideMin),
            static_cast<unsigned long>(hideMax),
            static_cast<unsigned long>(hideSpread));
        }

    if (benchmarkButton_ != nullptr) {
        lv_obj_clear_state(benchmarkButton_, LV_STATE_DISABLED);
    }
    if (benchmarkButtonLabel_ != nullptr) {
        lv_label_set_text_static(benchmarkButtonLabel_, "Run Menu Benchmark");
        lv_obj_center(benchmarkButtonLabel_);
    }

    setBenchmarkStatus(String("Open avg ") + String(openAvg) + " ms (" + String(openMin) + "-" + String(openMax) + ")\n" +
                       String("Hide avg ") + String(hideAvg) + " ms (" + String(hideMin) + "-" + String(hideMax) + ")");
}

void MainScreen::setBenchmarkStatus(const String& text)
{
    if (benchmarkStatusLabel_ != nullptr) {
        lv_label_set_text(benchmarkStatusLabel_, text.c_str());
    }
}

void MainScreen::setOnOpenColorPickerRequested(std::function<void()> callback)
{
    onOpenColorPickerRequested_ = std::move(callback);
}

void MainScreen::setOnOpenNetworkInfoRequested(std::function<void()> callback)
{
    onOpenNetworkInfoRequested_ = std::move(callback);
}

void MainScreen::setOnOpenControllerSelectionRequested(std::function<void()> callback)
{
    onOpenControllerSelectionRequested_ = std::move(callback);
}

void MainScreen::setOnOpenPresetsRequested(std::function<void()> callback)
{
    onOpenPresetsRequested_ = std::move(callback);
}

void MainScreen::setOnOpenThemePreviewRequested(std::function<void()> callback)
{
    onOpenThemePreviewRequested_ = std::move(callback);
}

void MainScreen::setOnOpenSettingsRequested(std::function<void()> callback)
{
    onOpenSettingsRequested_ = std::move(callback);
}

void MainScreen::setOnOpenMenuTestRequested(std::function<void()> callback)
{
    onOpenMenuTestRequested_ = std::move(callback);
}

void MainScreen::setWifiConnected(bool connected)
{
    wifiConnected_ = connected;
    if(decorated_) {
        decorated_->setHeaderStatusIcon(LV_SYMBOL_WIFI, wifiConnected_);
    }
}

void MainScreen::onMenuThemeEvent(lv_event_t* event)
{
    const uint32_t t0 = perfNowMs();
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
    if (self->onOpenThemePreviewRequested_) {
        self->onOpenThemePreviewRequested_();
    }
    logUiPerf("menu->theme", t0);
}

void MainScreen::onMenuColorPickerEvent(lv_event_t* event)
{
    const uint32_t t0 = perfNowMs();
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
    if (self->onOpenColorPickerRequested_) {
        self->onOpenColorPickerRequested_();
    }
    logUiPerf("menu->color-picker", t0);
}

void MainScreen::onMenuNetworkInfoEvent(lv_event_t* event)
{
    const uint32_t t0 = perfNowMs();
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
    if (self->onOpenNetworkInfoRequested_) {
        self->onOpenNetworkInfoRequested_();
    }
    logUiPerf("menu->network-info", t0);
}

void MainScreen::onMenuSettingsEvent(lv_event_t* event)
{
    const uint32_t t0 = perfNowMs();
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
    if (self->onOpenSettingsRequested_) {
        self->onOpenSettingsRequested_();
    }
    logUiPerf("menu->settings", t0);
}

void MainScreen::onMenuControllersEvent(lv_event_t* event)
{
    const uint32_t t0 = perfNowMs();
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
    if (self->onOpenControllerSelectionRequested_) {
        self->onOpenControllerSelectionRequested_();
    }
    logUiPerf("menu->controllers", t0);
}

void MainScreen::onMenuPresetsEvent(lv_event_t* event)
{
    const uint32_t t0 = perfNowMs();
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
    if (self->onOpenPresetsRequested_) {
        self->onOpenPresetsRequested_();
    }
    logUiPerf("menu->presets", t0);
}

void MainScreen::onMenuMenuTestEvent(lv_event_t* event)
{
    const uint32_t t0 = perfNowMs();
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
    if (self->onOpenMenuTestRequested_) {
        self->onOpenMenuTestRequested_();
    }
    logUiPerf("menu->menu-test", t0);
}

void MainScreen::onMenuDismissEvent(lv_event_t* event)
{
    auto* self = static_cast<MainScreen*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    self->hideBurgerMenu();
}

void MainScreen::showBurgerMenu()
{
    const uint32_t t0 = perfNowMs();
    bool createdNow = false;
    if (!burgerMenuOverlay_.valid()) {
        createdNow = true;
        lv_obj_t* root = decorated_->root();

        // Full-screen transparent dismiss layer; drawer itself provides visual overlay.
        lv_obj_t* overlay = lv_obj_create(root);
        burgerMenuOverlay_.attach(overlay);
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(overlay, 0, 0);
        lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_opa(overlay, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(overlay, 0, 0);
        lv_obj_set_style_pad_all(overlay, 0, 0);
        lv_obj_add_event_cb(overlay, onMenuDismissEvent, LV_EVENT_CLICKED, this);

        // Left drawer panel occupying half the screen below the header.
        lv_obj_t* panel = lv_obj_create(overlay);
        burgerMenuPanel_.attach(panel);
        lv_obj_add_flag(panel, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(panel, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(panel, theme_.colors.buttonBg, 0);
        lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(panel, 0, 0);
        lv_obj_set_style_border_width(panel, 1, 0);
        lv_obj_set_style_border_color(panel, theme_.colors.shadow, 0);
        lv_obj_set_style_pad_all(panel, 0, 0);
        lv_obj_set_style_pad_row(panel, 0, 0);
        lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);

        lv_obj_t* title = lv_label_create(panel);
        lv_label_set_text_static(title, "Menu");
        lv_obj_set_style_text_font(title, theme_.fonts.subheader, 0);
        lv_obj_set_style_text_color(title, theme_.colors.buttonFg, 0);
        lv_obj_set_style_pad_all(title, 12, 0);

        lv_obj_t* list = lv_list_create(panel);
        lv_obj_set_width(list, lv_pct(100));
        lv_obj_set_flex_grow(list, 1);
        lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(list, 0, 0);
        lv_obj_set_style_pad_all(list, 0, 0);
        lv_obj_set_style_pad_row(list, 0, 0);
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_MOMENTUM);

        auto styleListButton = [this](lv_obj_t* btn) {
            lv_obj_set_width(btn, lv_pct(100));
            lv_obj_set_style_border_width(btn, 0, 0);
            lv_obj_set_style_radius(btn, 0, 0);
            lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
            lv_obj_set_style_bg_color(btn, theme_.colors.headerBg, LV_STATE_PRESSED);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_STATE_PRESSED);
            lv_obj_set_style_text_font(btn, theme_.fonts.contentHeader, 0);
            lv_obj_set_style_text_color(btn, theme_.colors.buttonFg, 0);
            lv_obj_set_style_pad_left(btn, 16, 0);
            lv_obj_set_style_pad_right(btn, 16, 0);
            lv_obj_set_height(btn, 64);
            lv_obj_set_ext_click_area(btn, 8);
        };

        lv_obj_t* colorItem = lv_list_add_btn(list, nullptr, "Color Picker");
        styleListButton(colorItem);
        lv_obj_add_event_cb(colorItem, onMenuColorPickerEvent, LV_EVENT_CLICKED, this);

        lv_obj_t* networkItem = lv_list_add_btn(list, nullptr, "Network Info");
        styleListButton(networkItem);
        lv_obj_add_event_cb(networkItem, onMenuNetworkInfoEvent, LV_EVENT_CLICKED, this);

        lv_obj_t* controllersItem = lv_list_add_btn(list, nullptr, "Controllers");
        styleListButton(controllersItem);
        lv_obj_add_event_cb(controllersItem, onMenuControllersEvent, LV_EVENT_CLICKED, this);

        lv_obj_t* presetsItem = lv_list_add_btn(list, nullptr, "Presets");
        styleListButton(presetsItem);
        lv_obj_add_event_cb(presetsItem, onMenuPresetsEvent, LV_EVENT_CLICKED, this);

        lv_obj_t* themeItem = lv_list_add_btn(list, nullptr, "Theme View");
        styleListButton(themeItem);
        lv_obj_add_event_cb(themeItem, onMenuThemeEvent, LV_EVENT_CLICKED, this);

    // ui-scaffold:main-left:Settings:menu-item
    lv_obj_t* settingsItem = lv_list_add_btn(list, nullptr, "Settings");
    styleListButton(settingsItem);
    lv_obj_add_event_cb(settingsItem, onMenuSettingsEvent, LV_EVENT_CLICKED, this);

    }

    lv_obj_t* overlay = burgerMenuOverlay_.get();
    if (overlay == nullptr) {
        return;
    }

    if (createdNow || lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    } else {
        hideBurgerMenu();
        logUiPerf("menu-toggle-hide", t0);
        return;
    }

    updateBurgerMenuGeometry();
    logUiPerf(createdNow ? "menu-open-create" : "menu-open-reuse", t0);
}

void MainScreen::hideBurgerMenu()
{
    const uint32_t t0 = perfNowMs();
    if (lv_obj_t* overlay = burgerMenuOverlay_.get()) {
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    }
    logUiPerf("menu-hide", t0);
}

void MainScreen::updateBurgerMenuGeometry()
{
    lv_obj_t* overlay = burgerMenuOverlay_.get();
    lv_obj_t* panel = burgerMenuPanel_.get();
    if (overlay == nullptr || panel == nullptr || decorated_ == nullptr) {
        return;
    }

    lv_obj_t* root = decorated_->root();
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, lv_obj_get_width(root), lv_obj_get_height(root));

    const lv_coord_t rootPadTop = lv_obj_get_style_pad_top(root, LV_PART_MAIN);
    const lv_coord_t top = rootPadTop + theme_.headerHeight;
    lv_coord_t drawerWidth = (lv_obj_get_width(root) * 50) / 100;
    if (drawerWidth < 180) {
        drawerWidth = 180;
    }
    lv_coord_t drawerHeight = lv_obj_get_height(root) - top;
    if (drawerHeight < 80) {
        drawerHeight = 80;
    }

    lv_obj_set_size(panel, drawerWidth, drawerHeight);
    lv_obj_set_pos(panel, 0, top);
}

} // namespace lightinator::ui::screens
