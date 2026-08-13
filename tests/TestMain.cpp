#include "app/FullBackupSession.h"
#include "app/PanelDumpReceiver.h"
#include "domain/MemoryImage.h"
#include "files/AtomicFile.h"
#include "files/Dr5xArchive.h"
#include "files/LegacyFile.h"
#include "files/Sha256.h"
#include "files/SysExFile.h"
#include "protocol/RolandSysEx.h"
#include "protocol/Dr5Dump.h"
#include "protocol/ReadSession.h"
#include "protocol/SysExStreamParser.h"
#include "transport/SimulatedMidiTransport.h"
#include "transport/SimulatedDr5.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Test = std::pair<const char*, std::function<void()>>;
using namespace std::chrono_literals;

class FakeClock final : public bdr5::protocol::Clock {
public:
    [[nodiscard]] TimePoint now() const override { return now_; }
    void advance(std::chrono::milliseconds amount) { now_ += amount; }

private:
    TimePoint now_ {0};
};

class FakeFileOperations final : public bdr5::files::AtomicFileOperations {
public:
    enum class Failure { none, write, corruptRead, move };

    [[nodiscard]] bool exists(const std::filesystem::path& path) const override
    {
        return files.contains(path.string());
    }

    void write(const std::filesystem::path& path,
               std::span<const bdr5::protocol::Byte> bytes) override
    {
        if (failure == Failure::write)
            throw std::runtime_error("simulated write failure");
        files[path.string()] = {bytes.begin(), bytes.end()};
    }

    [[nodiscard]] std::vector<bdr5::protocol::Byte>
    read(const std::filesystem::path& path) const override
    {
        auto bytes = files.at(path.string());
        if (failure == Failure::corruptRead && !bytes.empty())
            bytes.front() ^= 1U;
        return bytes;
    }

    void move(const std::filesystem::path& source,
              const std::filesystem::path& destination) override
    {
        if (failure == Failure::move)
            throw std::runtime_error("simulated move failure");
        files[destination.string()] = files.at(source.string());
        files.erase(source.string());
    }

    void remove(const std::filesystem::path& path) noexcept override
    {
        files.erase(path.string());
    }

    Failure failure = Failure::none;
    std::map<std::string, std::vector<bdr5::protocol::Byte>> files;
};

void require(bool condition, const char* expression)
{
    if (!condition)
        throw std::runtime_error(std::string("requirement failed: ") + expression);
}

#define REQUIRE(...) require(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__)

