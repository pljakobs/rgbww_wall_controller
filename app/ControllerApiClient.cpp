#include "ControllerApiClient.h"

#include <Data/Stream/LimitedMemoryStream.h>

namespace {
constexpr size_t kMaxResponseBytes = 24576;
}

namespace lightinator {

void ControllerApiClient::getData(const String& controllerId, const String& controllerIp, Callback callback)
{
    PendingRequest request;
    request.controllerId = controllerId;
    request.controllerIp = controllerIp;
    request.endpoint = F("/data");
    request.method = HTTP_GET;
    request.callback = std::move(callback);
    enqueue(std::move(request));
}

void ControllerApiClient::getInfo(const String& controllerId, const String& controllerIp, Callback callback)
{
    PendingRequest request;
    request.controllerId = controllerId;
    request.controllerIp = controllerIp;
    request.endpoint = "/info?v=2";
    request.method = HTTP_GET;
    request.allowInfoFallback = true;
    request.callback = std::move(callback);
    enqueue(std::move(request));
}

void ControllerApiClient::postColor(const String& controllerId, const String& controllerIp,
                                    const String& jsonBody, Callback callback)
{
    PendingRequest request;
    request.controllerId = controllerId;
    request.controllerIp = controllerIp;
    request.endpoint = "/color";
    request.method = HTTP_POST;
    request.body = jsonBody;
    request.callback = std::move(callback);
    enqueue(std::move(request));
}

void ControllerApiClient::enqueue(PendingRequest&& request)
{
    queue_.push_back(std::move(request));
    sendNext();
}

void ControllerApiClient::sendNext()
{
    if (active_ || queue_.empty()) {
        return;
    }

    active_ = std::make_unique<PendingRequest>(std::move(queue_.front()));
    queue_.pop_front();

    auto* request = httpClient_.createRequest(makeUrl(active_->controllerIp, active_->endpoint));
    request->setMethod(active_->method)
        ->setHeader(String("Accept"), String("application/json"))
        ->setHeader(String("Cache-Control"), String("no-cache"))
        ->setResponseStream(new LimitedMemoryStream(kMaxResponseBytes))
        ->onRequestComplete(RequestCompletedDelegate(&ControllerApiClient::onRequestComplete, this));

    if (active_->method == HTTP_POST) {
        // Avoid flash-backed string helpers here: on ESP32-S3 this can trip
        // FakePgmSpace alignment asserts while serializing request headers.
        request->setHeader(String("Content-Type"), String("application/json"));
        request->setBody(active_->body);
    }

    if (!httpClient_.send(request)) {
        Result result;
        result.controllerId = active_->controllerId;
        result.controllerIp = active_->controllerIp;
        result.endpoint = active_->endpoint;
        result.errorType = ErrorType::Transport;
        result.errorMessage = F("Failed to queue HTTP request");
        auto callback = std::move(active_->callback);
        active_.reset();
        if (callback) {
            callback(std::move(result));
        }
        sendNext();
    }
}

int ControllerApiClient::onRequestComplete(HttpConnection& connection, bool success)
{
    if (!active_) {
        return 0;
    }

    PendingRequest request = std::move(*active_);
    active_.reset();

    Result result = buildResult(connection, success, request);
    const bool retry = shouldRetry(result, request);
    const bool doInfoFallback = request.allowInfoFallback &&
                                result.status == static_cast<int>(HTTP_STATUS_NOT_FOUND) &&
                                request.endpoint == "/info?v=2";

    if (doInfoFallback) {
        request.endpoint = "/info";
        request.allowInfoFallback = false;
        queue_.push_front(std::move(request));
        sendNext();
        return 0;
    }

    if (retry && request.attempts + 1 < request.maxAttempts) {
        ++request.attempts;
        queue_.push_front(std::move(request));
        sendNext();
        return 0;
    }

    if (request.callback) {
        request.callback(std::move(result));
    }
    sendNext();
    return 0;
}

ControllerApiClient::Result ControllerApiClient::buildResult(HttpConnection& connection, bool success,
                                                             const PendingRequest& request)
{
    Result result;
    result.controllerId = request.controllerId;
    result.controllerIp = request.controllerIp;
    result.endpoint = request.endpoint;

    auto* response = connection.getResponse();
    if (response != nullptr) {
        result.status = static_cast<int>(response->code);
        result.body = response->getBody();
    }

    result.ok = success && response != nullptr && response->isSuccess();
    if (result.ok) {
        result.errorType = ErrorType::None;
        return result;
    }

    if (result.status == static_cast<int>(HTTP_STATUS_NOT_FOUND)) {
        result.errorType = ErrorType::NotFound;
        result.errorMessage = F("Endpoint not found");
    } else if (result.status == static_cast<int>(HTTP_STATUS_TOO_MANY_REQUESTS)) {
        result.errorType = ErrorType::RateLimited;
        result.errorMessage = F("Rate limited");
    } else if (result.status >= static_cast<int>(HTTP_STATUS_BAD_REQUEST)) {
        result.errorType = ErrorType::HttpError;
        result.errorMessage = String(F("HTTP error ")) + String(result.status);
    } else {
        result.errorType = ErrorType::Transport;
        result.errorMessage = F("Transport error");
    }

    return result;
}

bool ControllerApiClient::shouldRetry(const Result& result, const PendingRequest& request) const
{
    if (result.ok) {
        return false;
    }

    if (request.allowInfoFallback && result.status == static_cast<int>(HTTP_STATUS_NOT_FOUND) &&
        request.endpoint == "/info?v=2") {
        return false;
    }

    return result.errorType == ErrorType::Transport || result.errorType == ErrorType::RateLimited;
}

String ControllerApiClient::makeUrl(const String& controllerIp, const String& endpoint) const
{
    String url("http://");
    url += controllerIp;
    url += endpoint;
    return url;
}

} // namespace lightinator

