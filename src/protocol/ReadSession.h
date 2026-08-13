#pragma once

#include "protocol/RolandSysEx.h"
#include "transport/MidiTransport.h"

#include <chrono>
#include <cstddef>
#include <span>
#include <optional>
#include <string>
#include <vector>

namespace bdr5::protocol {

class Clock {
public:
    using TimePoint = std::chrono::milliseconds;
    virtual ~Clock() = default;
    [[nodiscard]] virtual TimePoint now() const = 0;
};

enum class ReadState { idle, waiting, complete, failed, cancelled };

class ReadSession {
public:
    struct Options {
        std::chrono::milliseconds timeout {1000};
        unsigned maximumRetries = 1;
        std::optional<Address> requestSize;
        bool retryAtEndBoundary = false;
    };

    ReadSession(transport::MidiTransport& transport, const Clock& clock,
                Byte wireDeviceId, Address start, std::size_t size, Options options);

    void start();
    void onMessage(const Message& message);
    void tick();
    void cancel();
    void onDisconnect();

    [[nodiscard]] ReadState state() const { return state_; }
    [[nodiscard]] std::span<const Byte> data() const
    {
        return std::span<const Byte>(data_).first(contiguousBytes_);
    }
    [[nodiscard]] unsigned attempts() const { return attempts_; }
    [[nodiscard]] unsigned duplicates() const { return duplicates_; }
    [[nodiscard]] bool gapDetected() const { return gapDetected_; }
    [[nodiscard]] const std::string& error() const { return error_; }

private:
    void sendRequest();
    void fail(std::string reason);

    transport::MidiTransport& transport_;
    const Clock& clock_;
    Byte wireDeviceId_;
    Address start_;
    std::size_t size_;
    Options options_;
    ReadState state_ = ReadState::idle;
    Clock::TimePoint lastProgress_ {};
    std::vector<Byte> data_;
    std::vector<bool> received_;
    std::size_t receivedBytes_ = 0;
    std::size_t contiguousBytes_ = 0;
    unsigned attempts_ = 0;
    unsigned duplicates_ = 0;
    bool gapDetected_ = false;
    std::string error_;
};

} // namespace bdr5::protocol
