#include "WallPanelApiServer.h"

#include <ArduinoJson.h>
#include <Data/Stream/DataSourceStream.h>
#include <SmingCore.h>

#include "WifiProvisioningPage.h"

extern "C" {
#include "display_driver_guition_4848s040/display_driver_guition_4848s040.h"
#include "esp_lcd_adapter/esp_lcd_adapter.h"
#include "esp_heap_caps.h"
}

namespace {
const char* kApiTag = "wall_panel_api";

#if defined(ARCH_ESP32)
const char* kSoc = "esp32";
#elif defined(ARCH_ESP8266)
const char* kSoc = "esp8266";
#else
const char* kSoc = "unknown";
#endif

#ifndef WEBAPP_VERSION
#define WEBAPP_VERSION "unknown"
#endif

#ifndef BUILD_TYPE
#define BUILD_TYPE "debug"
#endif

#ifndef fw_git_version
#define fw_git_version "unknown"
#endif

#ifndef fw_git_date
#define fw_git_date "unknown"
#endif

#ifndef SMING_VERSION
#define SMING_VERSION "unknown"
#endif

class Rgb565BmpStream : public IDataSourceStream {
public:
    Rgb565BmpStream(uint16_t* pixels, uint16_t width, uint16_t height)
        : pixels_(pixels), width_(width), height_(height)
    {
        rowStrideBytes_ = static_cast<size_t>(width_) * 3U;
        rowPaddingBytes_ = (4U - (rowStrideBytes_ & 3U)) & 3U;
        pixelBytes_ = (rowStrideBytes_ + rowPaddingBytes_) * static_cast<size_t>(height_);
        totalBytes_ = kBmpHeaderSize + pixelBytes_;
    }

    ~Rgb565BmpStream() override
    {
        if (pixels_ != nullptr) {
            free(pixels_);
        }
    }

    StreamType getStreamType() const override
    {
        return eSST_User;
    }

    bool isFinished() override
    {
        return position_ >= totalBytes_;
    }

    int available() override
    {
        const size_t remaining = (position_ < totalBytes_) ? (totalBytes_ - position_) : 0;
        return (remaining > static_cast<size_t>(INT_MAX)) ? INT_MAX : static_cast<int>(remaining);
    }

    uint16_t readMemoryBlock(char* data, int bufSize) override
    {
        if (data == nullptr || bufSize <= 0 || isFinished()) {
            return 0;
        }

        const size_t maxBytes = static_cast<size_t>(bufSize);
        size_t written = 0;
        while (written < maxBytes && position_ < totalBytes_) {
            if (position_ < kBmpHeaderSize) {
                data[written++] = static_cast<char>(headerByte(position_++));
                continue;
            }

            const size_t pixelOffset = position_ - kBmpHeaderSize;
            const size_t rowSpan = rowStrideBytes_ + rowPaddingBytes_;
            const size_t rowIndex = pixelOffset / rowSpan;
            const size_t rowOffset = pixelOffset % rowSpan;

            if (rowOffset >= rowStrideBytes_) {
                data[written++] = 0;
                ++position_;
                continue;
            }

            const uint16_t sourceRow = static_cast<uint16_t>(height_ - 1U - rowIndex);
            const uint16_t sourceCol = static_cast<uint16_t>(rowOffset / 3U);
            const uint16_t pixel = pixels_[static_cast<size_t>(sourceRow) * width_ + sourceCol];

            uint8_t blue;
            uint8_t green;
            uint8_t red;
            rgb565ToBgr(pixel, blue, green, red);

            switch (rowOffset % 3U) {
            case 0:
                data[written++] = static_cast<char>(blue);
                break;
            case 1:
                data[written++] = static_cast<char>(green);
                break;
            default:
                data[written++] = static_cast<char>(red);
                break;
            }
            ++position_;
        }

        return static_cast<uint16_t>(written);
    }

private:
    static constexpr size_t kBmpHeaderSize = 54;

    static void rgb565ToBgr(uint16_t pixel, uint8_t& blue, uint8_t& green, uint8_t& red)
    {
        const uint8_t b5 = static_cast<uint8_t>(pixel & 0x1FU);
        const uint8_t g6 = static_cast<uint8_t>((pixel >> 5U) & 0x3FU);
        const uint8_t r5 = static_cast<uint8_t>((pixel >> 11U) & 0x1FU);
        blue = static_cast<uint8_t>((static_cast<uint16_t>(b5) * 255U + 15U) / 31U);
        green = static_cast<uint8_t>((static_cast<uint16_t>(g6) * 255U + 31U) / 63U);
        red = static_cast<uint8_t>((static_cast<uint16_t>(r5) * 255U + 15U) / 31U);
    }

