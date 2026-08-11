#include "domain/MemoryImage.h"

#include <algorithm>
#include <array>
#include <string>

namespace bdr5::domain {
namespace {

struct KitBlock {
    std::array<protocol::Byte, 2> suffix;
    std::size_t size;
};

constexpr std::array<KitBlock, 8> kKitBlocks {{
    {{{0x00, 0x00}}, 66},
    {{{0x01, 0x00}}, 60},
    {{{0x02, 0x1e}}, 3},
    {{{0x03, 0x00}}, 60},
    {{{0x04, 0x00}}, 33},
    {{{0x05, 0x00}}, 33},
    {{{0x06, 0x00}}, 33},
    {{{0x07, 0x00}}, 6},
}};

void append(std::vector<protocol::Byte>& destination,
            std::span<const protocol::Byte> source)
{
    destination.insert(destination.end(), source.begin(), source.end());
}

void validateDr5Dt1(const protocol::Message& message)
{
    if (message.modelId != protocol::kDr5ModelId)
        throw protocol::ProtocolError("full dump contains a non-DR-5 message");
    if (message.command != protocol::kDt1Command)
        throw protocol::ProtocolError("full dump contains a non-DT1 message");
}

std::vector<protocol::Byte>
collectContiguous(std::span<const protocol::Message> messages,
                  protocol::Address start, std::size_t expectedSize,
                  const char* regionName)
{
    std::vector<protocol::Byte> result;
    result.reserve(expectedSize);
    auto expectedAddress = start;

    for (const auto& message : messages) {
        if (result.size() == expectedSize)
            break;
        if (message.address != expectedAddress)
            throw protocol::ProtocolError(std::string(regionName)
                                          + " has a gap or out-of-order message");
        if (message.data.size() > expectedSize - result.size())
            throw protocol::ProtocolError(std::string(regionName) + " is too large");
        append(result, message.data);
        expectedAddress = expectedAddress.added(static_cast<std::uint32_t>(message.data.size()));
    }

    if (result.size() != expectedSize)
        throw protocol::ProtocolError(std::string(regionName) + " is incomplete");
    return result;
}

} // namespace

MemoryImage fromFullDump(std::span<const protocol::Message> messages)
{
    if (messages.size() != 312U)
        throw protocol::ProtocolError("complete DR-5 dump must contain 312 DT1 messages");
    for (const auto& message : messages)
        validateDr5Dt1(message);

    MemoryImage image;
    std::size_t messageIndex = 0;

    for (std::size_t kitIndex = 0; kitIndex < image.kits.size(); ++kitIndex) {
        std::size_t outputOffset = 0;
        for (const auto& block : kKitBlocks) {
            const auto& message = messages[messageIndex++];
            const protocol::Address expected {{
                static_cast<protocol::Byte>(kitIndex), block.suffix[0], block.suffix[1]
            }};
            if (message.address != expected || message.data.size() != block.size)
                throw protocol::ProtocolError("kit block address or size is invalid");
            std::copy(message.data.begin(), message.data.end(),
                      image.kits[kitIndex].begin() + static_cast<std::ptrdiff_t>(outputOffset));
            outputOffset += message.data.size();
        }
    }

    const auto& setupMessage = messages[messageIndex++];
    if (setupMessage.address != protocol::Address {{0x10, 0x00, 0x00}}
        || setupMessage.data.size() != image.setup.size())
        throw protocol::ProtocolError("setup block address or size is invalid");
    std::copy(setupMessage.data.begin(), setupMessage.data.end(), image.setup.begin());

    const auto remaining = messages.subspan(messageIndex);
    image.chord = collectContiguous(remaining, {{0x30, 0x00, 0x00}},
                                    kChordSize, "chord data");

    std::size_t chordMessages = 0;
    std::size_t chordBytes = 0;
    while (chordBytes < image.chord.size()) {
        chordBytes += remaining[chordMessages].data.size();
        ++chordMessages;
    }

    image.sequence = collectContiguous(remaining.subspan(chordMessages),
                                       {{0x20, 0x00, 0x00}},
                                       kSequenceSize, "sequence data");
    return image;
}

} // namespace bdr5::domain
