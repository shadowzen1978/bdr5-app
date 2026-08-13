#include "transport/SimulatedDr5.h"

#include <algorithm>
#include <array>

namespace bdr5::transport {

std::vector<protocol::Message> SimulatedDr5::makePanelBulkDump() const
{
    return protocol::makeFullDumpMessages(image_, wireDeviceId_);
}

std::vector<protocol::Message>
SimulatedDr5::respondToRq1(const protocol::Message& request) const
{
    if (request.deviceId != wireDeviceId_ || request.modelId != protocol::kDr5ModelId
        || request.command != protocol::kRq1Command || request.data.size() != 3U)
        return {};

    const protocol::Address requestedSize {{request.data[0], request.data[1], request.data[2]}};
    const auto size = requestedSize.value();
    if (size == 0)
        return {};

    if (request.address == protocol::Address {{0x10, 0x00, 0x0f}}
        && requestedSize == protocol::Address {{0x00, 0x00, 0x01}}) {
        constexpr std::array<protocol::Byte, 1> ready {0};
        return {protocol::makeDt1(wireDeviceId_, request.address, ready)};
    }

    if (requestedSize == protocol::Address {{0x01, 0x00, 0x00}}) {
        const auto dump = makePanelBulkDump();
        std::vector<protocol::Message> response;
        for (const auto& message : dump) {
            if ((request.address == protocol::Address {{0x20, 0x00, 0x00}}
                 && message.address.bytes[0] >= 0x20 && message.address.bytes[0] < 0x30)
                || (request.address == protocol::Address {{0x30, 0x00, 0x00}}
                    && message.address.bytes[0] >= 0x30))
                response.push_back(message);
        }
        return response;
    }

    const auto dump = makePanelBulkDump();
    std::vector<protocol::Byte> data;
    data.reserve(size);
    auto expected = request.address;
    for (const auto& message : dump) {
        if (message.address.value() + message.data.size() <= expected.value())
            continue;
        if (message.address != expected)
            continue;
        const auto count = std::min<std::size_t>(message.data.size(), size - data.size());
        data.insert(data.end(), message.data.begin(), message.data.begin()
                    + static_cast<std::ptrdiff_t>(count));
        expected = expected.added(static_cast<std::uint32_t>(count));
        if (data.size() == size)
            break;
    }
    if (data.size() != size)
        return {};

    std::vector<protocol::Message> response;
    for (std::size_t offset = 0; offset < data.size(); offset += protocol::kObservedBulkPayloadSize) {
        const auto count = std::min(protocol::kObservedBulkPayloadSize, data.size() - offset);
        response.push_back(protocol::makeDt1(
            wireDeviceId_, request.address.added(static_cast<std::uint32_t>(offset)),
            std::span(data).subspan(offset, count)));
    }
    return response;
}

} // namespace bdr5::transport
