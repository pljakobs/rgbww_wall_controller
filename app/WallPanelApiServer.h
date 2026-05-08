#pragma once

#include <SmingCore.h>

class WallPanelApiServer : public HttpServer {
public:
    void start(uint16_t port = 80);

private:
    void initRoutes();
    void setCorsHeaders(HttpResponse& response);
    void onPing(HttpRequest& request, HttpResponse& response);
    void onInfo(HttpRequest& request, HttpResponse& response);
    void onScreenshot(HttpRequest& request, HttpResponse& response);

    bool initialized_ = false;
    bool running_ = false;
};
