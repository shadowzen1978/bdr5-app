#pragma once

#include "protocol/RolandSysEx.h"

#include <span>
#include <string>

namespace bdr5::files {

[[nodiscard]] std::string sha256Hex(std::span<const protocol::Byte> bytes);

} // namespace bdr5::files