    uint8_t headerByte(size_t offset) const
    {
        switch (offset) {
        case 0: return 'B';
        case 1: return 'M';
        case 2: return le32(totalBytes_, 0);
        case 3: return le32(totalBytes_, 1);
        case 4: return le32(totalBytes_, 2);
        case 5: return le32(totalBytes_, 3);
        case 10: return kBmpHeaderSize;
        case 14: return 40;
        case 18: return le32(width_, 0);
        case 19: return le32(width_, 1);
        case 20: return le32(width_, 2);
        case 21: return le32(width_, 3);
        case 22: return le32(height_, 0);
        case 23: return le32(height_, 1);
        case 24: return le32(height_, 2);
        case 25: return le32(height_, 3);
        case 26: return 1;
        case 28: return 24;
        case 34: return le32(pixelBytes_, 0);
        case 35: return le32(pixelBytes_, 1);
        case 36: return le32(pixelBytes_, 2);
        case 37: return le32(pixelBytes_, 3);
        case 38: return 0x13;
        case 39: return 0x0B;
        case 42: return 0x13;
        case 43: return 0x0B;
        default:
            return 0;
        }
    }

    static uint8_t le32(size_t value, unsigned shiftBytes)
    {
        return static_cast<uint8_t>((static_cast<uint32_t>(value) >> (shiftBytes * 8U)) & 0xFFU);
    }

    uint16_t* pixels_ = nullptr;
    uint16_t width_ = 0;
    uint16_t height_ = 0;
    size_t rowStrideBytes_ = 0;
    size_t rowPaddingBytes_ = 0;
    size_t pixelBytes_ = 0;
    size_t totalBytes_ = 0;
    size_t position_ = 0;
};

uint16_t* captureFramebufferSnapshot(uint16_t& width, uint16_t& height)
{
    display_driver_t* driver = esp_lcd_adapter_get_driver();
    if (driver == nullptr) {
        return nullptr;
    }

    const auto* config = display_driver_guition_4848s040_get_config(driver);
    if (config == nullptr) {
        return nullptr;
    }

    void* framebuffer = nullptr;
    if (display_driver_guition_4848s040_get_framebuffer(driver, &framebuffer) != ESP_OK || framebuffer == nullptr) {
        return nullptr;
    }

    width = config->base.width;
    height = config->base.height;
    const size_t bytes = static_cast<size_t>(width) * height * sizeof(uint16_t);

    auto* snapshot = static_cast<uint16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (snapshot == nullptr) {
        snapshot = static_cast<uint16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_8BIT));
    }
    if (snapshot == nullptr) {
        return nullptr;
    }

    memcpy(snapshot, framebuffer, bytes);
    return snapshot;
}

void addInfoFields(ArduinoJson::JsonObject obj)
{
    ArduinoJson::JsonObject device = obj.createNestedObject(F("device"));
    device[F("deviceid")] = system_get_chip_id();
#ifdef SOC
    device[F("soc")] = SOC;
#else
    device[F("soc")] = kSoc;
#endif

    ArduinoJson::JsonObject app = obj.createNestedObject(F("app"));
    app[F("webapp_version")] = WEBAPP_VERSION;
    app[F("git_version")] = fw_git_version;
    app[F("build_type")] = BUILD_TYPE;
    app[F("git_date")] = fw_git_date;

    ArduinoJson::JsonObject sming = obj.createNestedObject(F("sming"));
    sming[F("version")] = SMING_VERSION;
}
}

void WallPanelApiServer::start(uint16_t port)
{
    if(!initialized_) {
        initRoutes();
    }
    if(running_) {
        return;
    }

    listen(port);
    running_ = true;
    debug_i("%s listening on port %u", kApiTag, static_cast<unsigned>(port));
}

void WallPanelApiServer::setWifiConnectHandler(std::function<bool(const String&, const String&)> handler)
{
    wifiConnectHandler_ = std::move(handler);
}

void WallPanelApiServer::initRoutes()
{
    paths.set(F("/"), HttpPathDelegate(&WallPanelApiServer::onSetupPage, this));
    paths.set(F("/setup"), HttpPathDelegate(&WallPanelApiServer::onSetupPage, this));
    paths.set(F("/connect"), HttpPathDelegate(&WallPanelApiServer::onWifiConnect, this));
    paths.set(F("/ping"), HttpPathDelegate(&WallPanelApiServer::onPing, this));
    paths.set(F("/info"), HttpPathDelegate(&WallPanelApiServer::onInfo, this));
    paths.set(F("/screenshot"), HttpPathDelegate(&WallPanelApiServer::onScreenshot, this));
    paths.set(F("/screenshot.bmp"), HttpPathDelegate(&WallPanelApiServer::onScreenshot, this));
    initialized_ = true;
}

