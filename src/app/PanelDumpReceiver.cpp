#include "app/PanelDumpReceiver.h"

#include "files/SysExFile.h"

#include <stdexcept>

namespace bdr5::app {
namespace {

const char* kindName(PanelDumpKind kind)
{
    switch (kind) {
    case PanelDumpKind::full: return "FULL";
    case PanelDumpKind::sequence: return "SEQUENCE";
    case PanelDumpKind::setup: return "SETUP";
    }
    return "unknown";
}

} // namespace

PanelDumpReceiver::PanelDumpReceiver(const protocol::Clock& clock,
                                     protocol::Byte wireDeviceId,
                                     PanelDumpKind kind,
                                     std::chrono::milliseconds stallTimeout)
    : clock_(clock), wireDeviceId_(wireDeviceId), kind_(kind),
      stallTimeout_(stallTimeout)
{
    static_cast<void>(protocol::wireDeviceIdToDisplayed(wireDeviceId));
    if (stallTimeout_.count() <= 0)
        throw protocol::ProtocolError("panel dump stall timeout must be positive");
}

void PanelDumpReceiver::start()
{
    if (state_ != PanelDumpState::idle)
        throw protocol::ProtocolError("panel dump receiver has already been started");
    state_ = PanelDumpState::receiving;
    trace_.add(clock_.now(), TraceDirection::diagnostic,
               std::string("Passive ") + kindName(kind_) + " panel dump armed; no MIDI sent");
}

bool PanelDumpReceiver::isRelevant(const protocol::Message& message) const
{
    if (message.deviceId != wireDeviceId_ || message.modelId != protocol::kDr5ModelId
        || message.command != protocol::kDt1Command)
        return false;
    if (kind_ == PanelDumpKind::full)
        return true;
    const auto region = message.address.bytes[0];
    return kind_ == PanelDumpKind::sequence ? region >= 0x20 && region < 0x30
                                            : region == 0x10;
}

void PanelDumpReceiver::onMessage(const protocol::Message& message)
{
    if (state_ != PanelDumpState::receiving || !isRelevant(message))
        return;
    const auto expectedAddress = kind_ == PanelDumpKind::full || messages_.empty()
        ? message.address
        : messages_.back().address.added(
            static_cast<std::uint32_t>(messages_.back().data.size()));

    if (kind_ == PanelDumpKind::sequence) {
        const auto required = messages_.empty() ? protocol::Address {{0x20, 0, 0}}
                                                : expectedAddress;
        if (message.address != required) {
            fail("SEQUENCE panel dump has a gap or out-of-order address");
            return;
        }
    } else if (kind_ == PanelDumpKind::setup
               && (!messages_.empty() || message.address != protocol::Address {{0x10, 0, 0}})) {
        fail("SETUP panel dump address or message count is invalid");
        return;
    }

    if (message.data.empty() || message.data.size() > expectedBytes() - payloadBytes_) {
        fail("panel dump payload exceeds the expected region size");
        return;
    }
    const auto bytes = protocol::serializeMessage(message);
    trace_.add(clock_.now(), TraceDirection::received, "Panel DT1", bytes);
    messages_.push_back(message);
    payloadBytes_ += message.data.size();
    receivedAny_ = true;
    lastData_ = clock_.now();

    if (payloadBytes_ == expectedBytes())
        complete();
    else if (messages_.size() >= expectedMessages())
        fail("panel dump reached its message count before its payload was complete");
}

void PanelDumpReceiver::complete()
{
    try {
        if (messages_.size() != expectedMessages())
            throw protocol::ProtocolError("panel dump message count is invalid");
        if (kind_ == PanelDumpKind::full)
            image_ = domain::fromFullDump(messages_);
        state_ = PanelDumpState::complete;
        trace_.add(clock_.now(), TraceDirection::diagnostic,
                   std::string(kindName(kind_)) + " panel dump complete");
    } catch (const std::exception& exception) {
        fail(exception.what());
    }
}

void PanelDumpReceiver::tick()
{
    if (state_ == PanelDumpState::receiving && receivedAny_
        && clock_.now() - lastData_ >= stallTimeout_)
        fail("panel dump stalled after receiving " + std::to_string(payloadBytes_) + " bytes");
}

void PanelDumpReceiver::cancel()
{
    if (state_ == PanelDumpState::receiving) {
        state_ = PanelDumpState::cancelled;
        trace_.add(clock_.now(), TraceDirection::diagnostic, "Panel dump receive cancelled");
    }
}

std::size_t PanelDumpReceiver::expectedBytes() const
{
    switch (kind_) {
    case PanelDumpKind::full:
        return domain::kUserKitCount * domain::kWireKitSize + domain::kSetupSize
             + domain::kChordSize + domain::kSequenceSize;
    case PanelDumpKind::sequence: return domain::kSequenceSize;
    case PanelDumpKind::setup: return domain::kSetupSize;
    }
    return 0;
}

std::size_t PanelDumpReceiver::expectedMessages() const
{
    switch (kind_) {
    case PanelDumpKind::full: return 312;
    case PanelDumpKind::sequence: return 179;
    case PanelDumpKind::setup: return 1;
    }
    return 0;
}

double PanelDumpReceiver::progress() const
{
    return static_cast<double>(payloadBytes_) / static_cast<double>(expectedBytes());
}

std::vector<protocol::Byte> PanelDumpReceiver::serializedSysEx() const
{
    if (state_ != PanelDumpState::complete)
        throw std::logic_error("panel dump SysEx is unavailable until capture completes");
    return files::serializeConcatenatedSysEx(messages_);
}

const domain::MemoryImage& PanelDumpReceiver::image() const
{
    if (state_ != PanelDumpState::complete || !image_)
        throw std::logic_error("a canonical image is available only for a complete FULL dump");
    return *image_;
}

void PanelDumpReceiver::fail(std::string reason)
{
    state_ = PanelDumpState::failed;
    error_ = std::move(reason);
    trace_.add(clock_.now(), TraceDirection::diagnostic, "ERROR: " + error_);
}

} // namespace bdr5::app
