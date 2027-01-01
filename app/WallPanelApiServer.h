#pragma once

#include <functional>
#include <SmingCore.h>

class WallPanelApiServer : public HttpServer {
public:
    void start(uint16_t port = 80);
    void setWifiConnectHandler(std::function<bool(const String&, const String&)> handler);

private:
    void initRoutes();
    void setCorsHeaders(HttpResponse& response);
    void onSetupPage(HttpRequest& request, HttpResponse& response);
    void onWifiConnect(HttpRequest& request, HttpResponse& response);
    void onPing(HttpRequest& request, HttpResponse& response);
    void onInfo(HttpRequest& request, HttpResponse& response);
    void onScreenshot(HttpRequest& request, HttpResponse& response);

    bool initialized_ = false;
    bool running_ = false;
    std::function<bool(const String&, const String&)> wifiConnectHandler_;
};
