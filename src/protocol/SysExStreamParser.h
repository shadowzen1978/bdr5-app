#pragma once

#include "protocol/RolandSysEx.h"

#include <cstddef>
#include <span>
#include <vector>

namespace bdr5::protocol {

class SysExStreamParser {
public:
    [[nodiscard]] std::vector<Message> feed(std::span<const Byte> bytes);
    void reset();

    [[nodiscard]] bool hasPartialMessage() const { return inSysEx_; }
    [[nodiscard]] std::size_t malformedMessages() const { return malformedMessages_; }
    [[nodiscard]] std::size_t ignoredRealtimeBytes() const { return ignoredRealtimeBytes_; }
    [[nodiscard]] std::size_t ignoredOtherBytes() const { return ignoredOtherBytes_; }

private:
    static constexpr std::size_t kMaximumMessageSize = 4096;

    bool inSysEx_ = false;
    std::vector<Byte> buffer_;
    std::size_t malformedMessages_ = 0;
    std::size_t ignoredRealtimeBytes_ = 0;
    std::size_t ignoredOtherBytes_ = 0;
};

} // namespace bdr5::protocol

