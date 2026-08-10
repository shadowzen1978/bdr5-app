#include "protocol/RolandSysEx.h"

#include <algorithm>
#include <limits>
#include <string>

namespace bdr5::protocol {
namespace {

constexpr std::uint32_t kMaximumAddress = (128U * 128U * 128U) - 1U;

void requireSevenBit(Byte value, const char* field)
{
    if (value > 0x7f)
        throw ProtocolError(std::string(field) + " is not a 7-bit MIDI value");
}

std::vector<Byte> checksumInput(const Message& message)
{
    std::vector<Byte> input;
    input.reserve(message.address.bytes.size() + message.data.size());
    input.insert(input.end(), message.address.bytes.begin(), message.address.bytes.end());
    input.insert(input.end(), message.data.begin(), message.data.end());
    return input;
}

} // namespace

std::uint32_t Address::value() const
{
    for (const auto byte : bytes)
        requireSevenBit(byte, "address byte");

    return (static_cast<std::uint32_t>(bytes[0]) << 14U)
         | (static_cast<std::uint32_t>(bytes[1]) << 7U)
         | static_cast<std::uint32_t>(bytes[2]);
}

Address Address::fromValue(std::uint32_t value)
{
    if (value > kMaximumAddress)
        throw ProtocolError("address exceeds the three-byte 7-bit range");

    return Address {{
        static_cast<Byte>((value >> 14U) & 0x7fU),
        static_cast<Byte>((value >> 7U) & 0x7fU),
        static_cast<Byte>(value & 0x7fU),
    }};
}

Address Address::added(std::uint32_t amount) const
{
    const auto current = value();
    if (amount > kMaximumAddress - current)
        throw ProtocolError("address addition overflow");
    return fromValue(current + amount);
}

Byte displayedDeviceIdToWire(unsigned displayedId)
{
    if (displayedId < 1U || displayedId > 32U)
        throw ProtocolError("displayed device ID must be in the range 1..32");
    return static_cast<Byte>(displayedId - 1U);
}

unsigned wireDeviceIdToDisplayed(Byte wireId)
{
    if (wireId > 0x1f)
        throw ProtocolError("wire device ID must be in the range 0x00..0x1f");
    return static_cast<unsigned>(wireId) + 1U;
}

Byte checksum(std::span<const Byte> bytes)
{
    std::uint32_t sum = 0;
    for (const auto byte : bytes) {
        requireSevenBit(byte, "checksum input");
        sum += byte;
    }
    return static_cast<Byte>((128U - (sum & 0x7fU)) & 0x7fU);
}

bool hasValidChecksum(const Message& message)
{
    return checksum(checksumInput(message)) == message.checksum;
}

Message parseMessage(std::span<const Byte> bytes)
{
    if (bytes.size() < 10U)
        throw ProtocolError("SysEx message is too short");
    if (bytes.front() != 0xf0 || bytes.back() != 0xf7)
        throw ProtocolError("SysEx message has invalid framing");
    if (bytes[1] != kRolandManufacturerId)
        throw ProtocolError("SysEx message is not a Roland message");

    Message message;
    message.deviceId = bytes[2];
    message.modelId = bytes[3];
    message.command = bytes[4];
    message.address.bytes = {bytes[5], bytes[6], bytes[7]};
    message.data.assign(bytes.begin() + 8, bytes.end() - 2);
    message.checksum = bytes[bytes.size() - 2U];

    requireSevenBit(message.deviceId, "device ID");
    requireSevenBit(message.modelId, "model ID");
    requireSevenBit(message.command, "command");
    static_cast<void>(message.address.value());
    for (const auto byte : message.data)
        requireSevenBit(byte, "data byte");
    requireSevenBit(message.checksum, "checksum");

    if (!hasValidChecksum(message))
        throw ProtocolError("SysEx message checksum is invalid");
    return message;
}

std::vector<Byte> serializeMessage(const Message& message)
{
    requireSevenBit(message.deviceId, "device ID");
    requireSevenBit(message.modelId, "model ID");
    requireSevenBit(message.command, "command");
    static_cast<void>(message.address.value());
    for (const auto byte : message.data)
        requireSevenBit(byte, "data byte");

    std::vector<Byte> bytes;
    bytes.reserve(message.data.size() + 10U);
    bytes.insert(bytes.end(), {0xf0, kRolandManufacturerId, message.deviceId,
                               message.modelId, message.command});
    bytes.insert(bytes.end(), message.address.bytes.begin(), message.address.bytes.end());
    bytes.insert(bytes.end(), message.data.begin(), message.data.end());
    bytes.push_back(checksum(checksumInput(message)));
    bytes.push_back(0xf7);
    return bytes;
}

Message makeDt1(Byte wireDeviceId, Address address, std::span<const Byte> data)
{
    Message message {wireDeviceId, kDr5ModelId, kDt1Command, address,
                     std::vector<Byte>(data.begin(), data.end()), 0};
    message.checksum = checksum(checksumInput(message));
    return message;
}

Message makeRq1(Byte wireDeviceId, Address address, Address size)
{
    Message message {wireDeviceId, kDr5ModelId, kRq1Command, address,
                     std::vector<Byte>(size.bytes.begin(), size.bytes.end()), 0};
    message.checksum = checksum(checksumInput(message));
    return message;
}

} // namespace bdr5::protocol
