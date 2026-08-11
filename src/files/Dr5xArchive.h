#pragma once

#include "domain/MemoryImage.h"

#include <span>
#include <string>
#include <vector>

namespace bdr5::files {

struct Dr5xArchive {
    unsigned version = 1;
    unsigned displayedDeviceId = 10;
    std::string createdUtc;
    std::string payloadSha256;
    std::vector<protocol::Byte> sysexPayload;
    domain::MemoryImage image;
};

[[nodiscard]] std::vector<protocol::Byte>
serializeDr5x(const domain::MemoryImage& image, protocol::Byte wireDeviceId,
              std::string createdUtc);

[[nodiscard]] Dr5xArchive parseDr5x(std::span<const protocol::Byte> bytes);

} // namespace bdr5::files
