#include "domain/MemoryImage.h"
#include "files/Dr5xArchive.h"
#include "files/LegacyFile.h"
#include "files/SysExFile.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>

namespace {

std::string lowercase(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

void printImageSummary(const bdr5::domain::MemoryImage& image)
{
    std::cout << "Kits: " << image.kits.size() << '\n';
    for (std::size_t i = 0; i < image.kits.size(); ++i) {
        const auto& kit = image.kits[i];
        const std::string name(kit.begin() + 288, kit.begin() + 294);
        std::cout << "  U" << std::setw(2) << std::setfill('0') << i << ": " << name << '\n';
    }
    std::cout << "Setup: " << image.setup.size() << " bytes\n"
              << "Sequence: " << image.sequence.size() << " bytes\n"
              << "Chord: " << image.chord.size() << " bytes\n";
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 3 || (std::string_view(argv[1]) != "inspect"
                      && std::string_view(argv[1]) != "validate")) {
        std::cerr << "Usage: bdr5_cli <inspect|validate> <backup.dr5x|backup.syx|backup.dr5>\n";
        return 2;
    }

    try {
        const auto path = std::filesystem::path(argv[2]);
        const auto bytes = bdr5::files::readBinaryFile(path);
        const auto extension = lowercase(path.extension().string());

        bdr5::domain::MemoryImage image;
        if (extension == ".syx") {
            const auto messages = bdr5::files::parseConcatenatedSysEx(bytes);
            image = bdr5::domain::fromFullDump(messages);
            std::cout << "Valid DR-5 SysEx: " << messages.size() << " messages, "
                      << bytes.size() << " file bytes\n";
        } else if (extension == ".dr5") {
            const auto document = bdr5::files::parseLegacyFile(bytes);
            image = document.image;
            std::cout << "Valid legacy DR-5 file: " << bytes.size() << " bytes\n";
        } else if (extension == ".dr5x") {
            const auto archive = bdr5::files::parseDr5x(bytes);
            image = archive.image;
            std::cout << "Valid DR5X v" << archive.version << " archive: "
                      << archive.sysexPayload.size() << " payload bytes, device ID "
                      << archive.displayedDeviceId << "\n";
        } else {
            throw std::runtime_error("supported extensions are .dr5x, .syx, and .dr5");
        }

        if (std::string_view(argv[1]) == "inspect")
            printImageSummary(image);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Invalid backup: " << error.what() << '\n';
        return 1;
    }
}
