#pragma once

#include "ui/AppUi.h"
#include "networking.h"
#include "ui/WifiConfigFlow.h"
#include "UiRuntimeService.h"

namespace lightinator {

class ControllerSyncService;

// Encapsulates all AppWIFI -> AppUi callback registration.
// Keeps networking concerns out of the application entrypoint.
class NetworkUiBinder {
public:
    NetworkUiBinder(ui::AppUi& ui, AppWIFI& wifi, ui::WifiConfigFlow* wifiFlow,
                    UiRuntimeService& runtime, ControllerSyncService* controllerSync = nullptr)
        : ui_(ui), wifi_(wifi), wifiFlow_(wifiFlow), runtime_(runtime), controllerSync_(controllerSync) {}

    void bind();
    void syncState();

private:
    void pushNeighboursOnUiThread();

    ui::AppUi&         ui_;
    AppWIFI&           wifi_;
    ui::WifiConfigFlow* wifiFlow_;
    UiRuntimeService&  runtime_;
    ControllerSyncService* controllerSync_ = nullptr;
    SimpleTimer        neighbourDebounce_;
};

} // namespace lightinator
