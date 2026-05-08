#pragma once

#include <vector>
#include <WString.h>

#include "ui/screens/NetworkInfoScreen.h"

namespace lightinator::ui {

// Holds all canonical UI-facing state.
// No LVGL calls. Services write here; presenters read from here.
class UiStateStore {
public:
    struct ControllerViewModel {
        String id;
        String name;
        String ip;
        bool online = false;
    };

    struct GroupViewModel {
        String id;
        String name;
    };

    struct SceneViewModel {
        String id;
        String name;
        String groupId;
    };

    struct PresetViewModel {
        String id;
        String name;
        String colorHex;
        bool favorite = false;
    };

    bool wifiConnected() const { return wifiConnected_; }
    const String& ipAddress() const { return ipAddress_; }
    const String& netmask() const { return netmask_; }
    const String& gateway() const { return gateway_; }
    const std::vector<screens::NetworkInfoScreen::Neighbour>& neighbours() const { return neighbours_; }
    const std::vector<ControllerViewModel>& controllers() const { return controllers_; }
    const String& selectedControllerId() const { return selectedControllerId_; }
    const std::vector<GroupViewModel>& groups() const { return groups_; }
    const std::vector<SceneViewModel>& scenes() const { return scenes_; }
    const std::vector<PresetViewModel>& presets() const { return presets_; }
    bool syncInProgress() const { return syncInProgress_; }
    bool lastSyncSucceeded() const { return lastSyncSucceeded_; }
    const String& lastSyncError() const { return lastSyncError_; }
    bool activeControllerOnline() const { return activeControllerOnline_; }

    // Returns true if the value actually changed.
    bool setNetworkInfo(bool connected, const String& ip, const String& netmask, const String& gateway);
    bool setNeighbours(const std::vector<screens::NetworkInfoScreen::Neighbour>& neighbours);
    bool setControllers(const std::vector<ControllerViewModel>& controllers);
    bool setSelectedControllerId(const String& selectedControllerId);
    bool setGroups(const std::vector<GroupViewModel>& groups);
    bool setScenes(const std::vector<SceneViewModel>& scenes);
    bool setPresets(const std::vector<PresetViewModel>& presets);
    bool setSyncState(bool inProgress, bool succeeded, const String& lastError, bool activeControllerOnline);

private:
    bool wifiConnected_ = false;
    String ipAddress_;
    String netmask_;
    String gateway_;
    std::vector<screens::NetworkInfoScreen::Neighbour> neighbours_;
    std::vector<ControllerViewModel> controllers_;
    String selectedControllerId_;
    std::vector<GroupViewModel> groups_;
    std::vector<SceneViewModel> scenes_;
    std::vector<PresetViewModel> presets_;
    bool syncInProgress_ = false;
    bool lastSyncSucceeded_ = false;
    String lastSyncError_;
    bool activeControllerOnline_ = false;
};

} // namespace lightinator::ui
