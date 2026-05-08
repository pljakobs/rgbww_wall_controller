#pragma once

#include <ArduinoJson.h>
#include <WString.h>

#include <vector>

#include <app-data.h>

#include "ControllerApiClient.h"
#include "UiRuntimeService.h"
#include "networking.h"
#include "ui/AppUi.h"

namespace lightinator {

class ControllerSyncService {
public:
    ControllerSyncService(AppData& data, AppWIFI& wifi, ui::AppUi& ui, UiRuntimeService& runtime);

    void start();
    void onConnectivityChanged();
    void onDiscoveryChanged();
    void requestControllerSelection(const String& controllerId);
    void requestPresetApply(const String& presetId);

private:
    struct ControllerRecord {
        String id;
        String name;
        String ip;
        bool online = false;
    };

    struct GroupRecord {
        String id;
        String name;
        int32_t ts = 0;
        String icon;
        std::vector<String> controllerIds;
    };

    struct SceneRecord {
        String id;
        String name;
        String groupId;
        int32_t ts = 0;
        bool favorite = false;
        String icon;
    };

    struct PresetColor {
        enum class Kind {
            None,
            Hsv,
            Hsvct,
            Raw,
            PresetRef,
        };

        Kind kind = Kind::None;
        double h = 0;
        double s = 0;
        double v = 0;
        uint16_t ct = 0;
        uint16_t r = 0;
        uint16_t g = 0;
        uint16_t b = 0;
        uint16_t ww = 0;
        uint16_t cw = 0;
        String presetId;
    };

    struct PresetRecord {
        String id;
        String name;
        int32_t ts = 0;
        bool favorite = false;
        String icon;
        PresetColor color;
        String colorHex;
    };

    struct SyncSnapshot {
        std::vector<GroupRecord> groups;
        std::vector<SceneRecord> scenes;
        std::vector<PresetRecord> presets;
    };

    void publishControllerState();
    void maybeStartSync();
    void startSyncForTarget(const ControllerRecord& controller);
    void handleDataResult(ControllerApiClient::Result&& result);
    bool parseDataSnapshot(const String& body, SyncSnapshot& snapshot, String& errorMessage) const;
    bool parseColor(JsonVariantConst colorVariant, PresetColor& color) const;
    String colorToHex(const PresetColor& color) const;
    std::vector<ControllerRecord> collectControllers() const;
    const ControllerRecord* chooseSyncTarget(const std::vector<ControllerRecord>& controllers) const;
    void publishSyncSnapshot(const SyncSnapshot& snapshot, const String& selectedControllerId);
    bool persistSnapshot(const SyncSnapshot& snapshot, const std::vector<ControllerRecord>& controllers,
                         const String& selectedControllerId);
    bool buildColorPayload(const PresetColor& color, String& payload) const;
    void updateSyncUiState();

    AppData& data_;
    AppWIFI& wifi_;
    ui::AppUi& ui_;
    UiRuntimeService& runtime_;
    ControllerApiClient apiClient_;
    String persistedSelectedControllerId_;
    String lastSuccessfulControllerId_;
    String pendingControllerId_;
    String requestedControllerId_;
    String syncedControllerId_;
    std::vector<PresetRecord> syncedPresets_;
    bool syncInProgress_ = false;
    bool lastSyncSucceeded_ = false;
    String lastSyncError_;
    bool started_ = false;
};

} // namespace lightinator