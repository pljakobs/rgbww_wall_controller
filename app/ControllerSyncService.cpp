#include "ControllerSyncService.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstring>
#include <cstdio>

namespace {

String controllerIdToString(uint32_t id)
{
    return String(static_cast<unsigned long>(id));
}

bool parseJsonArray(const JsonVariantConst& variant)
{
    return variant.is<JsonArrayConst>();
}

} // namespace

namespace lightinator {

ControllerSyncService::ControllerSyncService(AppData& data, AppWIFI& wifi, ui::AppUi& ui, UiRuntimeService& runtime)
    : data_(data), wifi_(wifi), ui_(ui), runtime_(runtime)
{
}

void ControllerSyncService::start()
{
    if (started_) {
        return;
    }
    started_ = true;

    AppData::Root root(data_);
    persistedSelectedControllerId_ = root.getSelectedControllerId();

    publishControllerState();
    maybeStartSync();
}

void ControllerSyncService::onConnectivityChanged()
{
    publishControllerState();
    maybeStartSync();
}

void ControllerSyncService::onDiscoveryChanged()
{
    publishControllerState();
    maybeStartSync();
}

void ControllerSyncService::requestControllerSelection(const String& controllerId)
{
    requestedControllerId_ = controllerId;
    lastSyncSucceeded_ = false;
    publishControllerState();
    maybeStartSync();
}

void ControllerSyncService::requestPresetApply(const String& presetId)
{
    if (!started_ || presetId.length() == 0 || syncInProgress_) {
        return;
    }

    const auto controllers = collectControllers();
    const auto* target = chooseSyncTarget(controllers);
    if (target == nullptr) {
        lastSyncSucceeded_ = false;
        lastSyncError_ = F("No online controller selected");
        updateSyncUiState();
        return;
    }

    if (syncedControllerId_ != target->id) {
        lastSyncSucceeded_ = false;
        lastSyncError_ = F("Presets are stale, sync controller first");
        updateSyncUiState();
        return;
    }

    const auto it = std::find_if(syncedPresets_.begin(), syncedPresets_.end(),
                                 [&presetId](const PresetRecord& preset) {
                                     return preset.id == presetId;
                                 });
    if (it == syncedPresets_.end()) {
        lastSyncSucceeded_ = false;
        lastSyncError_ = F("Preset not found");
        updateSyncUiState();
        return;
    }

    String payload;
    if (!buildColorPayload(it->color, payload)) {
        lastSyncSucceeded_ = false;
        lastSyncError_ = F("Preset cannot be applied");
        updateSyncUiState();
        return;
    }

    const ControllerRecord targetCopy = *target;
    syncInProgress_ = true;
    pendingControllerId_ = targetCopy.id;
    lastSyncError_ = String();
    updateSyncUiState();

    apiClient_.postColor(targetCopy.id, targetCopy.ip, payload,
        [this, targetCopy](ControllerApiClient::Result&& result) {
            syncInProgress_ = false;

            if (!result.ok) {
                lastSyncSucceeded_ = false;
                lastSyncError_ = result.errorMessage.length() != 0 ? result.errorMessage : F("Preset apply failed");
                pendingControllerId_ = String();
                updateSyncUiState();
                return;
            }

            lastSyncSucceeded_ = true;
            lastSyncError_ = String();
            startSyncForTarget(targetCopy);
        });
}

void ControllerSyncService::publishControllerState()
{
    const auto controllers = collectControllers();

    std::vector<ui::UiStateStore::ControllerViewModel> models;
    models.reserve(controllers.size());
    for (const auto& controller : controllers) {
        ui::UiStateStore::ControllerViewModel model;
        model.id = controller.id;
        model.name = controller.name;
        model.ip = controller.ip;
        model.online = controller.online;
        models.push_back(std::move(model));
    }

    String selectedControllerId = requestedControllerId_.length() != 0
        ? requestedControllerId_
        : persistedSelectedControllerId_;
    if (selectedControllerId.length() == 0) {
        if (pendingControllerId_.length() != 0) {
            selectedControllerId = pendingControllerId_;
        } else if (lastSuccessfulControllerId_.length() != 0) {
            selectedControllerId = lastSuccessfulControllerId_;
        }
    }

    const auto* target = chooseSyncTarget(controllers);
    const bool activeControllerOnline = (target != nullptr);

    runtime_.runOnUiThread([this, models = std::move(models), selectedControllerId, activeControllerOnline]() {
        ui_.setControllers(models);
        ui_.setSelectedControllerId(selectedControllerId);
        ui_.setControllerSyncState(syncInProgress_, lastSyncSucceeded_, lastSyncError_, activeControllerOnline);
    });
}

void ControllerSyncService::maybeStartSync()
{
    if (!started_ || !wifi_.isConnected() || syncInProgress_) {
        updateSyncUiState();
        return;
    }

    const auto controllers = collectControllers();
    const auto* target = chooseSyncTarget(controllers);
    if (target == nullptr) {
        updateSyncUiState();
        return;
    }

    if (requestedControllerId_.length() == 0 && lastSyncSucceeded_ && lastSuccessfulControllerId_ == target->id) {
        updateSyncUiState();
        return;
    }

    startSyncForTarget(*target);
}

void ControllerSyncService::startSyncForTarget(const ControllerRecord& controller)
{
    syncInProgress_ = true;
    pendingControllerId_ = controller.id;
    lastSyncError_ = String();
    updateSyncUiState();

    apiClient_.getData(controller.id, controller.ip,
        [this](ControllerApiClient::Result&& result) {
            handleDataResult(std::move(result));
        });
}

void ControllerSyncService::handleDataResult(ControllerApiClient::Result&& result)
{
    syncInProgress_ = false;

    if (!result.ok) {
        lastSyncSucceeded_ = false;
        lastSyncError_ = result.errorMessage.length() != 0 ? result.errorMessage : F("Controller sync failed");
        pendingControllerId_ = String();
        updateSyncUiState();
        return;
    }

    SyncSnapshot snapshot;
    String parseError;
    if (!parseDataSnapshot(result.body, snapshot, parseError)) {
        lastSyncSucceeded_ = false;
        lastSyncError_ = parseError.length() != 0 ? parseError : F("Invalid /data payload");
        pendingControllerId_ = String();
        updateSyncUiState();
        return;
    }

    const auto controllers = collectControllers();
    if (!persistSnapshot(snapshot, controllers, result.controllerId)) {
        lastSyncSucceeded_ = false;
        lastSyncError_ = F("Failed to persist controller snapshot");
        pendingControllerId_ = String();
        updateSyncUiState();
        return;
    }

    persistedSelectedControllerId_ = result.controllerId;
    requestedControllerId_ = String();
    lastSuccessfulControllerId_ = result.controllerId;
    syncedControllerId_ = result.controllerId;
    syncedPresets_ = snapshot.presets;
    lastSyncSucceeded_ = true;
    lastSyncError_ = String();
    pendingControllerId_ = String();

    publishSyncSnapshot(snapshot, result.controllerId);
    publishControllerState();
}

bool ControllerSyncService::parseDataSnapshot(const String& body, SyncSnapshot& snapshot, String& errorMessage) const
{
    DynamicJsonDocument doc(24576);
    const auto error = deserializeJson(doc, body);
    if (error) {
        errorMessage = String(F("Failed to parse /data JSON: ")) + error.c_str();
        return false;
    }

    const JsonObjectConst root = doc.as<JsonObjectConst>();

    const JsonVariantConst groupsVar = root[F("groups")];
    if (parseJsonArray(groupsVar)) {
        for (JsonObjectConst groupJson : groupsVar.as<JsonArrayConst>()) {
            GroupRecord group;
            group.id = groupJson[F("id")] | String();
            group.name = groupJson[F("name")] | String();
            group.ts = groupJson[F("ts")] | 0;
            group.icon = groupJson[F("icon")] | String(F("light_groups"));
            if (group.id.length() == 0 || group.name.length() == 0) {
                continue;
            }

            const JsonVariantConst controllerIdsVar = groupJson[F("controller_ids")];
            if (parseJsonArray(controllerIdsVar)) {
                for (JsonVariantConst controllerId : controllerIdsVar.as<JsonArrayConst>()) {
                    const String value = controllerId.as<String>();
                    if (value.length() != 0) {
                        group.controllerIds.push_back(value);
                    }
                }
            }

            snapshot.groups.push_back(std::move(group));
        }
    }

    const JsonVariantConst scenesVar = root[F("scenes")];
    if (parseJsonArray(scenesVar)) {
        for (JsonObjectConst sceneJson : scenesVar.as<JsonArrayConst>()) {
            SceneRecord scene;
            scene.id = sceneJson[F("id")] | String();
            scene.name = sceneJson[F("name")] | String();
            scene.groupId = sceneJson[F("group_id")] | String();
            scene.ts = sceneJson[F("ts")] | 0;
            scene.favorite = sceneJson[F("favorite")] | false;
            scene.icon = sceneJson[F("icon")] | String(F("scene"));
            if (scene.id.length() == 0 || scene.name.length() == 0) {
                continue;
            }
            snapshot.scenes.push_back(std::move(scene));
        }
    }

    const JsonVariantConst presetsVar = root[F("presets")];
    if (parseJsonArray(presetsVar)) {
        for (JsonObjectConst presetJson : presetsVar.as<JsonArrayConst>()) {
            PresetRecord preset;
            preset.id = presetJson[F("id")] | String();
            preset.name = presetJson[F("name")] | String();
            preset.ts = presetJson[F("ts")] | 0;
            preset.favorite = presetJson[F("favorite")] | false;
            preset.icon = presetJson[F("icon")] | String(F("palette"));
            if (preset.id.length() == 0 || preset.name.length() == 0) {
                continue;
            }

            parseColor(presetJson[F("color")], preset.color);
            preset.colorHex = colorToHex(preset.color);
            snapshot.presets.push_back(std::move(preset));
        }
    }

    return true;
}

bool ControllerSyncService::parseColor(JsonVariantConst colorVariant, PresetColor& color) const
{
    if (!colorVariant.is<JsonObjectConst>()) {
        return false;
    }

    const JsonObjectConst colorObject = colorVariant.as<JsonObjectConst>();

    if (colorObject[F("hsv")].is<JsonObjectConst>()) {
        const JsonObjectConst hsv = colorObject[F("hsv")].as<JsonObjectConst>();
        color.kind = hsv.containsKey(F("ct")) ? PresetColor::Kind::Hsvct : PresetColor::Kind::Hsv;
        color.h = hsv[F("h")] | 0.0;
        color.s = hsv[F("s")] | 0.0;
        color.v = hsv[F("v")] | 0.0;
        color.ct = hsv[F("ct")] | 0;
        return true;
    }

    if (colorObject[F("raw")].is<JsonObjectConst>()) {
        const JsonObjectConst raw = colorObject[F("raw")].as<JsonObjectConst>();
        color.kind = PresetColor::Kind::Raw;
        color.r = raw[F("r")] | 0;
        color.g = raw[F("g")] | 0;
        color.b = raw[F("b")] | 0;
        color.ww = raw[F("ww")] | 0;
        color.cw = raw[F("cw")] | 0;
        return true;
    }

    if (colorObject[F("Preset")].is<JsonObjectConst>()) {
        const JsonObjectConst preset = colorObject[F("Preset")].as<JsonObjectConst>();
        color.kind = PresetColor::Kind::PresetRef;
        color.presetId = preset[F("id")] | String();
        return color.presetId.length() != 0;
    }

    if (colorObject.containsKey(F("id"))) {
        color.kind = PresetColor::Kind::PresetRef;
        color.presetId = colorObject[F("id")] | String();
        return color.presetId.length() != 0;
    }

    if (colorObject.containsKey(F("h")) || colorObject.containsKey(F("s")) || colorObject.containsKey(F("v"))) {
        color.kind = colorObject.containsKey(F("ct")) ? PresetColor::Kind::Hsvct : PresetColor::Kind::Hsv;
        color.h = colorObject[F("h")] | 0.0;
        color.s = colorObject[F("s")] | 0.0;
        color.v = colorObject[F("v")] | 0.0;
        color.ct = colorObject[F("ct")] | 0;
        return true;
    }

    if (colorObject.containsKey(F("r")) || colorObject.containsKey(F("g")) || colorObject.containsKey(F("b"))) {
        color.kind = PresetColor::Kind::Raw;
        color.r = colorObject[F("r")] | 0;
        color.g = colorObject[F("g")] | 0;
        color.b = colorObject[F("b")] | 0;
        color.ww = colorObject[F("ww")] | 0;
        color.cw = colorObject[F("cw")] | 0;
        return true;
    }

    return false;
}

String ControllerSyncService::colorToHex(const PresetColor& color) const
{
    uint8_t red = 0;
    uint8_t green = 0;
    uint8_t blue = 0;

    switch (color.kind) {
    case PresetColor::Kind::Hsv:
    case PresetColor::Kind::Hsvct: {
        const lv_color_t lvColor = lv_color_hsv_to_rgb(static_cast<uint16_t>(color.h),
                                                       static_cast<uint8_t>(color.s),
                                                       static_cast<uint8_t>(color.v));
        const uint32_t value = lv_color_to32(lvColor);
        red = static_cast<uint8_t>((value >> 16U) & 0xFFU);
        green = static_cast<uint8_t>((value >> 8U) & 0xFFU);
        blue = static_cast<uint8_t>(value & 0xFFU);
        break;
    }
    case PresetColor::Kind::Raw:
        red = static_cast<uint8_t>(std::min<uint16_t>(255, color.r / 4 + (color.ww + color.cw) / 8));
        green = static_cast<uint8_t>(std::min<uint16_t>(255, color.g / 4 + (color.ww + color.cw) / 8));
        blue = static_cast<uint8_t>(std::min<uint16_t>(255, color.b / 4 + (color.ww + color.cw) / 8));
        break;
    case PresetColor::Kind::PresetRef:
    case PresetColor::Kind::None:
    default:
        break;
    }

    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X", red, green, blue);
    return String(buffer);
}

std::vector<ControllerSyncService::ControllerRecord> ControllerSyncService::collectControllers() const
{
    std::vector<ControllerRecord> controllers;
    for (const auto& entry : wifi_.controllers().entries()) {
        if (entry.hostType == Controllers::HostType::WALLPANEL) {
            continue;
        }

        ControllerRecord controller;
        controller.id = controllerIdToString(entry.id);
        controller.name = entry.name;
        controller.ip = entry.ip;
        controller.online = entry.online && entry.ip.length() != 0;
        if (controller.id.length() == 0) {
            continue;
        }
        controllers.push_back(std::move(controller));
    }

    std::sort(controllers.begin(), controllers.end(), [](const ControllerRecord& a, const ControllerRecord& b) {
        if (a.online != b.online) {
            return a.online && !b.online;
        }
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    return controllers;
}

const ControllerSyncService::ControllerRecord* ControllerSyncService::chooseSyncTarget(
    const std::vector<ControllerRecord>& controllers) const
{
    auto findOnline = [&controllers](const String& id) -> const ControllerRecord* {
        if (id.length() == 0) {
            return nullptr;
        }
        for (const auto& controller : controllers) {
            if (controller.id == id && controller.online) {
                return &controller;
            }
        }
        return nullptr;
    };

    if (requestedControllerId_.length() != 0) {
        return findOnline(requestedControllerId_);
    }
    if (const auto* selected = findOnline(persistedSelectedControllerId_)) {
        return selected;
    }
    if (const auto* previous = findOnline(lastSuccessfulControllerId_)) {
        return previous;
    }

    for (const auto& controller : controllers) {
        if (controller.online) {
            return &controller;
        }
    }

    return nullptr;
}

void ControllerSyncService::publishSyncSnapshot(const SyncSnapshot& snapshot, const String& selectedControllerId)
{
    std::vector<ui::UiStateStore::GroupViewModel> groups;
    groups.reserve(snapshot.groups.size());
    for (const auto& group : snapshot.groups) {
        groups.push_back({group.id, group.name});
    }

    std::vector<ui::UiStateStore::SceneViewModel> scenes;
    scenes.reserve(snapshot.scenes.size());
    for (const auto& scene : snapshot.scenes) {
        scenes.push_back({scene.id, scene.name, scene.groupId});
    }

    std::vector<ui::UiStateStore::PresetViewModel> presets;
    presets.reserve(snapshot.presets.size());
    for (const auto& preset : snapshot.presets) {
        ui::UiStateStore::PresetViewModel viewModel;
        viewModel.id = preset.id;
        viewModel.name = preset.name;
        viewModel.colorHex = preset.colorHex;
        viewModel.favorite = preset.favorite;
        presets.push_back(std::move(viewModel));
    }

    runtime_.runOnUiThread([this, groups = std::move(groups), scenes = std::move(scenes),
                            presets = std::move(presets), selectedControllerId]() {
        ui_.setSelectedControllerId(selectedControllerId);
        ui_.setGroups(groups);
        ui_.setScenes(scenes);
        ui_.setPresets(presets);
        ui_.setControllerSyncState(syncInProgress_, lastSyncSucceeded_, lastSyncError_, true);
    });
}

bool ControllerSyncService::persistSnapshot(const SyncSnapshot& snapshot,
                                            const std::vector<ControllerRecord>& controllers,
                                            const String& selectedControllerId)
{
    AppData::Root root(data_);
    auto update = root.update();
    if (!update) {
        return false;
    }

    update.setSelectedControllerId(selectedControllerId);

    update.controllers.clear();
    for (const auto& controller : controllers) {
        auto item = update.controllers.addItem();
        item.setId(controller.id);
        item.setName(controller.name);
        item.setIpAddress(controller.ip);
    }

    update.groups.clear();
    for (const auto& group : snapshot.groups) {
        auto item = update.groups.addItem();
        item.setId(group.id);
        item.setName(group.name);
        item.setTs(group.ts);
        if (group.icon.length() != 0) {
            item.setIcon(group.icon);
        }
        item.controllerIds.clear();
        for (const auto& controllerId : group.controllerIds) {
            item.controllerIds.addItem(controllerId);
        }
    }

    update.scenes.clear();
    for (const auto& scene : snapshot.scenes) {
        auto item = update.scenes.addItem();
        item.setId(scene.id);
        item.setName(scene.name);
        item.setTs(scene.ts);
        item.setGroupId(scene.groupId);
        item.setFavorite(scene.favorite);
        if (scene.icon.length() != 0) {
            item.setIcon(scene.icon);
        }
    }

    update.presets.clear();
    for (const auto& preset : snapshot.presets) {
        auto item = update.presets.addItem();
        item.setId(preset.id);
        item.setName(preset.name);
        item.setTs(preset.ts);
        item.setFavorite(preset.favorite);
        if (preset.icon.length() != 0) {
            item.setIcon(preset.icon);
        }

        switch (preset.color.kind) {
        case PresetColor::Kind::Hsv: {
            auto color = item.color.toHsv();
            color.setH(ConfigDB::Number(preset.color.h));
            color.setS(ConfigDB::Number(preset.color.s));
            color.setV(ConfigDB::Number(preset.color.v));
            color.setCt(preset.color.ct);
            break;
        }
        case PresetColor::Kind::Hsvct: {
            auto color = item.color.toHsvct();
            color.setH(static_cast<uint16_t>(preset.color.h));
            color.setS(static_cast<uint8_t>(preset.color.s));
            color.setV(static_cast<uint8_t>(preset.color.v));
            color.setCt(preset.color.ct);
            break;
        }
        case PresetColor::Kind::Raw: {
            auto color = item.color.toRaw();
            color.setR(preset.color.r);
            color.setG(preset.color.g);
            color.setB(preset.color.b);
            color.setWw(preset.color.ww);
            color.setCw(preset.color.cw);
            break;
        }
        case PresetColor::Kind::PresetRef: {
            auto color = item.color.toPreset();
            color.setId(preset.color.presetId);
            break;
        }
        case PresetColor::Kind::None:
        default:
            break;
        }
    }

    return true;
}

bool ControllerSyncService::buildColorPayload(const PresetColor& color, String& payload) const
{
    DynamicJsonDocument doc(256);
    JsonObject root = doc.to<JsonObject>();
    root[F("cmd")] = F("solid");

    switch (color.kind) {
    case PresetColor::Kind::Hsv:
    case PresetColor::Kind::Hsvct: {
        JsonObject hsv = root.createNestedObject(F("hsv"));
        hsv[F("h")] = color.h;
        hsv[F("s")] = color.s;
        hsv[F("v")] = color.v;
        if (color.kind == PresetColor::Kind::Hsvct && color.ct != 0) {
            hsv[F("ct")] = color.ct;
        }
        break;
    }
    case PresetColor::Kind::Raw: {
        JsonObject raw = root.createNestedObject(F("raw"));
        raw[F("r")] = color.r;
        raw[F("g")] = color.g;
        raw[F("b")] = color.b;
        raw[F("ww")] = color.ww;
        raw[F("cw")] = color.cw;
        break;
    }
    case PresetColor::Kind::PresetRef:
    case PresetColor::Kind::None:
    default:
        return false;
    }

    serializeJson(root, payload);
    return payload.length() != 0;
}

void ControllerSyncService::updateSyncUiState()
{
    const auto controllers = collectControllers();
    const bool activeControllerOnline = chooseSyncTarget(controllers) != nullptr;
    runtime_.runOnUiThread([this, activeControllerOnline]() {
        ui_.setControllerSyncState(syncInProgress_, lastSyncSucceeded_, lastSyncError_, activeControllerOnline);
    });
}

} // namespace lightinator