void WallPanelApiServer::setCorsHeaders(HttpResponse& response)
{
    response.setHeader(F("Access-Control-Allow-Origin"), F("*"));
    response.setHeader(F("Access-Control-Allow-Methods"), F("GET, POST, OPTIONS"));
    response.setHeader(F("Access-Control-Allow-Headers"), F("Content-Type"));
}

void WallPanelApiServer::onSetupPage(HttpRequest& request, HttpResponse& response)
{
    if(request.method == HTTP_OPTIONS) {
        response.code = HTTP_STATUS_NO_CONTENT;
        setCorsHeaders(response);
        response.sendString(String::nullstr);
        return;
    }
    if(request.method != HTTP_GET) {
        response.code = HTTP_STATUS_METHOD_NOT_ALLOWED;
        setCorsHeaders(response);
        response.sendString(F("Method not allowed"));
        return;
    }

    setCorsHeaders(response);
    response.setHeader(F("Cache-Control"), F("no-store"));
    response.setContentType(F("text/html; charset=utf-8"));
    response.code = HTTP_STATUS_OK;
    response.sendString(kWifiProvisioningPage);
}

void WallPanelApiServer::onWifiConnect(HttpRequest& request, HttpResponse& response)
{
    if(request.method == HTTP_OPTIONS) {
        response.code = HTTP_STATUS_NO_CONTENT;
        setCorsHeaders(response);
        response.sendString(String::nullstr);
        return;
    }
    if(request.method != HTTP_POST) {
        response.code = HTTP_STATUS_METHOD_NOT_ALLOWED;
        setCorsHeaders(response);
        response.sendString(F("Method not allowed"));
        return;
    }

    setCorsHeaders(response);
    response.setContentType(MIME_JSON);
    if(!WifiAccessPoint.isEnabled() || WifiStation.isConnected()) {
        response.code = HTTP_STATUS_FORBIDDEN;
        response.sendString(F("{\"ok\":false,\"error\":\"Wi-Fi setup is only available while the setup AP is active\"}"));
        return;
    }
    if(!wifiConnectHandler_) {
        response.code = HTTP_STATUS_SERVICE_UNAVAILABLE;
        response.sendString(F("{\"ok\":false,\"error\":\"Wi-Fi setup is unavailable\"}"));
        return;
    }

    const String body = request.getBody();
    DynamicJsonDocument doc(256);
    const auto parseError = deserializeJson(doc, body);
    if(parseError) {
        response.code = HTTP_STATUS_BAD_REQUEST;
        response.sendString(F("{\"ok\":false,\"error\":\"Invalid JSON body\"}"));
        return;
    }

    const char* ssidText = doc["ssid"] | "";
    const char* passwordText = doc["password"] | "";
    const String ssid(ssidText);
    const String password(passwordText);
    if(ssid.length() == 0 || ssid.length() > 32 || password.length() > 64) {
        response.code = HTTP_STATUS_BAD_REQUEST;
        response.sendString(F("{\"ok\":false,\"error\":\"SSID or password length is invalid\"}"));
        return;
    }

    if(!wifiConnectHandler_(ssid, password)) {
        response.code = HTTP_STATUS_INTERNAL_SERVER_ERROR;
        response.sendString(F("{\"ok\":false,\"error\":\"Could not start Wi-Fi connection\"}"));
        return;
    }

    response.code = HTTP_STATUS_OK;
    response.sendString(F("{\"ok\":true}"));
}

void WallPanelApiServer::onPing(HttpRequest& request, HttpResponse& response)
{
    if(request.method == HTTP_OPTIONS) {
        response.code = HTTP_STATUS_NO_CONTENT;
        setCorsHeaders(response);
        response.sendString(String::nullstr);
        return;
    }

    setCorsHeaders(response);
    response.code = HTTP_STATUS_OK;

    String body;
    body += F("{\"ok\":true,\"deviceid\":");
    body += String(system_get_chip_id());
    body += F(",\"uptime\":");
    body += String(millis());
    body += F("}");

    response.setContentType(MIME_JSON);
    response.sendString(body);
}

