#pragma once

#include "domain/MemoryImage.h"
#include "protocol/Dr5Dump.h"

#include <utility>
#include <vector>

namespace bdr5::transport {

class SimulatedDr5 {
public:
    SimulatedDr5(domain::MemoryImage image, protocol::Byte wireDeviceId)
        : image_(std::move(image)), wireDeviceId_(wireDeviceId)
    {
    }

    [[nodiscard]] const domain::MemoryImage& image() const { return image_; }
    [[nodiscard]] std::vector<protocol::Message> makePanelBulkDump() const;
    [[nodiscard]] std::vector<protocol::Message>
    respondToRq1(const protocol::Message& request) const;

private:
    domain::MemoryImage image_;
    protocol::Byte wireDeviceId_;
};

} // namespace bdr5::transport
