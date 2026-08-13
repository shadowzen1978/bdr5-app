#include "app/TransferTrace.h"

#include <iomanip>
#include <sstream>

namespace bdr5::app {

void TransferTrace::add(protocol::Clock::TimePoint time, TraceDirection direction,
                        std::string description, std::span<const protocol::Byte> bytes)
{
    events_.push_back({time, direction, std::move(description), {bytes.begin(), bytes.end()}});
}

std::string TransferTrace::toText() const
{
    std::ostringstream output;
    output << "BDR5 transfer trace v1\n";
    const auto origin = events_.empty() ? protocol::Clock::TimePoint {} : events_.front().time;
    for (const auto& event : events_) {
        const char* direction = event.direction == TraceDirection::sent ? "SEND"
                              : event.direction == TraceDirection::received ? "RECV"
                              : "INFO";
        output << "[+" << (event.time - origin).count() << " ms] " << direction << ' '
               << event.description;
        if (!event.bytes.empty()) {
            output << " |" << std::hex << std::setfill('0');
            for (const auto byte : event.bytes)
                output << ' ' << std::setw(2) << static_cast<unsigned>(byte);
            output << std::dec;
        }
        output << '\n';
    }
    return output.str();
}

} // namespace bdr5::app
