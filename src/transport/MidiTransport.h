#pragma once

#include "protocol/RolandSysEx.h"

#include <span>

namespace bdr5::transport {

class MidiTransport {
public:
    virtual ~MidiTransport() = default;
    [[nodiscard]] virtual bool isConnected() const = 0;
    virtual void send(std::span<const protocol::Byte> message) = 0;
};

} // namespace bdr5::transport

