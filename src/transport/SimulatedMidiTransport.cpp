#include "transport/SimulatedMidiTransport.h"

#include <stdexcept>

namespace bdr5::transport {

void SimulatedMidiTransport::send(std::span<const protocol::Byte> message)
{
    if (!connected_)
        throw std::runtime_error("simulated MIDI transport is disconnected");
    sentMessages_.emplace_back(message.begin(), message.end());
}

} // namespace bdr5::transport

