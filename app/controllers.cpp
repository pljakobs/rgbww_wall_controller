#include "controllers.h"

#include <algorithm>

Controllers::HostType Controllers::hostTypeFromString(const String& value)
{
    if(value.equalsIgnoreCase(F("ALIAS")) || value.equalsIgnoreCase(F("leader")) || value.equalsIgnoreCase(F("group"))) {
        return HostType::ALIAS;
    }
    if(value.equalsIgnoreCase(F("CONTROLLER")) || value.equalsIgnoreCase(F("host"))) {
        return HostType::CONTROLLER;
    }
    if(value.equalsIgnoreCase(F("WALLPANEL")) || value.equalsIgnoreCase(F("wall_panel"))) {
        return HostType::WALLPANEL;
    }
    return HostType::UNKNOWN;
}

String Controllers::hostTypeToString(HostType value)
{
    switch(value) {
    case HostType::ALIAS:
        return F("ALIAS");
    case HostType::CONTROLLER:
        return F("CONTROLLER");
    case HostType::WALLPANEL:
        return F("WALLPANEL");
    default:
        return F("UNKNOWN");
    }
}

void Controllers::addOrUpdate(uint32_t id, const String& name, const String& ip, int ttl, HostType hostType)
{
    if(id == 0) {
        return;
    }

    auto it = std::find_if(entries_.begin(), entries_.end(), [id](const Entry& entry) { return entry.id == id; });
    if(it == entries_.end()) {
        Entry entry;
        entry.id = id;
        entry.name = name;
        entry.ip = ip;
        entry.hostType = hostType;
        entry.ttl = ttl;
        entry.online = ttl > 0;
        entries_.push_back(entry);
        if(onChanged_) { onChanged_(); }
        return;
    }

    if(name.length() > 0) {
        it->name = name;
    }
    if(ip.length() > 0) {
        it->ip = ip;
    }
    if(hostType != HostType::UNKNOWN) {
        it->hostType = hostType;
    }
    it->ttl = ttl;
    it->online = ttl > 0;
    if(onChanged_) { onChanged_(); }
}

void Controllers::removeExpired(int elapsedSeconds)
{
    bool anyChanged = false;
    for(auto& entry : entries_) {
        if(entry.ttl <= 0) {
            if(entry.online) { entry.online = false; anyChanged = true; }
            continue;
        }

        entry.ttl = std::max(0, entry.ttl - elapsedSeconds);
        if(entry.ttl == 0 && entry.online) {
            entry.online = false;
            anyChanged = true;
        }
    }
    if(anyChanged && onChanged_) { onChanged_(); }
}

const Controllers::Entry* Controllers::findById(uint32_t id) const
{
    auto it = std::find_if(entries_.begin(), entries_.end(), [id](const Entry& entry) { return entry.id == id; });
    if(it == entries_.end()) {
        return nullptr;
    }

    return &(*it);
}
