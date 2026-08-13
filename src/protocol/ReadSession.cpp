#include "protocol/ReadSession.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace bdr5::protocol {

ReadSession::ReadSession(transport::MidiTransport& transport, const Clock& clock,
                         Byte wireDeviceId, Address start, std::size_t size,
                         Options options)
    : transport_(transport), clock_(clock), wireDeviceId_(wireDeviceId), start_(start),
      size_(size), options_(options)
{
    if (size == 0 || size > 0x1fffffU)
        throw ProtocolError("read size is outside the three-byte 7-bit range");
    static_cast<void>(wireDeviceIdToDisplayed(wireDeviceId));
    static_cast<void>(start.added(static_cast<std::uint32_t>(size - 1U)));
    if (options.timeout.count() <= 0)
        throw ProtocolError("read timeout must be positive");
    if (options.requestSize && options.requestSize->value() == 0)
        throw ProtocolError("RQ1 wire request size must be positive");
}

void ReadSession::start()
{
    if (state_ != ReadState::idle)
        throw ProtocolError("read session has already been started");
    sendRequest();
}

void ReadSession::sendRequest()
{
    if (!transport_.isConnected()) {
        fail("MIDI transport is disconnected");
        return;
    }

    data_.clear();
    gapDetected_ = false;
    const auto request = makeRq1(
        wireDeviceId_, start_,
        options_.requestSize.value_or(Address::fromValue(static_cast<std::uint32_t>(size_))));
    const auto bytes = serializeMessage(request);
    try {
        transport_.send(bytes);
    } catch (const std::exception& exception) {
        fail(exception.what());
        return;
    }

    ++attempts_;
    lastProgress_ = clock_.now();
    state_ = ReadState::waiting;
}

void ReadSession::onMessage(const Message& message)
{
    if (state_ != ReadState::waiting)
        return;
    if (message.deviceId != wireDeviceId_ || message.modelId != kDr5ModelId
        || message.command != kDt1Command)
        return;

    if (gapDetected_) {
        lastProgress_ = clock_.now();
        return;
    }

    const auto messageAddress = message.address.value();
    const auto startAddress = start_.value();
    const auto expectedAddress = startAddress + data_.size();

    if (messageAddress < expectedAddress) {
        if (messageAddress < startAddress
            || message.data.size() > expectedAddress - messageAddress) {
            fail("received overlapping DT1 data");
            return;
        }
        const auto offset = static_cast<std::size_t>(messageAddress - startAddress);
        if (!std::equal(message.data.begin(), message.data.end(),
                        data_.begin() + static_cast<std::ptrdiff_t>(offset))) {
            fail("duplicate DT1 data does not match prior data");
            return;
        }
        ++duplicates_;
        return;
    }

    if (messageAddress > expectedAddress) {
        // Do not immediately re-request while the DR-5 is still streaming the
        // current bulk response. Drain it, then let the inactivity timeout
        // restart the complete request from a known boundary.
        gapDetected_ = true;
        lastProgress_ = clock_.now();
        return;
    }
    if (message.data.empty() || message.data.size() > size_ - data_.size()) {
        fail("received DT1 data with an invalid size");
        return;
    }

    data_.insert(data_.end(), message.data.begin(), message.data.end());
    lastProgress_ = clock_.now();
    if (data_.size() == size_)
        state_ = ReadState::complete;
}

void ReadSession::tick()
{
    if (state_ != ReadState::waiting)
        return;
    if (!transport_.isConnected()) {
        fail("MIDI transport disconnected during read");
        return;
    }
    if (clock_.now() - lastProgress_ < options_.timeout)
        return;

    if (attempts_ <= options_.maximumRetries) {
        sendRequest();
        return;
    }
    fail(gapDetected_ ? "timed out after a gap in DR-5 data"
                      : "timed out waiting for DR-5 data");
}

void ReadSession::cancel()
{
    if (state_ == ReadState::waiting) {
        state_ = ReadState::cancelled;
        error_.clear();
    }
}

void ReadSession::onDisconnect()
{
    if (state_ == ReadState::waiting)
        fail("MIDI transport disconnected during read");
}

void ReadSession::fail(std::string reason)
{
    state_ = ReadState::failed;
    error_ = std::move(reason);
}

} // namespace bdr5::protocol
