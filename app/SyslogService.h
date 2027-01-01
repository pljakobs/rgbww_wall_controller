#pragma once

#include <SmingCore.h>
#include <udpSyslogStream.h>
#include <MultiOutputStream.h>

namespace lightinator {

/**
 * SyslogService — initializes and reconfigures UDP syslog output.
 */
class SyslogService {
public:
    struct Config {
        String host;
        uint16_t port;
        bool enabled;
        String hostname;
        String tag;
        uint8_t priority;

        Config()
            : host("192.168.29.5"),
              port(5514),
              enabled(false),
              hostname("wall-panel"),
              tag("ui"),
              priority(191)
        {
        }
    };

    SyslogService() = default;
    ~SyslogService() = default;

    /**
     * Initialize syslog stream and wire it to Serial for multiplexed output.
     */
    void init(MultiOutputStream* logStream)
    {
        init(logStream, Config());
    }

    void init(MultiOutputStream* logStream, const Config& config)
    {
        if (!logStream || !syslogStream_) {
            return;
        }
        logStream_ = logStream;
        if (!attached_) {
            // Add the syslog stream to the multi-output router once.
            logStream_->addStream(syslogStream_.get());
            attached_ = true;
        }
        configure(config);
        debug_i("SyslogService::init - syslog stream attached to debug output");
    }

    void configure(const Config& config)
    {
        if (!syslogStream_) {
            return;
        }
        config_ = config;
        debug_i("SyslogService::configure - target=%s:%u enabled=%s host=%s tag=%s",
                config_.host.c_str(),
                static_cast<unsigned>(config_.port),
                config_.enabled ? "true" : "false",
                config_.hostname.c_str(),
                config_.tag.c_str());
        syslogStream_->begin(config_.host, config_.port, config_.hostname, config_.tag, config_.priority, config_.enabled);
    }

    void setEnabled(bool enabled)
    {
        config_.enabled = enabled;
        if (syslogStream_) {
            syslogStream_->setStatus(enabled);
        }
        debug_i("SyslogService::setEnabled - enabled=%s", enabled ? "true" : "false");
    }

    const Config& config() const
    {
        return config_;
    }

    /**
     * Called from GotIP callback to drain pre-network buffered messages
     * and switch to live UDP routing.
     */
    void onGotIp()
    {
        if (syslogStream_) {
            debug_i("SyslogService::onGotIp - draining pre-network syslog buffer");
            syslogStream_->drainPreNetBuffer();
        }
    }

    /**
     * Get the underlying syslog stream for direct access if needed.
     */
    UdpSyslogStream* stream() { return syslogStream_.get(); }

private:
    MultiOutputStream* logStream_ = nullptr;
    bool attached_ = false;
    Config config_;
    std::unique_ptr<UdpSyslogStream> syslogStream_ = std::make_unique<UdpSyslogStream>();
};

} // namespace lightinator
