#include "files/AtomicFile.h"

#include "files/SysExFile.h"

#include <fstream>
#include <stdexcept>
#include <system_error>

namespace bdr5::files {

bool RealAtomicFileOperations::exists(const std::filesystem::path& path) const
{
    return std::filesystem::exists(path);
}

void RealAtomicFileOperations::write(const std::filesystem::path& path,
                                     std::span<const protocol::Byte> bytes)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output)
        throw std::runtime_error("cannot create temporary backup: " + path.string());
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    output.flush();
    if (!output)
        throw std::runtime_error("failed while writing temporary backup: " + path.string());
}

std::vector<protocol::Byte>
RealAtomicFileOperations::read(const std::filesystem::path& path) const
{
    return readBinaryFile(path);
}

void RealAtomicFileOperations::move(const std::filesystem::path& source,
                                    const std::filesystem::path& destination)
{
    std::filesystem::rename(source, destination);
}

void RealAtomicFileOperations::remove(const std::filesystem::path& path) noexcept
{
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

void saveAtomically(const std::filesystem::path& destination,
                    std::span<const protocol::Byte> bytes,
                    AtomicFileOperations& operations)
{
    if (bytes.empty())
        throw std::runtime_error("refusing to save an empty backup");
    if (operations.exists(destination))
        throw std::runtime_error("refusing to overwrite existing backup: "
                                 + destination.string());

    auto temporary = destination;
    temporary += ".partial";
    if (operations.exists(temporary))
        throw std::runtime_error("temporary backup path already exists: "
                                 + temporary.string());

    try {
        operations.write(temporary, bytes);
        if (operations.read(temporary) != std::vector<protocol::Byte>(bytes.begin(), bytes.end()))
            throw std::runtime_error("temporary backup verification failed");
        operations.move(temporary, destination);
    } catch (...) {
        operations.remove(temporary);
        throw;
    }
}

void saveAtomically(const std::filesystem::path& destination,
                    std::span<const protocol::Byte> bytes)
{
    RealAtomicFileOperations operations;
    saveAtomically(destination, bytes, operations);
}

} // namespace bdr5::files
