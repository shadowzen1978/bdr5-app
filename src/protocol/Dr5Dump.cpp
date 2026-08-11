#include "protocol/Dr5Dump.h"

#include <algorithm>
#include <array>
#include <string>

namespace bdr5::protocol {
namespace {

struct KitBlock {
    std::array<Byte, 2> addressSuffix;
    std::size_t wireOffset;
    std::size_t size;
};

constexpr std::array<KitBlock, 8> kKitBlocks {{
    {{{0x00, 0x00}}, 0, 66},
    {{{0x01, 0x00}}, 66, 60},
    {{{0x02, 0x1e}}, 126, 3},
    {{{0x03, 0x00}}, 129, 60},
    {{{0x04, 0x00}}, 189, 33},
    {{{0x05, 0x00}}, 222, 33},
    {{{0x06, 0x00}}, 255, 33},
    {{{0x07, 0x00}}, 288, 6},
}};

void appendChunked(std::vector<Message>& messages, Byte wireDeviceId, Address start,
                   std::span<const Byte> data)
{
    std::size_t offset = 0;
    while (offset < data.size()) {
        const auto size = std::min(kObservedBulkPayloadSize, data.size() - offset);
        messages.push_back(makeDt1(wireDeviceId,
                                   start.added(static_cast<std::uint32_t>(offset)),
                                   data.subspan(offset, size)));
        offset += size;
    }
}

} // namespace

std::vector<Message> makeFullDumpMessages(const domain::MemoryImage& image, Byte wireDeviceId)
{
    if (image.sequence.size() != domain::kSequenceSize
        || image.chord.size() != domain::kChordSize)
        throw ProtocolError("cannot make full dump from invalid region sizes");

    std::vector<Message> messages;
    messages.reserve(312);

    for (std::size_t kitIndex = 0; kitIndex < image.kits.size(); ++kitIndex) {
        const auto& kit = image.kits[kitIndex];
        for (const auto& block : kKitBlocks) {
            const Address address {{static_cast<Byte>(kitIndex), block.addressSuffix[0],
                                      block.addressSuffix[1]}};
            messages.push_back(makeDt1(wireDeviceId, address,
                                       std::span(kit).subspan(block.wireOffset, block.size)));
        }
    }

    messages.push_back(makeDt1(wireDeviceId, {{0x10, 0x00, 0x00}}, image.setup));
    appendChunked(messages, wireDeviceId, {{0x30, 0x00, 0x00}}, image.chord);
    appendChunked(messages, wireDeviceId, {{0x20, 0x00, 0x00}}, image.sequence);
    return messages;
}

} // namespace bdr5::protocol

