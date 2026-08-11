#pragma once

#include "app/TransferTrace.h"
#include "domain/MemoryImage.h"
#include "protocol/ReadSession.h"

#include <memory>
#include <string>
#include <vector>

namespace bdr5::app {

enum class BackupState { idle, reading, complete, failed, cancelled };

class FullBackupSession {
public:
    FullBackupSession(transport::MidiTransport& transport, const protocol::Clock& clock,
                      protocol::Byte wireDeviceId, protocol::ReadSession::Options options);

    void start();
    void onMessage(const protocol::Message& message);
    void tick();
    void cancel();
    void onDisconnect();

    [[nodiscard]] BackupState state() const { return state_; }
    [[nodiscard]] double progress() const;
    [[nodiscard]] std::size_t completedRequests() const { return requestIndex_; }
    [[nodiscard]] std::size_t requestCount() const { return requests_.size(); }
    [[nodiscard]] std::string currentRegion() const;
    [[nodiscard]] const std::string& error() const { return error_; }
    [[nodiscard]] const domain::MemoryImage& image() const;
    [[nodiscard]] const TransferTrace& trace() const { return trace_; }

private:
    enum class Target { kit, setup, chord, sequence };
    struct Request {
        protocol::Address address;
        std::size_t size;
        Target target;
        std::size_t targetIndex;
        std::size_t targetOffset;
        std::string label;
    };

    void beginRequest();
    void finishRequest();
    void syncFailure();
    void recordRequest(std::string description);
    [[nodiscard]] static std::vector<Request> makeRequests();

    transport::MidiTransport& transport_;
    const protocol::Clock& clock_;
    protocol::Byte wireDeviceId_;
    protocol::ReadSession::Options options_;
    std::vector<Request> requests_;
    std::unique_ptr<protocol::ReadSession> current_;
    domain::MemoryImage image_;
    BackupState state_ = BackupState::idle;
    std::size_t requestIndex_ = 0;
    std::size_t completedBytes_ = 0;
    unsigned recordedAttempts_ = 0;
    std::string error_;
    TransferTrace trace_;
};

} // namespace bdr5::app
