#pragma once

#include "app/TransferTrace.h"
#include "domain/MemoryImage.h"
#include "protocol/RolandSysEx.h"

#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace bdr5::app {

enum class PanelDumpKind { full, sequence, setup };
enum class PanelDumpState { idle, receiving, complete, failed, cancelled };

class PanelDumpReceiver {
public:
    PanelDumpReceiver(const protocol::Clock& clock, protocol::Byte wireDeviceId,
                      PanelDumpKind kind,
                      std::chrono::milliseconds stallTimeout = std::chrono::seconds(5));

    void start();
    void onMessage(const protocol::Message& message);
    void tick();
    void cancel();

    [[nodiscard]] PanelDumpState state() const { return state_; }
    [[nodiscard]] PanelDumpKind kind() const { return kind_; }
    [[nodiscard]] double progress() const;
    [[nodiscard]] std::size_t payloadBytes() const { return payloadBytes_; }
    [[nodiscard]] const std::string& error() const { return error_; }
    [[nodiscard]] const std::vector<protocol::Message>& messages() const { return messages_; }
    [[nodiscard]] std::vector<protocol::Byte> serializedSysEx() const;
    [[nodiscard]] const domain::MemoryImage& image() const;
    [[nodiscard]] const TransferTrace& trace() const { return trace_; }

private:
    [[nodiscard]] bool isRelevant(const protocol::Message& message) const;
    [[nodiscard]] std::size_t expectedBytes() const;
    [[nodiscard]] std::size_t expectedMessages() const;
    void complete();
    void fail(std::string reason);

    const protocol::Clock& clock_;
    protocol::Byte wireDeviceId_;
    PanelDumpKind kind_;
    std::chrono::milliseconds stallTimeout_;
    PanelDumpState state_ = PanelDumpState::idle;
    protocol::Clock::TimePoint lastData_ {};
    bool receivedAny_ = false;
    std::size_t payloadBytes_ = 0;
    std::vector<protocol::Message> messages_;
    std::optional<domain::MemoryImage> image_;
    std::string error_;
    TransferTrace trace_;
};

} // namespace bdr5::app
