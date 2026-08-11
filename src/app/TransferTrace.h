#pragma once

#include "protocol/ReadSession.h"

#include <span>
#include <string>
#include <vector>

namespace bdr5::app {

enum class TraceDirection { sent, received, diagnostic };

struct TraceEvent {
    protocol::Clock::TimePoint time;
    TraceDirection direction;
    std::string description;
    std::vector<protocol::Byte> bytes;
};

class TransferTrace {
public:
    void add(protocol::Clock::TimePoint time, TraceDirection direction,
             std::string description, std::span<const protocol::Byte> bytes = {});

    [[nodiscard]] const std::vector<TraceEvent>& events() const { return events_; }
    [[nodiscard]] std::string toText() const;

private:
    std::vector<TraceEvent> events_;
};

} // namespace bdr5::app