/*
Backtrace Decode
  #00 PC=0x4037588e SP=0x3fcb4e90  (panic_abort at /opt/esp-idf-5.2/components/esp_system/panic.c:466)
  #01 PC=0x4037d66d SP=0x3fcb4eb0  (esp_system_abort at /opt/esp-idf-5.2/components/esp_system/port/esp_system_chip.c:93)
  #02 PC=0x403844cd SP=0x3fcb4ed0  (__assert_func at /opt/esp-idf-5.2/components/newlib/assert.c:81)
  #03 PC=0x4203af43 SP=0x3fcb4ff0  (memcpy_aligned at /opt/sming/Sming/Wiring/FakePgmSpace.cpp:21)
  #04 PC=0x4203a159 SP=0x3fcb5010  (String::copy(__FlashStringHelper const*, unsigned int) at /opt/sming/Sming/Wiring/WString.cpp:260)
  #05 PC=0x4203a1a2 SP=0x3fcb5030  (String::setString(__FlashStringHelper const*) at /opt/sming/Sming/Wiring/WString.cpp:117)
  #06 PC=0x4204fb67 SP=0x3fcb5050  (HttpClientConnection::sendRequestHeaders(HttpRequest*) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #07 PC=0x4204ff86 SP=0x3fcb50e0  (HttpClientConnection::onReadyToSendData(TcpConnectionEvent) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #08 PC=0x42050dae SP=0x3fcb5150  (TcpConnection::trySend(TcpConnectionEvent) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #09 PC=0x42050e29 SP=0x3fcb5170  (TcpConnection::onConnected(signed char) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #10 PC=0x420519a1 SP=0x3fcb5190  (TcpClient::onConnected(signed char) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #11 PC=0x4204f26b SP=0x3fcb51b0  (HttpClientConnection::onConnected(signed char) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #12 PC=0x42051302 SP=0x3fcb51d0  (TcpConnection::internalOnConnected(signed char) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #13 PC=0x4205137a SP=0x3fcb5220  (TcpConnection::internalConnect(IpAddress, unsigned short)::{lambda(void*, tcp_pcb*, signed char)#1}::_FUN(void*, tcp_pcb*, signed char) at /opt/sming/Sming/Core/Data/Packet.h:70)
  #14 PC=0x4202f21a SP=0x3fcb5240  (tcp_process at /opt/esp-idf-5.2/components/lwip/lwip/src/core/tcp_in.c:916 | tcp_input at /opt/esp-idf-5.2/components/lwip/lwip/src/core/tcp_in.c:449)
  #15 PC=0x42033bfe SP=0x3fcb5280  (ip4_input at /opt/esp-idf-5.2/components/lwip/lwip/src/core/ipv4/ip4.c:752)
  #16 PC=0x4203793e SP=0x3fcb52b0  (ethernet_input at /opt/esp-idf-5.2/components/lwip/lwip/src/netif/ethernet.c:186)
  #17 PC=0x420ca112 SP=0x3fcb52d0  (tcpip_thread_handle_msg at /opt/esp-idf-5.2/components/lwip/lwip/src/api/tcpip.c:174 | tcpip_thread at /opt/esp-idf-5.2/components/lwip/lwip/src/api/tcpip.c:148)
  #18 PC=0x4037e371 SP=0x3fcb5300  (vPortTaskWrapper at /opt/esp-idf-5.2/components/freertos/FreeRTOS-Kernel/portable/xtensa/port.c:134)

*/