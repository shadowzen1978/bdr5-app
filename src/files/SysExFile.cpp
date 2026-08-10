#include "files/SysExFile.h"

#include <fstream>
#include <iterator>
#include <string>

namespace bdr5::files {

std::vector<protocol::Message>
parseConcatenatedSysEx(std::span<const protocol::Byte> bytes)
{
    std::vector<protocol::Message> messages;
    std::size_t start = 0;

    while (start < bytes.size()) {
        if (bytes[start] != 0xf0)
            throw protocol::ProtocolError("unexpected byte outside SysEx message at offset "
                                          + std::to_string(start));

        auto end = start + 1U;
        while (end < bytes.size() && bytes[end] != 0xf7)
            ++end;
        if (end == bytes.size())
            throw protocol::ProtocolError("unterminated SysEx message at offset "
                                          + std::to_string(start));

        messages.push_back(protocol::parseMessage(bytes.subspan(start, end - start + 1U)));
        start = end + 1U;
    }

    return messages;
}

std::vector<protocol::Byte>
serializeConcatenatedSysEx(std::span<const protocol::Message> messages)
{
    std::vector<protocol::Byte> result;
    for (const auto& message : messages) {
        const auto bytes = protocol::serializeMessage(message);
        result.insert(result.end(), bytes.begin(), bytes.end());
    }
    return result;
}

std::vector<protocol::Byte> readBinaryFile(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        throw std::runtime_error("cannot open file: " + path.string());
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

} // namespace bdr5::files

