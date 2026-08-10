#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace bdr5::protocol {

using Byte = std::uint8_t;

constexpr Byte kRolandManufacturerId = 0x41;
constexpr Byte kDr5ModelId = 0x65;
constexpr Byte kRq1Command = 0x11;
constexpr Byte kDt1Command = 0x12;

class ProtocolError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct Address {
    std::array<Byte, 3> bytes {};

    [[nodiscard]] std::uint32_t value() const;
    [[nodiscard]] Address added(std::uint32_t amount) const;

    static Address fromValue(std::uint32_t value);

    friend bool operator==(const Address&, const Address&) = default;
};

struct Message {
    Byte deviceId {};
    Byte modelId {};
    Byte command {};
    Address address;
    std::vector<Byte> data;
    Byte checksum {};

    friend bool operator==(const Message&, const Message&) = default;
};

[[nodiscard]] Byte displayedDeviceIdToWire(unsigned displayedId);
[[nodiscard]] unsigned wireDeviceIdToDisplayed(Byte wireId);
[[nodiscard]] Byte checksum(std::span<const Byte> bytes);
[[nodiscard]] bool hasValidChecksum(const Message& message);
[[nodiscard]] Message parseMessage(std::span<const Byte> bytes);
[[nodiscard]] std::vector<Byte> serializeMessage(const Message& message);
[[nodiscard]] Message makeDt1(Byte wireDeviceId, Address address,
                              std::span<const Byte> data);
[[nodiscard]] Message makeRq1(Byte wireDeviceId, Address address, Address size);

} // namespace bdr5::protocol

