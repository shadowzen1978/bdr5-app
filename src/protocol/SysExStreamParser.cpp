#include "protocol/SysExStreamParser.h"

namespace bdr5::protocol {

std::vector<Message> SysExStreamParser::feed(std::span<const Byte> bytes)
{
    std::vector<Message> completed;

    for (const auto byte : bytes) {
        if (byte >= 0xf8) {
            ++ignoredRealtimeBytes_;
            continue;
        }

        if (!inSysEx_) {
            if (byte == 0xf0) {
                inSysEx_ = true;
                buffer_.assign(1, byte);
            } else {
                ++ignoredOtherBytes_;
            }
            continue;
        }

        if (byte == 0xf0) {
            ++malformedMessages_;
            buffer_.assign(1, byte);
            continue;
        }

        if (byte == 0xf7) {
            buffer_.push_back(byte);
            try {
                completed.push_back(parseMessage(buffer_));
            } catch (const ProtocolError&) {
                ++malformedMessages_;
            }
            buffer_.clear();
            inSysEx_ = false;
            continue;
        }

        if (byte >= 0x80) {
            ++malformedMessages_;
            buffer_.clear();
            inSysEx_ = false;
            ++ignoredOtherBytes_;
            continue;
        }

        buffer_.push_back(byte);
        if (buffer_.size() > kMaximumMessageSize) {
            ++malformedMessages_;
            buffer_.clear();
            inSysEx_ = false;
        }
    }

    return completed;
}

void SysExStreamParser::reset()
{
    inSysEx_ = false;
    buffer_.clear();
    malformedMessages_ = 0;
    ignoredRealtimeBytes_ = 0;
    ignoredOtherBytes_ = 0;
}

} // namespace bdr5::protocol

