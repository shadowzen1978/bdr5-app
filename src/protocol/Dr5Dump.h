#pragma once

#include "domain/MemoryImage.h"
#include "protocol/RolandSysEx.h"

#include <vector>

namespace bdr5::protocol {

constexpr std::size_t kObservedBulkPayloadSize = 242;

[[nodiscard]] std::vector<Message>
makeFullDumpMessages(const domain::MemoryImage& image, Byte wireDeviceId);

} // namespace bdr5::protocol