template <typename Function>
void requireThrows(Function&& function)
{
    try {
        function();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error("expected an exception");
}

void testAddressArithmetic()
{
    using bdr5::protocol::Address;
    REQUIRE(Address {{0x00, 0x7f, 0x7f}}.added(1) == Address {{0x01, 0x00, 0x00}});
    REQUIRE(Address {{0x20, 0x7e, 0x56}}.added(242) == Address {{0x21, 0x00, 0x48}});
    REQUIRE(Address::fromValue(Address {{0x30, 0x05, 0x56}}.value())
            == Address {{0x30, 0x05, 0x56}});
    requireThrows([] { static_cast<void>(Address {{0x7f, 0x7f, 0x7f}}.added(1)); });
}

void testDeviceIds()
{
    using namespace bdr5::protocol;
    REQUIRE(displayedDeviceIdToWire(10) == 0x09);
    REQUIRE(wireDeviceIdToDisplayed(0x09) == 10);
    requireThrows([] { static_cast<void>(displayedDeviceIdToWire(0)); });
    requireThrows([] { static_cast<void>(displayedDeviceIdToWire(33)); });
}

void testManualChecksumExamples()
{
    using namespace bdr5::protocol;
    constexpr std::array<Byte, 4> dt1Input {0x01, 0x05, 0x01, 0x00};
    REQUIRE(checksum(dt1Input) == 0x79);
    constexpr std::array<Byte, 6> rq1Input {0x02, 0x00, 0x40, 0x00, 0x00, 0x02};
    REQUIRE(checksum(rq1Input) == 0x3c);
    constexpr std::array<Byte, 2> zeroRemainder {0x40, 0x40};
    REQUIRE(checksum(zeroRemainder) == 0x00);
}

void testMessageRoundTrip()
{
    using namespace bdr5::protocol;
    constexpr std::array<Byte, 4> payload {0x01, 0x02, 0x03, 0x04};
    const auto expected = makeDt1(0x09, Address {{0x20, 0x00, 0x00}}, payload);
    const auto bytes = serializeMessage(expected);
    REQUIRE(parseMessage(bytes) == expected);

    auto corrupt = bytes;
    corrupt[8] ^= 1U;
    requireThrows([&] { static_cast<void>(parseMessage(corrupt)); });
}

void testStreamingParser()
{
    using namespace bdr5::protocol;
    constexpr std::array<Byte, 3> payload {0x01, 0x02, 0x03};
    const auto message = serializeMessage(makeDt1(0x09, {{0x10, 0x00, 0x00}}, payload));

    SysExStreamParser parser;
    const auto first = parser.feed(std::span(message).first(5));
    REQUIRE(first.empty());
    REQUIRE(parser.hasPartialMessage());

    std::vector<Byte> remainder {0xfe};
    remainder.insert(remainder.end(), message.begin() + 5, message.end());
    remainder.push_back(0xfe);
    const auto completed = parser.feed(remainder);
    REQUIRE(completed.size() == 1U);
    REQUIRE(completed.front().data == std::vector<Byte>(payload.begin(), payload.end()));
    REQUIRE(parser.ignoredRealtimeBytes() == 2U);
    REQUIRE(!parser.hasPartialMessage());

    auto malformed = message;
    malformed[8] ^= 1U;
    const auto ignored = parser.feed(malformed);
    REQUIRE(ignored.empty());
    REQUIRE(parser.malformedMessages() == 1U);

    std::vector<Byte> combined = message;
    combined.insert(combined.end(), message.begin(), message.end());
    REQUIRE(parser.feed(combined).size() == 2U);
}

void testReadSessionSuccessAndDuplicate()
{
    using namespace bdr5;
    transport::SimulatedMidiTransport transport;
    FakeClock clock;
    protocol::ReadSession session(transport, clock, 0x09, {{0x10, 0x00, 0x00}}, 6,
                                  {{100ms}, 1});
    session.start();
    REQUIRE(session.state() == protocol::ReadState::waiting);
    REQUIRE(transport.sentMessages().size() == 1U);
    REQUIRE(protocol::parseMessage(transport.sentMessages().front()).command
            == protocol::kRq1Command);

    constexpr std::array<protocol::Byte, 3> first {1, 2, 3};
    constexpr std::array<protocol::Byte, 3> second {4, 5, 6};
    const auto firstMessage = protocol::makeDt1(0x09, {{0x10, 0x00, 0x00}}, first);
    session.onMessage(firstMessage);
    session.onMessage(firstMessage);
    REQUIRE(session.duplicates() == 1U);
    session.onMessage(protocol::makeDt1(0x09, {{0x10, 0x00, 0x03}}, second));
    REQUIRE(session.state() == protocol::ReadState::complete);
    constexpr std::array<protocol::Byte, 6> expected {1, 2, 3, 4, 5, 6};
    REQUIRE(session.data().size() == expected.size());
    REQUIRE(std::equal(session.data().begin(), session.data().end(), expected.begin()));
}

void testReadSessionFailuresAndRetry()
{
    using namespace bdr5;
    transport::SimulatedMidiTransport transport;
    FakeClock clock;
    protocol::ReadSession session(transport, clock, 0x09, {{0x20, 0x00, 0x00}}, 4,
                                  {{50ms}, 1});
    session.start();
    clock.advance(50ms);
    session.tick();
    REQUIRE(session.state() == protocol::ReadState::waiting);
    REQUIRE(session.attempts() == 2U);
    REQUIRE(transport.sentMessages().size() == 2U);
    clock.advance(50ms);
    session.tick();
    REQUIRE(session.state() == protocol::ReadState::failed);

    protocol::ReadSession reordered(transport, clock, 0x09, {{0x20, 0x00, 0x00}}, 4,
                                    {{50ms}, 0});
    reordered.start();
    constexpr std::array<protocol::Byte, 2> data {1, 2};
    reordered.onMessage(protocol::makeDt1(0x09, {{0x20, 0x00, 0x02}}, data));
    REQUIRE(reordered.state() == protocol::ReadState::waiting);
    reordered.onMessage(protocol::makeDt1(0x09, {{0x20, 0x00, 0x00}}, data));
    REQUIRE(reordered.state() == protocol::ReadState::waiting);
    reordered.onMessage(protocol::makeDt1(0x09, {{0x20, 0x00, 0x02}}, data));
    REQUIRE(reordered.state() == protocol::ReadState::complete);
    constexpr std::array<protocol::Byte, 4> reorderedExpected {1, 2, 1, 2};
    REQUIRE(std::equal(reordered.data().begin(), reordered.data().end(),
                       reorderedExpected.begin()));

    protocol::ReadSession missing(transport, clock, 0x09, {{0x20, 0x00, 0x00}}, 4,
                                  {{50ms}, 0});
    missing.start();
    missing.onMessage(protocol::makeDt1(0x09, {{0x20, 0x00, 0x02}}, data));
    clock.advance(50ms);
    missing.tick();
    REQUIRE(missing.state() == protocol::ReadState::failed);
    REQUIRE(missing.error().find("gap") != std::string::npos);

    protocol::ReadSession conflicting(transport, clock, 0x09,
                                      {{0x20, 0x00, 0x00}}, 4, {{50ms}, 0});
    conflicting.start();
    constexpr std::array<protocol::Byte, 3> original {1, 2, 3};
    constexpr std::array<protocol::Byte, 2> conflict {9, 3};
    conflicting.onMessage(protocol::makeDt1(0x09, {{0x20, 0x00, 0x00}}, original));
    conflicting.onMessage(protocol::makeDt1(0x09, {{0x20, 0x00, 0x01}}, conflict));
    REQUIRE(conflicting.state() == protocol::ReadState::failed);
    REQUIRE(conflicting.error().find("does not match") != std::string::npos);

    protocol::ReadSession cancelled(transport, clock, 0x09, {{0x20, 0x00, 0x00}}, 4,
                                    {{50ms}, 0});
    cancelled.start();
    cancelled.cancel();
    REQUIRE(cancelled.state() == protocol::ReadState::cancelled);

    protocol::ReadSession disconnected(transport, clock, 0x09, {{0x20, 0x00, 0x00}}, 4,
                                       {{50ms}, 0});
    disconnected.start();
    transport.disconnect();
    disconnected.tick();
    REQUIRE(disconnected.state() == protocol::ReadState::failed);
}

void testReferenceDump()
{
    using namespace bdr5;
    const auto path = std::filesystem::path(BDR5_SOURCE_DIR)
                    / "sysex_dumps" / "backup1.syx";
    const auto bytes = files::readBinaryFile(path);
    const auto messages = files::parseConcatenatedSysEx(bytes);

    REQUIRE(bytes.size() == 51'892U);
    REQUIRE(messages.size() == 312U);

    std::size_t payloadBytes = 0;
    for (const auto& message : messages) {
        REQUIRE(message.deviceId == 0x09);
        REQUIRE(message.modelId == protocol::kDr5ModelId);
        REQUIRE(message.command == protocol::kDt1Command);
        REQUIRE(protocol::hasValidChecksum(message));
        payloadBytes += message.data.size();
    }
    REQUIRE(payloadBytes == 48'772U);
    REQUIRE(files::serializeConcatenatedSysEx(messages) == bytes);
}

void testReferenceRegionsAndLegacyEquivalence()
{
    using namespace bdr5;
    const auto root = std::filesystem::path(BDR5_SOURCE_DIR);
    const auto syxBytes = files::readBinaryFile(root / "sysex_dumps" / "backup1.syx");
    const auto messages = files::parseConcatenatedSysEx(syxBytes);
    const auto dumpImage = domain::fromFullDump(messages);

    REQUIRE(dumpImage.kits.size() == 16U);
    REQUIRE(dumpImage.sequence.size() == 43'192U);
    REQUIRE(dumpImage.chord.size() == 852U);
    REQUIRE(dumpImage.setup.size() == 24U);

    const auto legacyBytes = files::readBinaryFile(root / "data" / "backup1.dr5");
    const auto legacyDocument = files::parseLegacyFile(legacyBytes);
    REQUIRE(legacyDocument.image.sequence == dumpImage.sequence);
    REQUIRE(legacyDocument.image.chord == dumpImage.chord);
    REQUIRE(legacyDocument.image.setup == dumpImage.setup);

    // The restored hardware dump differs from the Dr5Doc backup only in the
    // kit note-assignment block. Preserve this observed discrepancy until a
    // targeted hardware test establishes whether Dr5Doc or the DR-5 changes it.
    constexpr std::size_t wireNoteOffset = 129;
    constexpr std::size_t wireNoteSize = 60;
    std::size_t noteValueMismatches = 0;
    for (std::size_t kit = 0; kit < dumpImage.kits.size(); ++kit) {
        for (std::size_t byte = 0; byte < dumpImage.kits[kit].size(); ++byte) {
            if (byte >= wireNoteOffset && byte < wireNoteOffset + wireNoteSize)
                continue;
            REQUIRE(legacyDocument.image.kits[kit][byte] == dumpImage.kits[kit][byte]);
        }
        for (std::size_t note = 0; note < 30; ++note) {
            const auto offset = wireNoteOffset + note * 2U;
            const auto legacyValue = static_cast<unsigned>(legacyDocument.image.kits[kit][offset]) * 16U
                                   + legacyDocument.image.kits[kit][offset + 1U];
            const auto dumpValue = static_cast<unsigned>(dumpImage.kits[kit][offset]) * 16U
                                 + dumpImage.kits[kit][offset + 1U];
            noteValueMismatches += legacyValue != dumpValue ? 1U : 0U;
        }
    }
    REQUIRE(noteValueMismatches == 135U);

    const transport::SimulatedDr5 simulated(dumpImage, 0x09);
    const auto regeneratedMessages = simulated.makePanelBulkDump();
    REQUIRE(regeneratedMessages.size() == 312U);
    REQUIRE(files::serializeConcatenatedSysEx(regeneratedMessages) == syxBytes);
    REQUIRE(files::serializeLegacyFile(legacyDocument) == legacyBytes);

    for (std::size_t i = 0; i < legacyDocument.image.kits.size(); ++i) {
        const auto converted = files::wireKitToLegacy(
            legacyDocument.image.kits[i], legacyDocument.kitTemplates[i]);
        REQUIRE(converted == legacyDocument.kitTemplates[i]);
    }

    auto editedDocument = legacyDocument;
    editedDocument.image.kits[0][129] = 0x01;
    editedDocument.image.kits[0][130] = 0x00;
    const auto editedBytes = files::serializeLegacyFile(editedDocument);
    const auto reopened = files::parseLegacyFile(editedBytes);
    REQUIRE(reopened.image == editedDocument.image);
}

void testAllLegacyFilesRoundTrip()
{
    using namespace bdr5;
    const auto dataDirectory = std::filesystem::path(BDR5_SOURCE_DIR) / "data";
    std::size_t filesTested = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dataDirectory)) {
        if (entry.path().extension() != ".dr5")
            continue;
        const auto bytes = files::readBinaryFile(entry.path());
        const auto document = files::parseLegacyFile(bytes);
        REQUIRE(files::serializeLegacyFile(document) == bytes);
        ++filesTested;
    }
    REQUIRE(filesTested == 8U);
}

void testSha256KnownAnswer()
{
    using bdr5::protocol::Byte;
    const std::array<Byte, 3> abc {'a', 'b', 'c'};
    REQUIRE(bdr5::files::sha256Hex(abc)
            == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

void testDr5xArchiveRoundTripAndCorruption()
{
    using namespace bdr5;
    const auto root = std::filesystem::path(BDR5_SOURCE_DIR);
    const auto syx = files::readBinaryFile(root / "sysex_dumps" / "backup1.syx");
    const auto image = domain::fromFullDump(files::parseConcatenatedSysEx(syx));
    const auto bytes = files::serializeDr5x(image, 0x09, "2026-08-10T12:34:56Z");
    const auto archive = files::parseDr5x(bytes);
    REQUIRE(archive.version == 1U);
    REQUIRE(archive.displayedDeviceId == 10U);
    REQUIRE(archive.createdUtc == "2026-08-10T12:34:56Z");
    REQUIRE(archive.sysexPayload == syx);
    REQUIRE(archive.image == image);
    REQUIRE(archive.payloadSha256 == files::sha256Hex(syx));

    auto corrupt = bytes;
    corrupt.back() ^= 1U;
    requireThrows([&] { static_cast<void>(files::parseDr5x(corrupt)); });
    auto truncated = bytes;
    truncated.pop_back();
    requireThrows([&] { static_cast<void>(files::parseDr5x(truncated)); });
}

void testAtomicSaveAndFailures()
{
    using bdr5::protocol::Byte;
    constexpr std::array<Byte, 4> content {1, 2, 3, 4};
    const std::filesystem::path destination("backup.dr5x");
    const auto temporary = destination.string() + ".partial";

    FakeFileOperations success;
    bdr5::files::saveAtomically(destination, content, success);
    REQUIRE(success.files.at(destination.string()) == std::vector<Byte>(content.begin(), content.end()));
    REQUIRE(!success.files.contains(temporary));
    requireThrows([&] { bdr5::files::saveAtomically(destination, content, success); });

    for (const auto failure : {FakeFileOperations::Failure::write,
                               FakeFileOperations::Failure::corruptRead,
                               FakeFileOperations::Failure::move}) {
        FakeFileOperations operations;
        operations.failure = failure;
        requireThrows([&] { bdr5::files::saveAtomically(destination, content, operations); });
        REQUIRE(!operations.files.contains(destination.string()));
        REQUIRE(!operations.files.contains(temporary));
    }
}

void testFullBackupSessionAgainstSimulator()
{
    using namespace bdr5;
    const auto root = std::filesystem::path(BDR5_SOURCE_DIR);
    const auto syx = files::readBinaryFile(root / "sysex_dumps" / "backup1.syx");
    const auto expected = domain::fromFullDump(files::parseConcatenatedSysEx(syx));
    transport::SimulatedMidiTransport midi;
    transport::SimulatedDr5 device(expected, 0x09);
    FakeClock clock;
    app::FullBackupSession session(midi, clock, 0x09, {{100ms}, 1});
    session.start();

    std::size_t handledRequests = 0;
    std::vector<protocol::Message> requests;
    while (session.state() == app::BackupState::reading) {
        REQUIRE(handledRequests < midi.sentMessages().size());
        const auto request = protocol::parseMessage(midi.sentMessages()[handledRequests++]);
        requests.push_back(request);
        REQUIRE(request.command == protocol::kRq1Command);
        REQUIRE(request.data.size() == 3U);
        for (const auto& response : device.respondToRq1(request))
            session.onMessage(response);
    }

    REQUIRE(session.state() == app::BackupState::complete);
    REQUIRE(session.requestCount() == 133U);
    REQUIRE(session.completedRequests() == session.requestCount());
    REQUIRE(session.progress() == 1.0);
    REQUIRE(session.image() == expected);
    REQUIRE(midi.sentMessages().size() == 133U);
    REQUIRE(requests[0].address == protocol::Address {{0x10, 0x00, 0x0f}});
    REQUIRE(requests[0].data == std::vector<protocol::Byte>({0x00, 0x00, 0x01}));
    REQUIRE(midi.sentMessages()[0] == std::vector<protocol::Byte>({
        0xf0, 0x41, 0x09, 0x65, 0x11, 0x10, 0x00, 0x0f,
        0x00, 0x00, 0x01, 0x60, 0xf7}));
    REQUIRE(requests[129].address == protocol::Address {{0x20, 0x00, 0x00}});
    REQUIRE(requests[129].data == std::vector<protocol::Byte>({0x01, 0x00, 0x00}));
    REQUIRE(midi.sentMessages()[129] == std::vector<protocol::Byte>({
        0xf0, 0x41, 0x09, 0x65, 0x11, 0x20, 0x00, 0x00,
        0x01, 0x00, 0x00, 0x5f, 0xf7}));
    REQUIRE(requests[130].address == protocol::Address {{0x10, 0x00, 0x0f}});
    REQUIRE(requests[131].address == protocol::Address {{0x30, 0x00, 0x00}});
    REQUIRE(requests[131].data == std::vector<protocol::Byte>({0x01, 0x00, 0x00}));
    REQUIRE(midi.sentMessages()[131] == std::vector<protocol::Byte>({
        0xf0, 0x41, 0x09, 0x65, 0x11, 0x30, 0x00, 0x00,
        0x01, 0x00, 0x00, 0x4f, 0xf7}));
    REQUIRE(requests[132].address == protocol::Address {{0x10, 0x00, 0x00}});
    REQUIRE(requests[132].data == std::vector<protocol::Byte>({0x00, 0x00, 0x18}));
    REQUIRE(session.trace().events().size() > midi.sentMessages().size());
    REQUIRE(session.trace().toText().find("Full read complete") != std::string::npos);
}

void testFullBackupSessionSafeFailures()
{
    using namespace bdr5;
    FakeClock clock;
    transport::SimulatedMidiTransport midi;
    app::FullBackupSession wrongId(midi, clock, 0x08, {{10ms}, 0});
    wrongId.start();
    clock.advance(10ms);
    wrongId.tick();
    REQUIRE(wrongId.state() == app::BackupState::failed);
    REQUIRE(wrongId.error().find("timed out") != std::string::npos);
    for (const auto& bytes : midi.sentMessages())
        REQUIRE(protocol::parseMessage(bytes).command == protocol::kRq1Command);

    midi.clearSentMessages();
    midi.reconnect();
    app::FullBackupSession cancelled(midi, clock, 0x09, {{10ms}, 0});
    cancelled.start();
    cancelled.cancel();
    REQUIRE(cancelled.state() == app::BackupState::cancelled);

    midi.reconnect();
    app::FullBackupSession disconnected(midi, clock, 0x09, {{10ms}, 0});
    disconnected.start();
    midi.disconnect();
    disconnected.onDisconnect();
    REQUIRE(disconnected.state() == app::BackupState::failed);
    REQUIRE(disconnected.error().find("disconnected") != std::string::npos);
    requireThrows([&] { static_cast<void>(disconnected.image()); });

    midi.clearSentMessages();
    midi.reconnect();
    app::FullBackupSession badReadiness(midi, clock, 0x09, {{10ms}, 0});
    badReadiness.start();
    badReadiness.onMessage(protocol::makeDt1(
        0x09, {{0x10, 0x00, 0x0f}}, std::array<protocol::Byte, 1> {0x01}));
    REQUIRE(badReadiness.state() == app::BackupState::failed);
    REQUIRE(badReadiness.error().find("readiness") != std::string::npos);
    REQUIRE(badReadiness.progress() == 0.0);
    requireThrows([&] { static_cast<void>(badReadiness.image()); });
}

void testFullBackupSessionSkipsUnavailableChords()
{
    using namespace bdr5;
    const auto root = std::filesystem::path(BDR5_SOURCE_DIR);
    const auto syx = files::readBinaryFile(root / "sysex_dumps" / "backup1.syx");
    const auto expected = domain::fromFullDump(files::parseConcatenatedSysEx(syx));
    transport::SimulatedMidiTransport midi;
    transport::SimulatedDr5 device(expected, 0x09);
    FakeClock clock;
    app::FullBackupSession session(midi, clock, 0x09, {{10ms}, 0}, true);
    session.start();

    std::size_t handledRequests = 0;
    std::size_t sequenceRequests = 0;
    while (session.state() == app::BackupState::reading) {
        REQUIRE(handledRequests < midi.sentMessages().size());
        const auto request = protocol::parseMessage(midi.sentMessages()[handledRequests++]);
        if (request.address.bytes[0] == 0x30) {
            clock.advance(10ms);
            session.tick();
            continue;
        }
        const auto sequenceStart = protocol::Address {{0x20, 0x00, 0x00}}.value();
        if (request.address.value() >= sequenceStart
            && request.address.value() < sequenceStart + domain::kSequenceSize)
            ++sequenceRequests;
        for (const auto& response : device.respondToRq1(request))
            session.onMessage(response);
    }

    REQUIRE(session.state() == app::BackupState::incomplete);
    REQUIRE(session.chordsMissing());
    REQUIRE(session.progress() == 1.0);
    REQUIRE(sequenceRequests == 1U);
    REQUIRE(session.trace().toText().find("skipping Chords") != std::string::npos);
    requireThrows([&] { static_cast<void>(session.image()); });
}

void testFullBackupSessionRetriesDroppedBulkMessage()
{
    using namespace bdr5;
    const auto root = std::filesystem::path(BDR5_SOURCE_DIR);
    const auto syx = files::readBinaryFile(root / "sysex_dumps" / "backup1.syx");
    const auto expected = domain::fromFullDump(files::parseConcatenatedSysEx(syx));
    transport::SimulatedMidiTransport midi;
    transport::SimulatedDr5 device(expected, 0x09);
    FakeClock clock;
    app::FullBackupSession session(midi, clock, 0x09, {{10ms}, 1});
    session.start();

    std::size_t handledRequests = 0;
    unsigned sequenceAttempts = 0;
    while (session.state() == app::BackupState::reading) {
        if (handledRequests == midi.sentMessages().size()) {
            clock.advance(10ms);
            session.tick();
            continue;
        }

        const auto request = protocol::parseMessage(midi.sentMessages()[handledRequests++]);
        const auto responses = device.respondToRq1(request);
        if (request.address == protocol::Address {{0x20, 0x00, 0x00}}) {
            ++sequenceAttempts;
            for (std::size_t index = 0; index < responses.size(); ++index) {
                if ((sequenceAttempts == 1U && index == 160U)
                    || (sequenceAttempts == 2U && index == 5U))
                    continue;
                session.onMessage(responses[index]);
            }
        } else {
            for (const auto& response : responses)
                session.onMessage(response);
        }
    }

    REQUIRE(sequenceAttempts == 2U);
    REQUIRE(session.state() == app::BackupState::complete);
    REQUIRE(session.image() == expected);
    REQUIRE(clock.now() == protocol::Clock::TimePoint {0});
    REQUIRE(session.trace().toText().find("gap in DR-5 data") != std::string::npos);
    REQUIRE(session.trace().toText().find("RQ1 retry 1") != std::string::npos);
}

void testTransferTraceUsesRelativeTime()
{
    bdr5::app::TransferTrace trace;
    trace.add(bdr5::protocol::Clock::TimePoint {12'345},
              bdr5::app::TraceDirection::diagnostic, "start");
    trace.add(bdr5::protocol::Clock::TimePoint {12'387},
              bdr5::app::TraceDirection::diagnostic, "later");
    const auto text = trace.toText();
    REQUIRE(text.find("[+0 ms] INFO start") != std::string::npos);
    REQUIRE(text.find("[+42 ms] INFO later") != std::string::npos);
    REQUIRE(text.find("12345 ms") == std::string::npos);
}

void testPassivePanelDumpReceivers()
{
    using namespace bdr5;
    const auto root = std::filesystem::path(BDR5_SOURCE_DIR);
    const auto syx = files::readBinaryFile(root / "sysex_dumps" / "backup1.syx");
    const auto messages = files::parseConcatenatedSysEx(syx);
    const auto expected = domain::fromFullDump(messages);
    FakeClock clock;

    app::PanelDumpReceiver full(clock, 0x09, app::PanelDumpKind::full);
    full.start();
    full.onMessage(protocol::makeDt1(0x08, {{0x10, 0, 0}}, expected.setup));
    REQUIRE(full.payloadBytes() == 0U);
    for (const auto& message : messages)
        full.onMessage(message);
    REQUIRE(full.state() == app::PanelDumpState::complete);
    REQUIRE(full.progress() == 1.0);
    REQUIRE(full.image() == expected);
    REQUIRE(full.serializedSysEx() == syx);
    REQUIRE(full.trace().toText().find("no MIDI sent") != std::string::npos);

    app::PanelDumpReceiver sequence(clock, 0x09, app::PanelDumpKind::sequence);
    sequence.start();
    for (std::size_t i = 133; i < messages.size(); ++i)
        sequence.onMessage(messages[i]);
    REQUIRE(sequence.state() == app::PanelDumpState::complete);
    REQUIRE(sequence.payloadBytes() == domain::kSequenceSize);
    REQUIRE(sequence.messages().size() == 179U);
    requireThrows([&] { static_cast<void>(sequence.image()); });

    app::PanelDumpReceiver setup(clock, 0x09, app::PanelDumpKind::setup);
    setup.start();
    setup.onMessage(messages[128]);
    REQUIRE(setup.state() == app::PanelDumpState::complete);
    REQUIRE(setup.messages().size() == 1U);
}

void testPassivePanelDumpStallAndCancel()
{
    using namespace bdr5;
    const auto root = std::filesystem::path(BDR5_SOURCE_DIR);
    const auto messages = files::parseConcatenatedSysEx(
        files::readBinaryFile(root / "sysex_dumps" / "backup1.syx"));
    FakeClock clock;
    app::PanelDumpReceiver stalled(clock, 0x09, app::PanelDumpKind::sequence, 50ms);
    stalled.start();
    clock.advance(500ms);
    stalled.tick();
    REQUIRE(stalled.state() == app::PanelDumpState::receiving);
    stalled.onMessage(messages[133]);
    clock.advance(50ms);
    stalled.tick();
    REQUIRE(stalled.state() == app::PanelDumpState::failed);
    REQUIRE(stalled.error().find("stalled") != std::string::npos);
    requireThrows([&] { static_cast<void>(stalled.serializedSysEx()); });

    app::PanelDumpReceiver cancelled(clock, 0x09, app::PanelDumpKind::full);
    cancelled.start();
    cancelled.cancel();
    REQUIRE(cancelled.state() == app::PanelDumpState::cancelled);
}

} // namespace

int main()
{
    const std::vector<Test> tests {
        {"address arithmetic", testAddressArithmetic},
        {"device IDs", testDeviceIds},
        {"manual checksum examples", testManualChecksumExamples},
        {"message round trip", testMessageRoundTrip},
        {"streaming parser", testStreamingParser},
        {"read session success and duplicate", testReadSessionSuccessAndDuplicate},
        {"read session failures and retry", testReadSessionFailuresAndRetry},
        {"reference SysEx dump", testReferenceDump},
        {"reference regions and legacy equivalence", testReferenceRegionsAndLegacyEquivalence},
        {"all legacy files round trip", testAllLegacyFilesRoundTrip},
        {"SHA-256 known answer", testSha256KnownAnswer},
        {"DR5X archive round trip and corruption", testDr5xArchiveRoundTripAndCorruption},
        {"atomic save and failures", testAtomicSaveAndFailures},
        {"full backup session against simulator", testFullBackupSessionAgainstSimulator},
        {"full backup session safe failures", testFullBackupSessionSafeFailures},
        {"full backup session skips unavailable chords", testFullBackupSessionSkipsUnavailableChords},
        {"full backup retries dropped bulk message", testFullBackupSessionRetriesDroppedBulkMessage},
        {"transfer trace uses relative time", testTransferTraceUsesRelativeTime},
        {"passive panel dump receivers", testPassivePanelDumpReceivers},
        {"passive panel dump stall and cancel", testPassivePanelDumpStallAndCancel},
    };

    int failures = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            std::cout << "PASS: " << name << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "FAIL: " << name << ": " << error.what() << '\n';
        }
    }

    std::cout << tests.size() - static_cast<std::size_t>(failures) << '/'
              << tests.size() << " tests passed\n";
    return failures == 0 ? 0 : 1;
}
