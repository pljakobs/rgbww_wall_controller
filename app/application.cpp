#include <SmingCore.h>
#include <esp_flash.h>
#include <esp_log.h>
#include <esp_memory_utils.h>
#include <esp_private/esp_psram_extram.h>
#include <esp_psram.h>
#include <esp_rom_spiflash.h>

#include <Graphics/LcdFont.h>
#include <Graphics/Object.h>
#include <Graphics/Renderer.h>
#include <Graphics/Scene.h>
#include <Graphics/Surface.h>
#include <Graphics/TextBuilder.h>
#include <LittleFS.h>
#include <Storage/Debug.h>
#include <app-config.h>

#include "DriverFramebufferImage.h"
#include "HardwareInitService.h"
#include "RenderPassLoop.h"
#include "WallPanelApiServer.h"
#include "networking.h"
#include "ui/WallPanelShell.h"

extern "C" {
#include "display_driver_guition_4848s040/display_driver_guition_4848s040.h"
#include "esp_lcd_adapter/esp_lcd_adapter.h"
}

static const char* TAG = "APP";

#if CONFIG_IDF_TARGET_ESP32S3
#undef g_rom_flashchip
extern "C" {
esp_rom_spiflash_chip_t g_rom_flashchip = {};
}
#endif

namespace {

constexpr uint32_t kInitializationDelayMs = 50;
constexpr size_t kMaximumRenderPasses = 16384;

lightinator::HardwareInitService hardware;
std::unique_ptr<AppConfig> config;
std::unique_ptr<AppWIFI> wifi;
WallPanelApiServer wallPanelApi;
lightinator::ui::WallPanelShell shell;
Timer touchTimer;

lightinator::ui::ShellFramebuffer shellFramebuffer;
std::unique_ptr<lightinator::ui::DriverFramebufferImage> frameImage;
std::unique_ptr<Graphics::Surface> frameSurface;
bool redrawQueued = false;
bool drawInProgress = false;
bool storageMounted = false;

bool initializePsram()
{
#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
    const esp_err_t initResult = esp_psram_init();
    if (initResult != ESP_OK) {
        ESP_LOGE(TAG, "PSRAM initialization failed: %s", esp_err_to_name(initResult));
        return false;
    }
    if (esp_psram_get_size() == 0 || !esp_psram_extram_test()) {
        ESP_LOGE(TAG, "PSRAM self-test failed");
        return false;
    }
    const esp_err_t heapResult = esp_psram_extram_add_to_heap_allocator();
    if (heapResult != ESP_OK) {
        ESP_LOGE(TAG, "PSRAM heap registration failed: %s", esp_err_to_name(heapResult));
        return false;
    }
    return true;
#else
    ESP_LOGE(TAG, "PSRAM is unavailable in sdkconfig");
    return false;
#endif
}

void pauseDuringInitialization()
{
    delay(kInitializationDelayMs);
}

#if CONFIG_IDF_TARGET_ESP32S3
void initializeSmingFlashSize()
{
    uint32_t flashSize = 0;
    const esp_err_t result = esp_flash_get_size(nullptr, &flashSize);
    if (result == ESP_OK) {
        g_rom_flashchip.chip_size = flashSize;
    } else {
        ESP_LOGW(TAG, "Unable to report ESP32-S3 flash size to Sming: %s",
            esp_err_to_name(result));
    }
}
#else
void initializeSmingFlashSize()
{
}
#endif

float configNumberToFloat(ConfigDB::Number value)
{
    return static_cast<float>(ConfigDB::number_t::asFloat(value));
}

lightinator::HardwareInitOptions loadHardwareOptions()
{
    lightinator::HardwareInitOptions options;
    if (!config) {
        return options;
    }

    AppConfig::Root root(*config);
    options.brightnessPercent = static_cast<int>(root.display.getBrightness());
    options.backlightTimeoutSeconds = static_cast<int>(root.display.getTimeout());
    options.touchStablePressMs = static_cast<uint16_t>(root.display.getTouchStablePressMs());

    const auto& points = root.display.touchCalibration.points;
    const bool hasCalibration =
        points.p1.raw.getX() != 0 || points.p1.raw.getY() != 0 ||
        points.p2.raw.getX() != 0 || points.p2.raw.getY() != 0 ||
        points.p3.raw.getX() != 0 || points.p3.raw.getY() != 0 ||
        points.p4.raw.getX() != 0 || points.p4.raw.getY() != 0 ||
        points.p5.raw.getX() != 0 || points.p5.raw.getY() != 0;
    if (hasCalibration) {
        const auto& matrix = root.display.touchCalibration.matrix;
        options.touchCalibration.enabled = true;
        options.touchCalibration.a = configNumberToFloat(matrix.getA());
        options.touchCalibration.b = configNumberToFloat(matrix.getB());
        options.touchCalibration.c = configNumberToFloat(matrix.getC());
        options.touchCalibration.d = configNumberToFloat(matrix.getD());
        options.touchCalibration.e = configNumberToFloat(matrix.getE());
        options.touchCalibration.f = configNumberToFloat(matrix.getF());
    }
    return options;
}

bool ensureFrameBuffers(display_driver_t* driver)
{
    if (shellFramebuffer.isBound() && frameImage && frameSurface) {
        return true;
    }

    frameSurface.reset();
    frameImage.reset();
    shellFramebuffer.reset();

    if (display_driver_get_width(driver) != lightinator::ui::ShellFramebuffer::kWidth ||
        display_driver_get_height(driver) != lightinator::ui::ShellFramebuffer::kHeight) {
        ESP_LOGE(TAG, "Display driver is not configured for the full shell");
        return false;
    }

    void* driverFramebuffer = nullptr;
    const esp_err_t result =
        display_driver_guition_4848s040_get_framebuffer(
            driver,
            &driverFramebuffer);
    if (result != ESP_OK || driverFramebuffer == nullptr) {
        ESP_LOGE(
            TAG,
            "Unable to obtain the display driver's framebuffer: %s",
            esp_err_to_name(result));
        return false;
    }

    const auto lastByte =
        static_cast<const uint8_t*>(driverFramebuffer) +
        shellFramebuffer.byteCount() - 1;
    if (!esp_ptr_external_ram(driverFramebuffer) ||
        !esp_ptr_external_ram(lastByte)) {
        ESP_LOGE(
            TAG,
            "Display framebuffer is not entirely backed by external RAM");
        return false;
    }

    if (!shellFramebuffer.bind(
            driverFramebuffer,
            shellFramebuffer.byteCount(),
            lightinator::ui::ShellFramebuffer::Storage::ExternalDriver)) {
        ESP_LOGE(TAG, "Display framebuffer is not a full shell frame");
        return false;
    }

    frameImage =
        std::make_unique<lightinator::ui::DriverFramebufferImage>(
            shellFramebuffer);
    if (!frameImage) {
        ESP_LOGE(TAG, "Unable to create the driver-backed image target");
        return false;
    }

    frameSurface.reset(frameImage->createSurface());
    if (!frameSurface) {
        ESP_LOGE(TAG, "Unable to create Sming-Graphics surface");
        return false;
    }
    return true;
}

void drawText(Graphics::SceneObject& scene, int16_t x, int16_t y,
              uint8_t scale, Graphics::Color color, const String& value)
{
    Graphics::TextBuilder text(scene);
    text.setFont(Graphics::lcdFont);
    text.setScale(scale);
    text.setWrap(false);
    text.setColor(color);
    text.setCursor(x, y);
    text.print(value);
    text.commit(scene);
}

void drawMenuItem(
    Graphics::SceneObject& scene,
    int16_t rowY,
    const String& label,
    bool active)
{
    constexpr Graphics::Color kMenuItemIdle = Graphics::makeColor(33, 32, 33);
    constexpr Graphics::Color kMenuItemActive = Graphics::makeColor(58, 61, 58);
    constexpr Graphics::Color kMenuBorder = Graphics::makeColor(49, 53, 49);

    const int16_t rowX = lightinator::ui::WallPanelShell::kMenuRowX;
    const int16_t rowWidth = lightinator::ui::WallPanelShell::kMenuRowWidth;
    const int16_t rowHeight = lightinator::ui::WallPanelShell::kMenuRowHeight;
    scene.fillRect(rowX, rowY, rowWidth, rowHeight,
        active ? kMenuItemActive : kMenuItemIdle);
    scene.fillRect(rowX, rowY + rowHeight - 1, rowWidth, 1, kMenuBorder);
    scene.fillRect(rowX + 8, rowY + 10, 8, 18, Graphics::Color::White);
    drawText(scene, rowX + 26, rowY + 9, 2, Graphics::Color::White, label);
}

void composeScene(Graphics::SceneObject& scene)
{
    const int16_t headerHeight = lightinator::ui::WallPanelShell::kHeaderHeight;
    const bool favoritesSelected =
        shell.activeTab() == lightinator::ui::ShellTab::Favorites;

    scene.clear(Graphics::makeColor(8, 16, 8));
    scene.fillRect(0, 0, shell.kWidth, headerHeight,
        Graphics::makeColor(24, 43, 51));
    scene.fillRect(0, headerHeight - 2, shell.kWidth, 2,
        Graphics::makeColor(86, 112, 126));

    scene.drawLine(20, 20, 42, 20, Graphics::Color::White);
    scene.drawLine(20, 30, 42, 30, Graphics::Color::White);
    scene.drawLine(20, 40, 42, 40, Graphics::Color::White);

    const int16_t statusX = shell.kWidth - 28;
    scene.drawCircle(statusX, 30, 10, Graphics::Color::White);
    scene.fillCircle(statusX, 30, 4, Graphics::Color::White);
    drawText(scene, 58, 22, 2, Graphics::Color::White, F("Lightinator"));

    if (favoritesSelected) {
        drawText(scene, 56, headerHeight + 118, 3, Graphics::makeColor(142, 211, 202),
            F("No favorites yet"));
        drawText(scene, 50, headerHeight + 178, 2, Graphics::Color::White,
            F("Controller discovery is coming next."));
        drawText(scene, 66, headerHeight + 212, 2, Graphics::Color::White,
            F("Saved favorites will appear here."));
    } else {
        drawText(scene, 94, headerHeight + 118, 3, Graphics::makeColor(142, 211, 202),
            F("No lights yet"));
        drawText(scene, 52, headerHeight + 178, 2, Graphics::Color::White,
            F("Controller and light selection"));
        drawText(scene, 72, headerHeight + 212, 2, Graphics::Color::White,
            F("will be added in a later step."));
    }

    if (!shell.menuOpen()) {
        return;
    }

    scene.fillRect(
        0,
        headerHeight,
        lightinator::ui::WallPanelShell::kMenuWidth,
        shell.kHeight - headerHeight,
        Graphics::makeColor(25, 28, 25));
    scene.fillRect(
        lightinator::ui::WallPanelShell::kMenuWidth - 2,
        headerHeight,
        2,
        shell.kHeight - headerHeight,
        Graphics::makeColor(49, 53, 49));

    drawMenuItem(
        scene,
        lightinator::ui::WallPanelShell::kMenuRowTop,
        F("Favorites"),
        favoritesSelected);
    drawMenuItem(
        scene,
        lightinator::ui::WallPanelShell::kMenuRowTop +
            lightinator::ui::WallPanelShell::kMenuRowStep,
        F("Lights"),
        !favoritesSelected);
}

bool renderSceneToCompletion(const Graphics::SceneObject& scene)
{
    std::unique_ptr<Graphics::Renderer> renderer;
    if (!frameSurface->render(scene, Graphics::Rect({}, scene.size), renderer)) {
        ESP_LOGE(TAG, "Sming-Graphics could not start rendering");
        return false;
    }

    const bool complete = lightinator::ui::finishRenderPasses(
        [&] { return static_cast<bool>(renderer); },
        [&] { return frameSurface->execute(renderer); },
        kMaximumRenderPasses);
    if (!complete) {
        ESP_LOGE(TAG, "Sming-Graphics exceeded %u incomplete render passes",
            static_cast<unsigned>(kMaximumRenderPasses));
        return false;
    }
    return true;
}

bool drawShell()
{
    if (drawInProgress) {
        return false;
    }
    drawInProgress = true;

    display_driver_t* driver = esp_lcd_adapter_get_driver();
    if (!driver) {
        ESP_LOGE(TAG, "Cannot draw shell without a display driver");
        drawInProgress = false;
        return false;
    }
    if (!ensureFrameBuffers(driver)) {
        drawInProgress = false;
        return false;
    }

    Graphics::SceneObject scene(Graphics::Size(shell.kWidth, shell.kHeight), F("PanelShell"));
    composeScene(scene);
    if (!renderSceneToCompletion(scene)) {
        drawInProgress = false;
        return false;
    }

    const size_t frameBytes = static_cast<size_t>(shell.kWidth) * shell.kHeight *
        sizeof(uint16_t);
    const esp_err_t flushResult = display_driver_flush(
        driver, 0, 0, shell.kWidth - 1, shell.kHeight - 1,
        shellFramebuffer.data(), frameBytes);
    if (flushResult != ESP_OK) {
        ESP_LOGE(TAG, "Panel frame flush failed: %d", static_cast<int>(flushResult));
        drawInProgress = false;
        return false;
    }
    const esp_err_t completeResult = display_driver_wait_flush_complete(driver);
    if (completeResult != ESP_OK) {
        ESP_LOGE(TAG, "Panel frame completion failed: %d",
            static_cast<int>(completeResult));
        drawInProgress = false;
        return false;
    }

    ESP_LOGI(TAG, "Sming-Graphics shell rendered: %s",
        shell.activeTab() == lightinator::ui::ShellTab::Favorites
            ? "Favorites" : "Lights");
    drawInProgress = false;
    return true;
}

void queueRedraw()
{
    if (redrawQueued) {
        return;
    }
    redrawQueued = true;
    System.queueCallback(TaskDelegate([]() {
        redrawQueued = false;
        if (!drawShell()) {
            ESP_LOGE(TAG, "Shell redraw failed; no fallback frame was presented");
        }
    }));
}

void pollTouch()
{
    int16_t x = 0;
    int16_t y = 0;
    const bool pressed = hardware.readTouch(&x, &y);
    if (shell.updateTouch(pressed, x, y)) {
        queueRedraw();
    }
}

} // namespace

