#include "files/LegacyFile.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace bdr5::files {
namespace {

constexpr std::size_t kNameOffset = 0;
constexpr std::size_t kInstrumentOffset = 7;
constexpr std::size_t kLevelOffset = 40;
constexpr std::size_t kPanOffset = 73;
constexpr std::size_t kPitchOffset = 106;
constexpr std::size_t kOctaveOffset = 166;
constexpr std::size_t kDecayOffset = 172;
constexpr std::size_t kNoteOffset = 238;
constexpr std::size_t kNoteTextOffset = 298;

constexpr std::size_t kWireInstrumentOffset = 0;
constexpr std::size_t kWirePitchOffset = 66;
constexpr std::size_t kWireOctaveOffset = 126;
constexpr std::size_t kWireNoteOffset = 129;
constexpr std::size_t kWireLevelOffset = 189;
constexpr std::size_t kWirePanOffset = 222;
constexpr std::size_t kWireDecayOffset = 255;
constexpr std::size_t kWireNameOffset = 288;

std::int16_t readI16(std::span<const protocol::Byte, kLegacyKitSize> bytes,
                     std::size_t offset)
{
    const auto value = static_cast<std::uint16_t>(bytes[offset])
                     | static_cast<std::uint16_t>(bytes[offset + 1U] << 8U);
    return static_cast<std::int16_t>(value);
}

void writeI16(std::array<protocol::Byte, kLegacyKitSize>& bytes,
              std::size_t offset, std::int16_t value)
{
    const auto raw = static_cast<std::uint16_t>(value);
    bytes[offset] = static_cast<protocol::Byte>(raw & 0xffU);
    bytes[offset + 1U] = static_cast<protocol::Byte>((raw >> 8U) & 0xffU);
}

protocol::Byte combineNibbles(protocol::Byte upper, protocol::Byte lower,
                              const char* field)
{
    if (upper > 0x0f || lower > 0x0f)
        throw protocol::ProtocolError(std::string(field) + " contains a non-nibble value");
    return static_cast<protocol::Byte>((upper << 4U) | lower);
}

void splitNibbles(protocol::Byte value, protocol::Byte& upper, protocol::Byte& lower)
{
    upper = static_cast<protocol::Byte>(value >> 4U);
    lower = static_cast<protocol::Byte>(value & 0x0fU);
}

void requireRange(int value, int minimum, int maximum, const char* field)
{
    if (value < minimum || value > maximum)
        throw protocol::ProtocolError(std::string(field) + " is outside its encoded range");
}

std::array<protocol::Byte, 180> makeNoteText(const domain::WireKit& wire)
{
    constexpr char digits[] = "0123456789ABCDEF";
    std::array<protocol::Byte, 180> text {};
    for (std::size_t i = 0; i < 60; ++i) {
        const auto value = wire[kWireNoteOffset + i];
        text[i * 3U] = static_cast<protocol::Byte>(digits[value >> 4U]);
        text[i * 3U + 1U] = static_cast<protocol::Byte>(digits[value & 0x0fU]);
        text[i * 3U + 2U] = static_cast<protocol::Byte>(' ');
    }
    return text;
}

protocol::Byte hexDigit(protocol::Byte character)
{
    if (character >= '0' && character <= '9')
        return static_cast<protocol::Byte>(character - '0');
    if (character >= 'A' && character <= 'F')
        return static_cast<protocol::Byte>(character - 'A' + 10);
    throw protocol::ProtocolError("legacy kit note text contains a non-hex character");
}

void decodeNoteText(std::span<const protocol::Byte, kLegacyKitSize> legacy,
                    domain::WireKit& wire)
{
    if (legacy[kNoteTextOffset] != 180U)
        throw protocol::ProtocolError("legacy kit note text must contain 180 characters");
    for (std::size_t i = 0; i < 60; ++i) {
        const auto offset = kNoteTextOffset + 1U + i * 3U;
        if (legacy[offset + 2U] != ' ')
            throw protocol::ProtocolError("legacy kit note text has invalid separators");
        wire[kWireNoteOffset + i] = static_cast<protocol::Byte>(
            (hexDigit(legacy[offset]) << 4U) | hexDigit(legacy[offset + 1U]));
    }
}

LegacyKit wireKitToLegacyImpl(const domain::WireKit& wire, const LegacyKit* legacyTemplate)
{
    LegacyKit legacy = legacyTemplate != nullptr ? *legacyTemplate : LegacyKit {};
    legacy[kNameOffset] = 6;
    std::copy_n(wire.begin() + kWireNameOffset, 6, legacy.begin() + 1);

    for (std::size_t i = 0; i < 33; ++i)
        legacy[kInstrumentOffset + i] = combineNibbles(
            wire[kWireInstrumentOffset + i * 2U],
            wire[kWireInstrumentOffset + i * 2U + 1U], "wire kit instrument");

    std::copy_n(wire.begin() + kWireLevelOffset, 33, legacy.begin() + kLevelOffset);
    std::copy_n(wire.begin() + kWirePanOffset, 33, legacy.begin() + kPanOffset);

    for (std::size_t i = 0; i < 30; ++i) {
        const auto encoded = combineNibbles(wire[kWirePitchOffset + i * 2U],
                                            wire[kWirePitchOffset + i * 2U + 1U],
                                            "wire kit pitch");
        writeI16(legacy, kPitchOffset + i * 2U,
                 static_cast<std::int16_t>((static_cast<int>(encoded) - 128) * 10));
    }

    for (std::size_t i = 0; i < 3; ++i) {
        requireRange(wire[kWireOctaveOffset + i], 0, 2, "wire kit octave shift");
        writeI16(legacy, kOctaveOffset + i * 2U,
                 static_cast<std::int16_t>(static_cast<int>(wire[kWireOctaveOffset + i]) - 1));
    }

    for (std::size_t i = 0; i < 33; ++i) {
        const auto value = wire[kWireDecayOffset + i];
        requireRange(value, 0x21, 0x5f, "wire kit decay/release");
        writeI16(legacy, kDecayOffset + i * 2U,
                 static_cast<std::int16_t>(static_cast<int>(value) - 0x40));
    }

    bool preserveTemplateNotes = legacyTemplate != nullptr;
    if (legacyTemplate != nullptr) {
        for (std::size_t i = 0; i < 30; ++i) {
            const auto wireNote = combineNibbles(wire[kWireNoteOffset + i * 2U],
                                                 wire[kWireNoteOffset + i * 2U + 1U],
                                                 "wire kit note");
            if (readI16(*legacyTemplate, kNoteOffset + i * 2U) != wireNote) {
                preserveTemplateNotes = false;
                break;
            }
        }
    }

    if (!preserveTemplateNotes) {
        for (std::size_t i = 0; i < 30; ++i) {
            const auto note = combineNibbles(wire[kWireNoteOffset + i * 2U],
                                             wire[kWireNoteOffset + i * 2U + 1U],
                                             "wire kit note");
            writeI16(legacy, kNoteOffset + i * 2U, note);
        }
    }

    for (std::size_t i = 0; i < 33; ++i) {
        requireRange(wire[kWireLevelOffset + i], 0, 0x0f, "wire kit level");
        requireRange(wire[kWirePanOffset + i], 0, 0x0e, "wire kit pan");
    }

    const auto noteText = makeNoteText(wire);
    legacy[kNoteTextOffset] = static_cast<protocol::Byte>(noteText.size());
    std::copy(noteText.begin(), noteText.end(), legacy.begin() + kNoteTextOffset + 1U);
    std::fill(legacy.begin() + kNoteTextOffset + 1U + noteText.size(), legacy.end(),
              protocol::Byte {0});
    return legacy;
}

} // namespace

