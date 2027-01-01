#pragma once

#include <Network/HttpClient.h>

#include <deque>
#include <functional>
#include <memory>

namespace lightinator {

class ControllerApiClient {
public:
    enum class ErrorType {
        None,
        NotFound,
        RateLimited,
        Transport,
        HttpError,
    };

    struct Result {
        bool ok = false;
        int status = 0;
        String controllerId;
        String controllerIp;
        String endpoint;
        ErrorType errorType = ErrorType::None;
        String body;
        String errorMessage;
    };

    using Callback = std::function<void(Result&&)>;

    void getData(const String& controllerId, const String& controllerIp, Callback callback);
    void getInfo(const String& controllerId, const String& controllerIp, Callback callback);
    void postColor(const String& controllerId, const String& controllerIp, const String& jsonBody, Callback callback);

private:
    struct PendingRequest {
        String controllerId;
        String controllerIp;
        String endpoint;
        HttpMethod method = HTTP_GET;
        String body;
        bool allowInfoFallback = false;
        uint8_t attempts = 0;
        uint8_t maxAttempts = 3;
        Callback callback;
    };

    void enqueue(PendingRequest&& request);
    void sendNext();
    int onRequestComplete(HttpConnection& connection, bool success);
    Result buildResult(HttpConnection& connection, bool success, const PendingRequest& request);
    bool shouldRetry(const Result& result, const PendingRequest& request) const;
    String makeUrl(const String& controllerIp, const String& endpoint) const;

    HttpClient httpClient_;
    std::deque<PendingRequest> queue_;
    std::unique_ptr<PendingRequest> active_;
};

} // namespace lightinator