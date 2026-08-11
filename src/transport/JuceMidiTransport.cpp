#include "transport/JuceMidiTransport.h"

#include <stdexcept>

namespace bdr5::transport {
namespace {

std::vector<MidiPort> convert(const juce::Array<juce::MidiDeviceInfo>& devices)
{
    std::vector<MidiPort> result;
    result.reserve(static_cast<std::size_t>(devices.size()));
    for (const auto& device : devices)
        result.push_back({device.identifier.toStdString(), device.name.toStdString()});
    return result;
}

} // namespace

JuceMidiTransport::~JuceMidiTransport()
{
    close();
}

std::vector<MidiPort> JuceMidiTransport::availableInputs()
{
    return convert(juce::MidiInput::getAvailableDevices());
}

std::vector<MidiPort> JuceMidiTransport::availableOutputs()
{
    return convert(juce::MidiOutput::getAvailableDevices());
}

void JuceMidiTransport::open(const std::string& inputIdentifier,
                             const std::string& outputIdentifier)
{
    close();
    auto output = juce::MidiOutput::openDevice(outputIdentifier);
    if (!output)
        throw std::runtime_error("could not open the selected MIDI output");
    auto input = juce::MidiInput::openDevice(inputIdentifier, this);
    if (!input)
        throw std::runtime_error("could not open the selected MIDI input");
    output_ = std::move(output);
    input_ = std::move(input);
    input_->start();
}

void JuceMidiTransport::close()
{
    if (input_)
        input_->stop();
    input_.reset();
    output_.reset();
    std::scoped_lock lock(queueMutex_);
    incoming_.clear();
}

bool JuceMidiTransport::isConnected() const
{
    return input_ != nullptr && output_ != nullptr;
}

void JuceMidiTransport::send(std::span<const protocol::Byte> message)
{
    if (!output_)
        throw std::runtime_error("MIDI output is not connected");
    if (message.empty())
        throw std::runtime_error("refusing to send an empty MIDI message");
    output_->sendMessageNow(juce::MidiMessage(message.data(),
                                              static_cast<int>(message.size())));
}

void JuceMidiTransport::handleIncomingMidiMessage(juce::MidiInput*,
                                                   const juce::MidiMessage& message)
{
    const auto* data = message.getRawData();
    const auto size = static_cast<std::size_t>(message.getRawDataSize());
    std::scoped_lock lock(queueMutex_);
    incoming_.emplace_back(data, data + size);
}

std::vector<std::vector<protocol::Byte>> JuceMidiTransport::drainIncoming()
{
    std::vector<std::vector<protocol::Byte>> result;
    std::scoped_lock lock(queueMutex_);
    result.reserve(incoming_.size());
    while (!incoming_.empty()) {
        result.push_back(std::move(incoming_.front()));
        incoming_.pop_front();
    }
    return result;
}

} // namespace bdr5::transport