domain::WireKit legacyKitToWire(std::span<const protocol::Byte, kLegacyKitSize> legacy)
{
    domain::WireKit wire {};
    if (legacy[kNameOffset] != 6U)
        throw protocol::ProtocolError("legacy kit name must contain six characters");
    std::copy_n(legacy.begin() + 1, 6, wire.begin() + kWireNameOffset);

    for (std::size_t i = 0; i < 33; ++i)
        splitNibbles(legacy[kInstrumentOffset + i],
                     wire[kWireInstrumentOffset + i * 2U],
                     wire[kWireInstrumentOffset + i * 2U + 1U]);

    std::copy_n(legacy.begin() + kLevelOffset, 33, wire.begin() + kWireLevelOffset);
    std::copy_n(legacy.begin() + kPanOffset, 33, wire.begin() + kWirePanOffset);

    for (std::size_t i = 0; i < 30; ++i) {
        const auto pitch = readI16(legacy, kPitchOffset + i * 2U);
        if (pitch % 10 != 0)
            throw protocol::ProtocolError("legacy kit pitch is not a multiple of ten cents");
        const auto encoded = pitch / 10 + 128;
        requireRange(encoded, 0x3a, 0xc6, "legacy kit pitch");
        splitNibbles(static_cast<protocol::Byte>(encoded),
                     wire[kWirePitchOffset + i * 2U],
                     wire[kWirePitchOffset + i * 2U + 1U]);
    }

    for (std::size_t i = 0; i < 33; ++i) {
        const auto decay = static_cast<int>(readI16(legacy, kDecayOffset + i * 2U));
        requireRange(decay, -31, 31, "legacy kit decay/release");
        wire[kWireDecayOffset + i] = static_cast<protocol::Byte>(decay + 0x40);
    }

    for (std::size_t i = 0; i < 30; ++i) {
        const auto note = static_cast<int>(readI16(legacy, kNoteOffset + i * 2U));
        requireRange(note, 0, 255, "legacy kit note");
        splitNibbles(static_cast<protocol::Byte>(note),
                     wire[kWireNoteOffset + i * 2U],
                     wire[kWireNoteOffset + i * 2U + 1U]);
    }

    for (std::size_t i = 0; i < 3; ++i) {
        const auto octave = static_cast<int>(readI16(legacy, kOctaveOffset + i * 2U));
        requireRange(octave, -1, 1, "legacy kit octave shift");
        wire[kWireOctaveOffset + i] = static_cast<protocol::Byte>(octave + 1);
    }

    for (std::size_t i = 0; i < 33; ++i) {
        requireRange(wire[kWireLevelOffset + i], 0, 0x0f, "legacy kit level");
        requireRange(wire[kWirePanOffset + i], 0, 0x0e, "legacy kit pan");
    }

    domain::WireKit noteTextWire = wire;
    decodeNoteText(legacy, noteTextWire);
    if (!std::equal(noteTextWire.begin() + kWireNoteOffset,
                    noteTextWire.begin() + kWireNoteOffset + 60U,
                    wire.begin() + kWireNoteOffset))
        throw protocol::ProtocolError("legacy kit note text does not match decoded note values");

    return wire;
}

