#pragma once

#include "protocol/RolandSysEx.h"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace bdr5::domain {

constexpr std::size_t kUserKitCount = 16;
constexpr std::size_t kWireKitSize = 294;
constexpr std::size_t kSetupSize = 24;
constexpr std::size_t kSequenceSize = 43'192;
constexpr std::size_t kChordSize = 852;

using WireKit = std::array<protocol::Byte, kWireKitSize>;

struct MemoryImage {
    std::array<WireKit, kUserKitCount> kits;
    std::array<protocol::Byte, kSetupSize> setup;
    std::vector<protocol::Byte> sequence;
    std::vector<protocol::Byte> chord;

    friend bool operator==(const MemoryImage&, const MemoryImage&) = default;
};

[[nodiscard]] MemoryImage fromFullDump(std::span<const protocol::Message> messages);

} // namespace bdr5::domain

