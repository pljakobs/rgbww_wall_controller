#include "ui/UiStateStore.h"

namespace lightinator::ui {

static bool sameControllers(const std::vector<UiStateStore::ControllerViewModel>& a,
                            const std::vector<UiStateStore::ControllerViewModel>& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id ||
            a[i].name != b[i].name ||
            a[i].ip != b[i].ip ||
            a[i].online != b[i].online) {
            return false;
        }
    }
    return true;
}

static bool sameGroups(const std::vector<UiStateStore::GroupViewModel>& a,
                       const std::vector<UiStateStore::GroupViewModel>& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || a[i].name != b[i].name) {
            return false;
        }
    }
    return true;
}

static bool sameScenes(const std::vector<UiStateStore::SceneViewModel>& a,
                       const std::vector<UiStateStore::SceneViewModel>& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id ||
            a[i].name != b[i].name ||
            a[i].groupId != b[i].groupId) {
            return false;
        }
    }
    return true;
}

static bool samePresets(const std::vector<UiStateStore::PresetViewModel>& a,
                        const std::vector<UiStateStore::PresetViewModel>& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id ||
            a[i].name != b[i].name ||
            a[i].colorHex != b[i].colorHex ||
            a[i].favorite != b[i].favorite) {
            return false;
        }
    }
    return true;
}

bool UiStateStore::setNetworkInfo(bool connected, const String& ip, const String& netmask, const String& gateway)
{
    if (wifiConnected_ == connected &&
        ipAddress_ == ip &&
        netmask_ == netmask &&
        gateway_ == gateway) {
        return false;
    }
    wifiConnected_ = connected;
    ipAddress_ = ip;
    netmask_ = netmask;
    gateway_ = gateway;
    return true;
}

bool UiStateStore::setNeighbours(const std::vector<screens::NetworkInfoScreen::Neighbour>& neighbours)
{
    if (neighbours_.size() == neighbours.size()) {
        bool same = true;
        for (size_t i = 0; i < neighbours.size(); ++i) {
            if (neighbours_[i].name != neighbours[i].name ||
                neighbours_[i].ip != neighbours[i].ip) {
                same = false;
                break;
            }
        }
        if (same) {
            return false;
        }
    }
    neighbours_ = neighbours;
    return true;
}

bool UiStateStore::setControllers(const std::vector<ControllerViewModel>& controllers)
{
    if (sameControllers(controllers_, controllers)) {
        return false;
    }
    controllers_ = controllers;
    return true;
}

bool UiStateStore::setSelectedControllerId(const String& selectedControllerId)
{
    if (selectedControllerId_ == selectedControllerId) {
        return false;
    }
    selectedControllerId_ = selectedControllerId;
    return true;
}

bool UiStateStore::setGroups(const std::vector<GroupViewModel>& groups)
{
    if (sameGroups(groups_, groups)) {
        return false;
    }
    groups_ = groups;
    return true;
}

bool UiStateStore::setScenes(const std::vector<SceneViewModel>& scenes)
{
    if (sameScenes(scenes_, scenes)) {
        return false;
    }
    scenes_ = scenes;
    return true;
}

bool UiStateStore::setPresets(const std::vector<PresetViewModel>& presets)
{
    if (samePresets(presets_, presets)) {
        return false;
    }
    presets_ = presets;
    return true;
}

bool UiStateStore::setSyncState(bool inProgress, bool succeeded, const String& lastError, bool activeControllerOnline)
{
    if (syncInProgress_ == inProgress &&
        lastSyncSucceeded_ == succeeded &&
        lastSyncError_ == lastError &&
        activeControllerOnline_ == activeControllerOnline) {
        return false;
    }

    syncInProgress_ = inProgress;
    lastSyncSucceeded_ = succeeded;
    lastSyncError_ = lastError;
    activeControllerOnline_ = activeControllerOnline;
    return true;
}

} // namespace lightinator::ui
