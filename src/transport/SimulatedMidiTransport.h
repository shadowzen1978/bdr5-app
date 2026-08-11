#pragma once

#include "transport/MidiTransport.h"

#include <vector>

namespace bdr5::transport {

class SimulatedMidiTransport final : public MidiTransport {
public:
    [[nodiscard]] bool isConnected() const override { return connected_; }
    void send(std::span<const protocol::Byte> message) override;

    void disconnect() { connected_ = false; }
    void reconnect() { connected_ = true; }
    void clearSentMessages() { sentMessages_.clear(); }

    [[nodiscard]] const std::vector<std::vector<protocol::Byte>>& sentMessages() const
    {
        return sentMessages_;
    }

private:
    bool connected_ = true;
    std::vector<std::vector<protocol::Byte>> sentMessages_;
};

} // namespace bdr5::transport

