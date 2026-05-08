#pragma once

#include <SmingCore.h>
#include <Network/Mdns/Handler.h>
#include <Network/Mdns/Responder.h>
#include <SimpleTimer.h>

#include <memory>
#include <functional>

#include "controllers.h"

class mdnsHandler : public mDNS::Handler {
public:
    explicit mdnsHandler(Controllers& controllers);
    ~mdnsHandler() override;

    void start();
    void setHostname(const String& hostname);
    void setLogCollectorDiscoveredCallback(std::function<void(const String&, uint16_t)> callback);
    bool onMessage(mDNS::Message& message) override;

private:
    class WebService : public mDNS::Service {
    public:
        void setInstance(const String& instance)
        {
            instance_ = instance;
        }

        String getInstance() override
        {
            return instance_;
        }

        String getName() override
        {
            return F("http");
        }

        Protocol getProtocol() override
        {
            return Protocol::Tcp;
        }

        uint16_t getPort() override
        {
            return 80;
        }

        void addText(mDNS::Resource::TXT& txt) override
        {
            txt.add(F("type=WALLPANEL"));
            txt.add(F("host_type=WALLPANEL"));
        }

    private:
        String instance_;
    };

    class WallPanelApiService : public mDNS::Service {
    public:
        void setInstance(const String& instance)
        {
            instance_ = instance;
        }

        String getInstance() override
        {
            return instance_;
        }

        String getName() override
        {
            return F("wall-panel-api");
        }

        Protocol getProtocol() override
        {
            return Protocol::Tcp;
        }

        uint16_t getPort() override
        {
            return 80;
        }

        void addText(mDNS::Resource::TXT& txt) override
        {
            txt.add(F("type=WALLPANEL"));
            txt.add(F("host_type=WALLPANEL"));
            txt.add(String(F("id=")) + String(system_get_chip_id()));
            txt.add(F("api=/ping,/info"));
        }

    private:
        String instance_;
    };

    static void sendSearchCb(void* self);
    void sendSearch();
    bool processSwarmResponse(mDNS::Message& message);

    Controllers& controllers_;
    std::unique_ptr<mDNS::Responder> responder_;
    WebService webService_;
    WallPanelApiService wallPanelApiService_;
    SimpleTimer searchTimer_;
    String searchName_ = "_lightinator._tcp.local";
    String wallPanelSearchName_ = "_wall-panel-api._tcp.local";
    String lightinatorLogSearchName_ = "_lightinator-log._tcp.local";
    int searchIntervalMs_ = 15000;
    bool started_ = false;
    std::function<void(const String&, uint16_t)> onLogCollectorDiscovered_;
};