void init()
{
    Serial.begin(SERIAL_BAUD_RATE);
    Serial.systemDebugOutput(true);
    pauseDuringInitialization();

    ESP_LOGI(TAG, "Starting Sming-Graphics panel shell");
    initializeSmingFlashSize();

    auto partition = Storage::findPartition(F("lfs"));
    if (partition && lfs_mount(partition)) {
        storageMounted = true;
    }
    pauseDuringInitialization();

    config = std::make_unique<AppConfig>("app-config");
    pauseDuringInitialization();

    if (!initializePsram()) {
        return;
    }
    pauseDuringInitialization();

    const auto capabilities = hardware.init(loadHardwareOptions());
    if (!capabilities.displayOk) {
        ESP_LOGE(TAG, "Display initialization failed");
        return;
    }
    pauseDuringInitialization();

    if (!drawShell()) {
        ESP_LOGE(TAG, "Initial shell render failed; networking remains available");
    }
    if (capabilities.touchOk) {
        touchTimer.initializeMs(40, pollTouch).start(true);
    } else {
        ESP_LOGW(TAG, "Touch polling disabled because GT911 did not initialize");
    }
    pauseDuringInitialization();

    wifi = std::make_unique<AppWIFI>(*config);
    wallPanelApi.setWifiConnectHandler(
        [](const String& ssid, const String& password) {
            return wifi && wifi->connect(ssid, password, true);
        });
    wifi->init();
    wallPanelApi.start(80);

    ESP_LOGI(TAG, "Sming-Graphics panel shell ready (storage=%s)",
        storageMounted ? "mounted" : "unavailable");
}
