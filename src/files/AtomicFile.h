#pragma once

#include "protocol/RolandSysEx.h"

#include <filesystem>
#include <span>
#include <vector>

namespace bdr5::files {

class AtomicFileOperations {
public:
    virtual ~AtomicFileOperations() = default;
    [[nodiscard]] virtual bool exists(const std::filesystem::path& path) const = 0;
    virtual void write(const std::filesystem::path& path,
                       std::span<const protocol::Byte> bytes) = 0;
    [[nodiscard]] virtual std::vector<protocol::Byte>
    read(const std::filesystem::path& path) const = 0;
    virtual void move(const std::filesystem::path& source,
                      const std::filesystem::path& destination) = 0;
    virtual void remove(const std::filesystem::path& path) noexcept = 0;
};

class RealAtomicFileOperations final : public AtomicFileOperations {
public:
    [[nodiscard]] bool exists(const std::filesystem::path& path) const override;
    void write(const std::filesystem::path& path,
               std::span<const protocol::Byte> bytes) override;
    [[nodiscard]] std::vector<protocol::Byte>
    read(const std::filesystem::path& path) const override;
    void move(const std::filesystem::path& source,
              const std::filesystem::path& destination) override;
    void remove(const std::filesystem::path& path) noexcept override;
};

void saveAtomically(const std::filesystem::path& destination,
                    std::span<const protocol::Byte> bytes,
                    AtomicFileOperations& operations);

void saveAtomically(const std::filesystem::path& destination,
                    std::span<const protocol::Byte> bytes);

} // namespace bdr5::files
