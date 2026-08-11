#pragma once

#include "domain/MemoryImage.h"

#include <array>
#include <filesystem>
#include <span>
#include <vector>

namespace bdr5::files {

constexpr std::size_t kLegacyKitSize = 554;
constexpr std::size_t kLegacyFileSize = 52'933;
using LegacyKit = std::array<protocol::Byte, kLegacyKitSize>;

struct LegacyDocument {
    domain::MemoryImage image;
    std::array<LegacyKit, domain::kUserKitCount> kitTemplates;
};

[[nodiscard]] domain::WireKit
legacyKitToWire(std::span<const protocol::Byte, kLegacyKitSize> legacy);

[[nodiscard]] LegacyKit wireKitToLegacy(const domain::WireKit& wire);

[[nodiscard]] LegacyKit
wireKitToLegacy(const domain::WireKit& wire, const LegacyKit& legacyTemplate);

[[nodiscard]] LegacyDocument
parseLegacyFile(std::span<const protocol::Byte> bytes);

[[nodiscard]] std::vector<protocol::Byte>
serializeLegacyFile(const LegacyDocument& document);

} // namespace bdr5::files