LegacyKit
wireKitToLegacy(const domain::WireKit& wire)
{
    return wireKitToLegacyImpl(wire, nullptr);
}

LegacyKit wireKitToLegacy(const domain::WireKit& wire, const LegacyKit& legacyTemplate)
{
    return wireKitToLegacyImpl(wire, &legacyTemplate);
}

LegacyDocument parseLegacyFile(std::span<const protocol::Byte> bytes)
{
    if (bytes.size() != kLegacyFileSize)
        throw protocol::ProtocolError("legacy DR-5 file must be exactly 52,933 bytes");

    LegacyDocument document;
    std::size_t offset = 0;
    for (std::size_t i = 0; i < document.image.kits.size(); ++i) {
        std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(offset), kLegacyKitSize,
                    document.kitTemplates[i].begin());
        document.image.kits[i] = legacyKitToWire(document.kitTemplates[i]);
        offset += kLegacyKitSize;
    }

    document.image.sequence.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                                   bytes.begin() + static_cast<std::ptrdiff_t>(offset + domain::kSequenceSize));
    offset += domain::kSequenceSize;
    document.image.chord.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                                bytes.begin() + static_cast<std::ptrdiff_t>(offset + domain::kChordSize));
    offset += domain::kChordSize;

    if (bytes[offset++] != domain::kSetupSize)
        throw protocol::ProtocolError("legacy setup block has an invalid length");
    std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(offset), domain::kSetupSize,
                document.image.setup.begin());
    return document;
}

std::vector<protocol::Byte> serializeLegacyFile(const LegacyDocument& document)
{
    const auto& image = document.image;
    if (image.sequence.size() != domain::kSequenceSize
        || image.chord.size() != domain::kChordSize)
        throw protocol::ProtocolError("memory image has invalid sequence or chord size");

    std::vector<protocol::Byte> bytes;
    bytes.reserve(kLegacyFileSize);
    for (std::size_t i = 0; i < image.kits.size(); ++i) {
        const auto legacy = wireKitToLegacy(image.kits[i], document.kitTemplates[i]);
        bytes.insert(bytes.end(), legacy.begin(), legacy.end());
    }
    bytes.insert(bytes.end(), image.sequence.begin(), image.sequence.end());
    bytes.insert(bytes.end(), image.chord.begin(), image.chord.end());
    bytes.push_back(static_cast<protocol::Byte>(image.setup.size()));
    bytes.insert(bytes.end(), image.setup.begin(), image.setup.end());
    return bytes;
}

} // namespace bdr5::files
