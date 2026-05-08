#include "NetworkUiBinder.h"

#include <esp_log.h>
#include <vector>

#include "AppPolicy.h"
#include "ControllerSyncService.h"
#include "ui/screens/NetworkInfoScreen.h"

static const char* BINDER_TAG = "NetUiBinder";

namespace lightinator {

static std::vector<ui::screens::NetworkInfoScreen::Neighbour>
collect_neighbours_snapshot(AppWIFI& wifi)
{
    std::vector<ui::screens::NetworkInfoScreen::Neighbour> neighbours;
    for (const auto& n : wifi.visibleNeighbours()) {
        neighbours.push_back({n.name, n.ip});
    }
    return neighbours;
}

static void push_network_state(ui::AppUi& ui, AppWIFI& wifi)
{
    ui.setNetworkInfo(wifi.isConnected(), wifi.ipAddress(), wifi.netmask(), wifi.gateway());

    ui.setNeighbours(collect_neighbours_snapshot(wifi));
}

void NetworkUiBinder::bind()
{
    wifi_.setStatusCallback([this](const String& message) {
        ESP_LOGI(BINDER_TAG, "WiFi: %s", message.c_str());
        if (wifiFlow_) {
            wifiFlow_->onStatusMessage(message);
        }
    });

    wifi_.setScanCompletedCallback([this](const BssList& list) {
        if (wifiFlow_) {
            wifiFlow_->onScanCompleted(list);
        }
    });

    wifi_.setConnectedCallback([this]() {
        runtime_.runOnUiThread([this]() { push_network_state(ui_, wifi_); });
        if (controllerSync_) {
            controllerSync_->onConnectivityChanged();
        }
        if (wifiFlow_) {
            wifiFlow_->onWifiConnected();
        }
    });

    wifi_.setStationDisconnectedCallback([this]() {
        runtime_.runOnUiThread([this]() { push_network_state(ui_, wifi_); });
        if (controllerSync_) {
            controllerSync_->onConnectivityChanged();
        }
        if (wifiFlow_) {
            wifiFlow_->onWifiDisconnected();
        }
    });

    // Coalesce mDNS burst updates: arm a 300 ms one-shot timer on each change;
    // successive arrivals within the window just restart it.
    wifi_.setNeighboursChangedCallback([this]() {
        neighbourDebounce_.initializeMs<policy::kNetworkNeighboursDebounceMs>(
            [](void* self) { static_cast<NetworkUiBinder*>(self)->pushNeighboursOnUiThread(); },
            this).start(true);
    });
}

void NetworkUiBinder::syncState()
{
    push_network_state(ui_, wifi_);
}

void NetworkUiBinder::pushNeighboursOnUiThread()
{
    // Build a snapshot before touching LVGL to keep lock-holding work small.
    // This reduces contention and avoids doing dynamic container work while
    // the UI mutex is held in a callback-driven networking path.
    auto neighbours = collect_neighbours_snapshot(wifi_);
    runtime_.runOnUiThread([this, neighbours = std::move(neighbours)]() {
        ui_.setNeighbours(neighbours);
    });

    // Keep discovery-driven sync aligned with the same debounce window so
    // mDNS bursts don't repeatedly trigger expensive sync cycles.
    if (controllerSync_) {
        controllerSync_->onDiscoveryChanged();
    }
}

} // namespace lightinator
