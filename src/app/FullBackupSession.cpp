#include "app/FullBackupSession.h"

#include "protocol/Dr5Dump.h"

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace bdr5::app {
namespace {

struct KitBlock {
    std::array<protocol::Byte, 2> suffix;
    std::size_t wireOffset;
    std::size_t size;
    const char* name;
};

constexpr std::array<KitBlock, 8> kKitBlocks {{
    {{{0x00, 0x00}}, 0, 66, "instruments"},
    {{{0x01, 0x00}}, 66, 60, "pitch"},
    {{{0x02, 0x1e}}, 126, 3, "octave"},
    {{{0x03, 0x00}}, 129, 60, "notes"},
    {{{0x04, 0x00}}, 189, 33, "levels"},
    {{{0x05, 0x00}}, 222, 33, "pan"},
    {{{0x06, 0x00}}, 255, 33, "decay"},
    {{{0x07, 0x00}}, 288, 6, "name"},
}};

constexpr std::size_t kTotalPayloadBytes = domain::kUserKitCount * domain::kWireKitSize
                                         + domain::kSetupSize + domain::kChordSize
                                         + domain::kSequenceSize;

std::string addressText(protocol::Address address)
{
    std::ostringstream output;
    output << std::hex << std::setfill('0') << std::setw(2)
           << static_cast<unsigned>(address.bytes[0]) << ' ' << std::setw(2)
           << static_cast<unsigned>(address.bytes[1]) << ' ' << std::setw(2)
           << static_cast<unsigned>(address.bytes[2]);
    return output.str();
}

} // namespace

FullBackupSession::FullBackupSession(transport::MidiTransport& transport,
                                     const protocol::Clock& clock,
                                     protocol::Byte wireDeviceId,
                                     protocol::ReadSession::Options options,
                                     bool skipUnavailableChords)
    : transport_(transport), clock_(clock), wireDeviceId_(wireDeviceId), options_(options),
      skipUnavailableChords_(skipUnavailableChords), requests_(makeRequests())
{
    static_cast<void>(protocol::wireDeviceIdToDisplayed(wireDeviceId));
    image_.sequence.resize(domain::kSequenceSize);
    image_.chord.resize(domain::kChordSize);
}

std::vector<FullBackupSession::Request> FullBackupSession::makeRequests()
{
    std::vector<Request> requests;
    requests.reserve(133U);
    const auto append = [&requests](protocol::Address address, std::size_t responseSize,
                                    protocol::Address requestSize, Target target,
                                    std::size_t targetIndex, std::size_t targetOffset,
                                    std::string label, bool countsTowardProgress = true) {
        requests.push_back({address, responseSize, requestSize, target, targetIndex,
                            targetOffset, std::move(label), countsTowardProgress});
    };

    append({{0x10, 0x00, 0x0f}}, 1, {{0x00, 0x00, 0x01}}, Target::readiness,
           0, 0, "Readiness probe", false);
    for (std::size_t kit = 0; kit < domain::kUserKitCount; ++kit) {
        for (const auto& block : kKitBlocks) {
            append({{static_cast<protocol::Byte>(kit), block.suffix[0], block.suffix[1]}},
                   block.size, protocol::Address::fromValue(
                       static_cast<std::uint32_t>(block.size)), Target::kit, kit,
                   block.wireOffset, "Kit " + std::to_string(kit + 1U) + " " + block.name);
        }
    }
    constexpr protocol::Address bulkTriggerSize {{0x01, 0x00, 0x00}};
    append({{0x20, 0x00, 0x00}}, domain::kSequenceSize, bulkTriggerSize,
           Target::sequence, 0, 0, "Sequences bulk trigger");
    append({{0x10, 0x00, 0x0f}}, 1, {{0x00, 0x00, 0x01}}, Target::readiness,
           0, 0, "Readiness probe before Chords", false);
    append({{0x30, 0x00, 0x00}}, domain::kChordSize, bulkTriggerSize,
           Target::chord, 0, 0, "Chords bulk trigger");
    append({{0x10, 0x00, 0x00}}, domain::kSetupSize,
           protocol::Address::fromValue(domain::kSetupSize), Target::setup,
           0, 0, "Setup");
    return requests;
}

void FullBackupSession::start()
{
    if (state_ != BackupState::idle)
        throw protocol::ProtocolError("backup session has already been started");
    state_ = BackupState::reading;
    trace_.add(clock_.now(), TraceDirection::diagnostic, "Full read started");
    beginRequest();
}

void FullBackupSession::beginRequest()
{
    const auto& request = requests_.at(requestIndex_);
    current_ = std::make_unique<protocol::ReadSession>(
        transport_, clock_, wireDeviceId_, request.address, request.size,
        protocol::ReadSession::Options {options_.timeout, options_.maximumRetries,
                                        request.requestSize,
                                        request.target == Target::sequence
                                            || request.target == Target::chord});
    recordRequest("RQ1 " + request.label);
    current_->start();
    recordedAttempts_ = current_->attempts();
    syncFailure();
}

void FullBackupSession::recordRequest(std::string description)
{
    const auto& request = requests_.at(requestIndex_);
    const auto message = protocol::makeRq1(
        wireDeviceId_, request.address,
        request.requestSize);
    const auto bytes = protocol::serializeMessage(message);
    trace_.add(clock_.now(), TraceDirection::sent,
               std::move(description) + " @ " + addressText(request.address), bytes);
}

void FullBackupSession::onMessage(const protocol::Message& message)
{
    if (state_ != BackupState::reading)
        return;
    const auto bytes = protocol::serializeMessage(message);
    trace_.add(clock_.now(), TraceDirection::received,
               "DT1 @ " + addressText(message.address), bytes);
    const auto alreadyHadGap = current_->gapDetected();
    current_->onMessage(message);
    if (!alreadyHadGap && current_->gapDetected()) {
        trace_.add(clock_.now(), TraceDirection::diagnostic,
                   "WARNING: gap in DR-5 data; draining current response before retry");
    }
    if (current_->attempts() > recordedAttempts_) {
        recordRequest("RQ1 retry " + std::to_string(current_->attempts() - 1U));
        recordedAttempts_ = current_->attempts();
    }
    syncFailure();
    if (state_ == BackupState::reading
        && current_->state() == protocol::ReadState::complete)
        finishRequest();
}

void FullBackupSession::finishRequest()
{
    const auto& request = requests_.at(requestIndex_);
    const auto data = current_->data();
    switch (request.target) {
    case Target::readiness:
        if (data.size() != 1U || data.front() != 0U) {
            state_ = BackupState::failed;
            error_ = "DR-5 readiness probe returned an unexpected value";
            trace_.add(clock_.now(), TraceDirection::diagnostic, "ERROR: " + error_);
            current_.reset();
            return;
        }
        break;
    case Target::kit:
        std::copy(data.begin(), data.end(),
                  image_.kits[request.targetIndex].begin()
                    + static_cast<std::ptrdiff_t>(request.targetOffset));
        break;
    case Target::setup:
        std::copy(data.begin(), data.end(), image_.setup.begin());
        break;
    case Target::chord:
        std::copy(data.begin(), data.end(), image_.chord.begin()
                  + static_cast<std::ptrdiff_t>(request.targetOffset));
        break;
    case Target::sequence:
        std::copy(data.begin(), data.end(), image_.sequence.begin()
                  + static_cast<std::ptrdiff_t>(request.targetOffset));
        break;
    }

    if (request.countsTowardProgress)
        completedBytes_ += request.size;
    ++requestIndex_;
    if (requestIndex_ == requests_.size()) {
        current_.reset();
        state_ = chordsMissing_ ? BackupState::incomplete : BackupState::complete;
        trace_.add(clock_.now(), TraceDirection::diagnostic,
                   chordsMissing_ ? "Read complete but Chords are unavailable"
                                  : "Full read complete");
        return;
    }
    beginRequest();
}

void FullBackupSession::tick()
{
    if (state_ != BackupState::reading)
        return;
    current_->tick();
    if (current_->attempts() > recordedAttempts_) {
        recordRequest("RQ1 retry " + std::to_string(current_->attempts() - 1U));
        recordedAttempts_ = current_->attempts();
    }
    syncFailure();
}

void FullBackupSession::cancel()
{
    if (state_ != BackupState::reading)
        return;
    current_->cancel();
    state_ = BackupState::cancelled;
    error_.clear();
    trace_.add(clock_.now(), TraceDirection::diagnostic, "Full read cancelled");
}

void FullBackupSession::onDisconnect()
{
    if (state_ != BackupState::reading)
        return;
    current_->onDisconnect();
    syncFailure();
}

void FullBackupSession::syncFailure()
{
    if (current_ && current_->state() == protocol::ReadState::failed) {
        if (skipUnavailableChords_
            && requests_.at(requestIndex_).target == Target::chord) {
            skipRemainingChords();
            return;
        }
        state_ = BackupState::failed;
        error_ = current_->error();
        trace_.add(clock_.now(), TraceDirection::diagnostic, "ERROR: " + error_);
    }
}

void FullBackupSession::skipRemainingChords()
{
    chordsMissing_ = true;
    trace_.add(clock_.now(), TraceDirection::diagnostic,
               "WARNING: Chords did not respond; skipping Chords and continuing read");
    while (requestIndex_ < requests_.size()
           && requests_[requestIndex_].target == Target::chord) {
        if (requests_[requestIndex_].countsTowardProgress)
            completedBytes_ += requests_[requestIndex_].size;
        ++requestIndex_;
    }
    current_.reset();
    if (requestIndex_ == requests_.size()) {
        state_ = BackupState::incomplete;
        return;
    }
    beginRequest();
}

double FullBackupSession::progress() const
{
    const auto partial = current_ && state_ == BackupState::reading
                         && requests_.at(requestIndex_).countsTowardProgress
                       ? current_->data().size() : 0U;
    return static_cast<double>(completedBytes_ + partial)
         / static_cast<double>(kTotalPayloadBytes);
}

std::string FullBackupSession::currentRegion() const
{
    if (state_ != BackupState::reading)
        return {};
    return requests_.at(requestIndex_).label;
}

const domain::MemoryImage& FullBackupSession::image() const
{
    if (state_ != BackupState::complete)
        throw std::logic_error("backup image is unavailable until the read completes");
    return image_;
}

} // namespace bdr5::app
