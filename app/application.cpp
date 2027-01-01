#include <SmingCore.h>
#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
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

using HeapPixelBuffer = std::unique_ptr<uint16_t[], void (*)(void*)>;

constexpr uint32_t kInitializationDelayMs = 50;
constexpr size_t kMaximumRenderPasses = 16384;
constexpr int16_t kTabInset = 10;
constexpr int16_t kBodyInset = 24;

lightinator::HardwareInitService hardware;
std::unique_ptr<AppConfig> config;
std::unique_ptr<AppWIFI> wifi;
WallPanelApiServer wallPanelApi;
lightinator::ui::WallPanelShell shell;
Timer touchTimer;

HeapPixelBuffer frameBuffer(nullptr, heap_caps_free);
std::unique_ptr<Graphics::MemoryImageObject> frameImage;
std::unique_ptr<Graphics::Surface> frameSurface;
std::unique_ptr<uint16_t[]> rowBuffer;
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

bool ensureFrameBuffers(uint16_t width, uint16_t height)
{
    if (frameBuffer && frameImage && frameSurface && rowBuffer) {
        const auto size = frameImage->getSize();
        return size.w == width && size.h == height;
    }

    frameSurface.reset();
    frameImage.reset();
    rowBuffer.reset();
    frameBuffer.reset();

    const size_t frameBytes = static_cast<size_t>(width) * height * sizeof(uint16_t);
    frameBuffer.reset(static_cast<uint16_t*>(
        heap_caps_malloc(frameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
    if (!frameBuffer) {
        ESP_LOGE(TAG, "Unable to allocate %u-byte panel frame",
            static_cast<unsigned>(frameBytes));
        return false;
    }

    rowBuffer = std::make_unique<uint16_t[]>(width);
    frameImage = std::make_unique<Graphics::MemoryImageObject>(
        Graphics::PixelFormat::RGB565, Graphics::Size(width, height));
    if (!rowBuffer || !frameImage || !frameImage->isValid()) {
        ESP_LOGE(TAG, "Unable to allocate Sming-Graphics frame");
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

void composeScene(Graphics::SceneObject& scene)
{
    const auto favoritesSelected = shell.activeTab() == lightinator::ui::ShellTab::Favorites;
    const auto lightsSelected = shell.activeTab() == lightinator::ui::ShellTab::Lights;
    const auto contentY = lightinator::ui::WallPanelShell::kHeaderHeight +
        lightinator::ui::WallPanelShell::kTabHeight;

    scene.clear(Graphics::makeColor(10, 17, 22));
    scene.fillRect(0, 0, shell.kWidth, shell.kHeaderHeight,
        Graphics::makeColor(23, 45, 53));
    drawText(scene, 24, 24, 3, Graphics::Color::White, F("LIGHTINATOR"));

    scene.fillRect(0, shell.kHeaderHeight, shell.kWidth, shell.kTabHeight,
        Graphics::makeColor(17, 29, 36));

    scene.fillRoundRect(kTabInset, shell.kHeaderHeight + 8,
        shell.kWidth / 2 - (kTabInset * 2), shell.kTabHeight - 16, 8,
        favoritesSelected ? Graphics::makeColor(15, 127, 119)
                           : Graphics::makeColor(36, 53, 60));
    scene.fillRoundRect(shell.kWidth / 2 + kTabInset, shell.kHeaderHeight + 8,
        shell.kWidth / 2 - (kTabInset * 2), shell.kTabHeight - 16, 8,
        lightsSelected ? Graphics::makeColor(15, 127, 119)
                       : Graphics::makeColor(36, 53, 60));
    drawText(scene, 68, shell.kHeaderHeight + 27, 2, Graphics::Color::White, F("Favorites"));
    drawText(scene, shell.kWidth / 2 + 84, shell.kHeaderHeight + 27,
        2, Graphics::Color::White, F("Lights"));

    const int16_t bodyHeight = shell.kHeight - contentY;
    scene.fillRoundRect(kBodyInset, contentY + 22,
        shell.kWidth - (kBodyInset * 2), bodyHeight - 46, 14,
        Graphics::makeColor(18, 31, 38));

    if (favoritesSelected) {
        drawText(scene, 56, contentY + 118, 3, Graphics::makeColor(142, 211, 202),
            F("No favorites yet"));
        drawText(scene, 50, contentY + 178, 2, Graphics::Color::White,
            F("Controller discovery is coming next."));
        drawText(scene, 66, contentY + 212, 2, Graphics::Color::White,
            F("Saved favorites will appear here."));
    } else {
        drawText(scene, 94, contentY + 118, 3, Graphics::makeColor(142, 211, 202),
            F("No lights yet"));
        drawText(scene, 52, contentY + 178, 2, Graphics::Color::White,
            F("Controller and light selection"));
        drawText(scene, 72, contentY + 212, 2, Graphics::Color::White,
            F("will be added in a later step."));
    }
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

bool copySceneToFrame()
{
    Graphics::Location row{};
    row.dest = Graphics::Rect(0, 0, shell.kWidth, 1);
    for (uint16_t y = 0; y < shell.kHeight; ++y) {
        row.source = Graphics::Rect(0, y, shell.kWidth, 1);
        const size_t copied = frameImage->readPixels(
            row, Graphics::PixelFormat::RGB565, rowBuffer.get(), shell.kWidth);
        const size_t expected = static_cast<size_t>(shell.kWidth) * sizeof(uint16_t);
        if (copied != expected) {
            ESP_LOGE(TAG, "Sming-Graphics copied %u bytes for a %u-byte row",
                static_cast<unsigned>(copied), static_cast<unsigned>(expected));
            return false;
        }
        memcpy(&frameBuffer[static_cast<size_t>(y) * shell.kWidth],
            rowBuffer.get(), expected);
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
    if (!ensureFrameBuffers(shell.kWidth, shell.kHeight)) {
        drawInProgress = false;
        return false;
    }

    Graphics::SceneObject scene(Graphics::Size(shell.kWidth, shell.kHeight), F("PanelShell"));
    composeScene(scene);
    if (!renderSceneToCompletion(scene) || !copySceneToFrame()) {
        drawInProgress = false;
        return false;
    }

    const size_t frameBytes = static_cast<size_t>(shell.kWidth) * shell.kHeight *
        sizeof(uint16_t);
    const esp_err_t flushResult = display_driver_flush(
        driver, 0, 0, shell.kWidth - 1, shell.kHeight - 1,
        frameBuffer.get(), frameBytes);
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
