#include "files/Dr5xArchive.h"

#include "files/Sha256.h"
#include "files/SysExFile.h"
#include "protocol/Dr5Dump.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace bdr5::files {
namespace {

constexpr std::array<protocol::Byte, 8> kMagic {'B', 'D', 'R', '5', 'X', '0', '1', '\n'};

void appendU32(std::vector<protocol::Byte>& output, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        output.push_back(static_cast<protocol::Byte>((value >> shift) & 0xffU));
}

std::uint32_t readU32(std::span<const protocol::Byte> bytes, std::size_t offset)
{
    if (offset + 4U > bytes.size())
        throw protocol::ProtocolError("DR5X header is truncated");
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(bytes[offset + i]) << (i * 8U);
    return value;
}

std::string jsonString(std::string_view manifest, std::string_view key)
{
    const auto marker = std::string("\"") + std::string(key) + "\":\"";
    const auto begin = manifest.find(marker);
    if (begin == std::string_view::npos)
        throw protocol::ProtocolError("DR5X manifest is missing " + std::string(key));
    const auto valueBegin = begin + marker.size();
    const auto end = manifest.find('"', valueBegin);
    if (end == std::string_view::npos)
        throw protocol::ProtocolError("DR5X manifest has an invalid " + std::string(key));
    return std::string(manifest.substr(valueBegin, end - valueBegin));
}

unsigned jsonUnsigned(std::string_view manifest, std::string_view key)
{
    const auto marker = std::string("\"") + std::string(key) + "\":";
    const auto begin = manifest.find(marker);
    if (begin == std::string_view::npos)
        throw protocol::ProtocolError("DR5X manifest is missing " + std::string(key));
    const auto valueBegin = begin + marker.size();
    unsigned value = 0;
    const auto result = std::from_chars(manifest.data() + valueBegin,
                                        manifest.data() + manifest.size(), value);
    if (result.ec != std::errc {})
        throw protocol::ProtocolError("DR5X manifest has an invalid " + std::string(key));
    return value;
}

} // namespace

std::vector<protocol::Byte>
serializeDr5x(const domain::MemoryImage& image, protocol::Byte wireDeviceId,
              std::string createdUtc)
{
    const auto messages = protocol::makeFullDumpMessages(image, wireDeviceId);
    const auto payload = serializeConcatenatedSysEx(messages);
    const auto hash = sha256Hex(payload);
    const auto displayedId = protocol::wireDeviceIdToDisplayed(wireDeviceId);
    const auto manifest = std::string("{\"format\":\"bdr5x\",\"version\":1,")
        + "\"createdUtc\":\"" + createdUtc + "\","
        + "\"displayedDeviceId\":" + std::to_string(displayedId) + ","
        + "\"payload\":\"dr5-sysex\",\"payloadBytes\":"
        + std::to_string(payload.size()) + ",\"sha256\":\"" + hash + "\"}";

    std::vector<protocol::Byte> output(kMagic.begin(), kMagic.end());
    appendU32(output, static_cast<std::uint32_t>(manifest.size()));
    appendU32(output, static_cast<std::uint32_t>(payload.size()));
    output.insert(output.end(), manifest.begin(), manifest.end());
    output.insert(output.end(), payload.begin(), payload.end());
    return output;
}

Dr5xArchive parseDr5x(std::span<const protocol::Byte> bytes)
{
    if (bytes.size() < 16U || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin()))
        throw protocol::ProtocolError("file is not a DR5X version 1 archive");
    const auto manifestSize = readU32(bytes, 8);
    const auto payloadSize = readU32(bytes, 12);
    const auto expectedSize = 16ULL + manifestSize + payloadSize;
    if (expectedSize != bytes.size())
        throw protocol::ProtocolError("DR5X archive length does not match its header");

    const auto manifestBytes = bytes.subspan(16, manifestSize);
    const std::string manifest(manifestBytes.begin(), manifestBytes.end());
    if (jsonString(manifest, "format") != "bdr5x"
        || jsonString(manifest, "payload") != "dr5-sysex")
        throw protocol::ProtocolError("DR5X manifest identifies an unsupported format");

    Dr5xArchive archive;
    archive.version = jsonUnsigned(manifest, "version");
    if (archive.version != 1U)
        throw protocol::ProtocolError("DR5X archive version is unsupported");
    archive.displayedDeviceId = jsonUnsigned(manifest, "displayedDeviceId");
    static_cast<void>(protocol::displayedDeviceIdToWire(archive.displayedDeviceId));
    archive.createdUtc = jsonString(manifest, "createdUtc");
    archive.payloadSha256 = jsonString(manifest, "sha256");
    if (jsonUnsigned(manifest, "payloadBytes") != payloadSize)
        throw protocol::ProtocolError("DR5X payload length does not match its manifest");

    const auto payload = bytes.subspan(16U + manifestSize, payloadSize);
    if (sha256Hex(payload) != archive.payloadSha256)
        throw protocol::ProtocolError("DR5X payload SHA-256 does not match its manifest");
    archive.sysexPayload.assign(payload.begin(), payload.end());
    archive.image = domain::fromFullDump(parseConcatenatedSysEx(payload));
    return archive;
}

} // namespace bdr5::files
