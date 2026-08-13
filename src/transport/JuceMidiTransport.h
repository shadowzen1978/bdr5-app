#pragma once

#include "transport/MidiTransport.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace bdr5::transport {

struct MidiPort {
    std::string identifier;
    std::string name;
};

class JuceMidiTransport final : public MidiTransport,
                                private juce::MidiInputCallback {
public:
    JuceMidiTransport() = default;
    ~JuceMidiTransport() override;

    [[nodiscard]] static std::vector<MidiPort> availableInputs();
    [[nodiscard]] static std::vector<MidiPort> availableOutputs();

    void open(const std::string& inputIdentifier,
              const std::string& outputIdentifier);
    void close();

    [[nodiscard]] bool isConnected() const override;
    void send(std::span<const protocol::Byte> message) override;

    [[nodiscard]] std::vector<std::vector<protocol::Byte>> drainIncoming();

private:
    void handleIncomingMidiMessage(juce::MidiInput*,
                                   const juce::MidiMessage& message) override;

    std::unique_ptr<juce::MidiInput> input_;
    std::unique_ptr<juce::MidiOutput> output_;
    mutable std::mutex queueMutex_;
    std::deque<std::vector<protocol::Byte>> incoming_;
};

} // namespace bdr5::transport