void WallPanelApiServer::onInfo(HttpRequest& request, HttpResponse& response)
{
    if(request.method == HTTP_OPTIONS) {
        response.code = HTTP_STATUS_NO_CONTENT;
        setCorsHeaders(response);
        response.sendString(String::nullstr);
        return;
    }

    setCorsHeaders(response);
    response.code = HTTP_STATUS_OK;

    DynamicJsonDocument doc(1536);
    ArduinoJson::JsonObject data = doc.to<ArduinoJson::JsonObject>();

    const bool isV2 = (request.getQueryParameter(F("V")) == "2") || (request.getQueryParameter(F("v")) == "2");
    if(isV2) {
        ::addInfoFields(data);

        ArduinoJson::JsonObject connection = data.createNestedObject(F("connection"));
        connection[F("connected")] = WifiStation.isConnected();
        if(WifiStation.isConnected()) {
            connection[F("ssid")] = WifiStation.getSSID();
            connection[F("dhcp")] = WifiStation.isEnabledDHCP();
            connection[F("ip")] = WifiStation.getIP().toString();
            connection[F("netmask")] = WifiStation.getNetworkMask().toString();
            connection[F("gateway")] = WifiStation.getNetworkGateway().toString();
            connection[F("mac")] = WifiStation.getMAC();
            connection[F("rssi")] = WifiStation.getRssi();
        }

        ArduinoJson::JsonObject runtime = data.createNestedObject(F("runtime"));
        runtime[F("uptime")] = millis();
        runtime[F("heap_free")] = system_get_free_heap_size();
    } else {
        data[F("deviceid")] = system_get_chip_id();
        data[F("git_version")] = fw_git_version;
        data[F("build_type")] = BUILD_TYPE;
        data[F("git_date")] = fw_git_date;
        data[F("webapp_version")] = WEBAPP_VERSION;
        data[F("sming")] = SMING_VERSION;
        data[F("uptime")] = millis();
        data[F("heap_free")] = system_get_free_heap_size();
#ifdef SOC
        data[F("soc")] = SOC;
#else
        data[F("soc")] = kSoc;
#endif

        ArduinoJson::JsonObject connection = data.createNestedObject(F("connection"));
        connection[F("connected")] = WifiStation.isConnected();
        connection[F("ssid")] = WifiStation.getSSID();
        connection[F("dhcp")] = WifiStation.isEnabledDHCP();
        connection[F("ip")] = WifiStation.getIP().toString();
        connection[F("netmask")] = WifiStation.getNetworkMask().toString();
        connection[F("gateway")] = WifiStation.getNetworkGateway().toString();
        connection[F("mac")] = WifiStation.getMAC();
    }

    String body;
    serializeJson(doc, body);
    response.setContentType(MIME_JSON);
    response.sendString(body);
}

void WallPanelApiServer::onScreenshot(HttpRequest& request, HttpResponse& response)
{
    if(request.method == HTTP_OPTIONS) {
        response.code = HTTP_STATUS_NO_CONTENT;
        setCorsHeaders(response);
        response.sendString(String::nullstr);
        return;
    }

    if(request.method != HTTP_GET) {
        response.code = HTTP_STATUS_METHOD_NOT_ALLOWED;
        setCorsHeaders(response);
        response.sendString(F("Method not allowed"));
        return;
    }

    uint16_t width = 0;
    uint16_t height = 0;
    auto* snapshot = captureFramebufferSnapshot(width, height);
    if (snapshot == nullptr || width == 0 || height == 0) {
        if (snapshot != nullptr) {
            free(snapshot);
        }
        response.code = HTTP_STATUS_INTERNAL_SERVER_ERROR;
        setCorsHeaders(response);
        response.setContentType(MIME_JSON);
        response.sendString(F("{\"ok\":false,\"error\":\"framebuffer unavailable\"}"));
        return;
    }

    auto* stream = new Rgb565BmpStream(snapshot, width, height);
    if (stream == nullptr) {
        free(snapshot);
        response.code = HTTP_STATUS_INTERNAL_SERVER_ERROR;
        setCorsHeaders(response);
        response.setContentType(MIME_JSON);
        response.sendString(F("{\"ok\":false,\"error\":\"stream allocation failed\"}"));
        return;
    }

    setCorsHeaders(response);
    response.code = HTTP_STATUS_OK;
    response.setHeader(F("Cache-Control"), F("no-store"));
    response.setHeader(F("Content-Disposition"), F("inline; filename=wallpanel-screenshot.bmp"));
    response.sendDataStream(stream, F("image/bmp"));
}
