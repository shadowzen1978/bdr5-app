#pragma once

#include "protocol/RolandSysEx.h"

#include <filesystem>
#include <span>
#include <vector>

namespace bdr5::files {

[[nodiscard]] std::vector<protocol::Message>
parseConcatenatedSysEx(std::span<const protocol::Byte> bytes);

[[nodiscard]] std::vector<protocol::Byte>
serializeConcatenatedSysEx(std::span<const protocol::Message> messages);

[[nodiscard]] std::vector<protocol::Byte> readBinaryFile(const std::filesystem::path& path);

} // namespace bdr5::files

