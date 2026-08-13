#include "app/FullBackupSession.h"
#include "app/PanelDumpReceiver.h"
#include "files/AtomicFile.h"
#include "files/Dr5xArchive.h"
#include "files/LegacyFile.h"
#include "files/SysExFile.h"
#include "protocol/Dr5Dump.h"
#include "protocol/SysExStreamParser.h"
#include "transport/JuceMidiTransport.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <memory>
#include <optional>
#include <sstream>

namespace {

class AppClock final : public bdr5::protocol::Clock {
public:
    [[nodiscard]] TimePoint now() const override
    {
        return TimePoint {static_cast<TimePoint::rep>(juce::Time::getMillisecondCounterHiRes())};
    }
};

std::string imageSummary(const bdr5::domain::MemoryImage& image)
{
    std::ostringstream output;
    output << "16 user kits\n";
    for (std::size_t index = 0; index < image.kits.size(); ++index) {
        output << "  Kit " << std::setw(2) << std::setfill('0') << index + 1U << ": ";
        for (std::size_t byte = 288; byte < 294; ++byte) {
            const auto character = static_cast<char>(image.kits[index][byte]);
            output << (character >= 32 && character <= 126 ? character : '.');
        }
        output << '\n';
    }
    output << "Setup: " << image.setup.size() << " bytes\n"
           << "Sequences: " << image.sequence.size() << " bytes\n"
           << "Chords: " << image.chord.size() << " bytes\n";
    return output.str();
}

std::vector<bdr5::protocol::Byte> textBytes(const std::string& text)
{
    return {text.begin(), text.end()};
}

std::unique_ptr<juce::PropertiesFile> createSettings()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "BDR5 Manager";
    options.filenameSuffix = ".settings";
    options.folderName = "BDR5 Manager";
    options.osxLibrarySubFolder = "Application Support/BDR5 Manager";
    options.millisecondsBeforeSaving = 0;
    return std::make_unique<juce::PropertiesFile>(options);
}

class CompactLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    void drawButtonBackground(juce::Graphics& graphics, juce::Button& button,
                              const juce::Colour& background,
                              bool highlighted, bool down) override
    {
        constexpr float cornerRadius = 3.0f; // JUCE V4 default: 6 px.
        const auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        auto colour = background
            .withMultipliedSaturation(button.hasKeyboardFocus(true) ? 1.3f : 0.9f)
            .withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.5f);
        if (down || highlighted)
            colour = colour.contrasting(down ? 0.2f : 0.05f);
        graphics.setColour(colour);

        const auto flatLeft = button.isConnectedOnLeft();
        const auto flatRight = button.isConnectedOnRight();
        const auto flatTop = button.isConnectedOnTop();
        const auto flatBottom = button.isConnectedOnBottom();
        if (flatLeft || flatRight || flatTop || flatBottom) {
            juce::Path path;
            path.addRoundedRectangle(bounds.getX(), bounds.getY(), bounds.getWidth(),
                                     bounds.getHeight(), cornerRadius, cornerRadius,
                                     !(flatLeft || flatTop), !(flatRight || flatTop),
                                     !(flatLeft || flatBottom), !(flatRight || flatBottom));
            graphics.fillPath(path);
            graphics.setColour(button.findColour(juce::ComboBox::outlineColourId));
            graphics.strokePath(path, juce::PathStrokeType(1.0f));
            return;
        }
        graphics.fillRoundedRectangle(bounds, cornerRadius);
        graphics.setColour(button.findColour(juce::ComboBox::outlineColourId));
        graphics.drawRoundedRectangle(bounds, cornerRadius, 1.0f);
    }

    void drawComboBox(juce::Graphics& graphics, int width, int height, bool,
                      int, int, int, int, juce::ComboBox& box) override
    {
        constexpr float cornerRadius = 1.5f; // JUCE V4 default: 3 px.
        const juce::Rectangle<int> bounds(0, 0, width, height);
        graphics.setColour(box.findColour(juce::ComboBox::backgroundColourId));
        graphics.fillRoundedRectangle(bounds.toFloat(), cornerRadius);
        graphics.setColour(box.findColour(juce::ComboBox::outlineColourId));
        graphics.drawRoundedRectangle(bounds.toFloat().reduced(0.5f), cornerRadius, 1.0f);

        const juce::Rectangle<int> arrow(width - 30, 0, 20, height);
        juce::Path path;
        path.startNewSubPath(static_cast<float>(arrow.getX()) + 3.0f,
                             static_cast<float>(arrow.getCentreY()) - 2.0f);
        path.lineTo(static_cast<float>(arrow.getCentreX()),
                    static_cast<float>(arrow.getCentreY()) + 3.0f);
        path.lineTo(static_cast<float>(arrow.getRight()) - 3.0f,
                    static_cast<float>(arrow.getCentreY()) - 2.0f);
        graphics.setColour(box.findColour(juce::ComboBox::arrowColourId)
                               .withAlpha(box.isEnabled() ? 0.9f : 0.2f));
        graphics.strokePath(path, juce::PathStrokeType(2.0f));
    }

    void drawTickBox(juce::Graphics& graphics, juce::Component& component,
                     float x, float y, float width, float height, bool ticked,
                     bool, bool, bool) override
    {
        const juce::Rectangle<float> bounds(x, y, width, height);
        graphics.setColour(component.findColour(juce::ToggleButton::tickDisabledColourId));
        graphics.drawRoundedRectangle(bounds, 2.0f, 1.0f); // JUCE V4 default: 4 px.
        if (ticked) {
            graphics.setColour(component.findColour(juce::ToggleButton::tickColourId));
            const auto tick = getTickShape(0.75f);
            graphics.fillPath(tick, tick.getTransformToScaleToFit(bounds.reduced(4, 5), false));
        }
    }

    void drawProgressBar(juce::Graphics& graphics, juce::ProgressBar& bar,
                         int width, int height, double progress,
                         const juce::String& text) override
    {
        if (width == height || progress < 0.0 || progress > 1.0) {
            juce::LookAndFeel_V4::drawProgressBar(graphics, bar, width, height, progress, text);
            return;
        }
        const auto background = bar.findColour(juce::ProgressBar::backgroundColourId);
        const auto foreground = bar.findColour(juce::ProgressBar::foregroundColourId);
        auto bounds = bar.getLocalBounds().toFloat();
        const auto cornerRadius = static_cast<float>(height) * 0.25f;
        graphics.setColour(background);
        graphics.fillRoundedRectangle(bounds, cornerRadius);
        juce::Path clip;
        clip.addRoundedRectangle(bounds, cornerRadius);
        graphics.reduceClipRegion(clip);
        bounds.setWidth(bounds.getWidth() * static_cast<float>(progress));
        graphics.setColour(foreground);
        graphics.fillRoundedRectangle(bounds, cornerRadius);
        if (text.isNotEmpty()) {
            graphics.setColour(juce::Colour::contrasting(background, foreground));
            graphics.setFont(static_cast<float>(height) * 0.6f);
            graphics.drawText(text, 0, 0, width, height, juce::Justification::centred, false);
        }
    }
};

class MainComponent final : public juce::Component,
                            private juce::Timer {
public:
    MainComponent()
        : progressBar_(progressValue_)
    {
        setLookAndFeel(&lookAndFeel_);
        title_.setText("BOSS DR-5 Read-Only Backup", juce::dontSendNotification);
        title_.setFont(juce::FontOptions(22.0f, juce::Font::bold));
        safety_.setText("READ ONLY | Stop DR-5 playback before any connection test or backup.",
                        juce::dontSendNotification);
        safety_.setColour(juce::Label::textColourId, juce::Colours::orange);

        inputLabel_.setText("MIDI input", juce::dontSendNotification);
        outputLabel_.setText("MIDI output", juce::dontSendNotification);
        deviceIdLabel_.setText("DR-5 SysEx ID", juce::dontSendNotification);
        for (unsigned id = 1; id <= 32; ++id)
            deviceId_.addItem(juce::String(id), static_cast<int>(id));
        deviceId_.setSelectedId(10);

        stopped_.setButtonText("I confirm the DR-5 is stopped");
        stopped_.onClick = [this] { updateControls(); };
        refresh_.setButtonText("Refresh ports");
        refresh_.onClick = [this] { refreshPorts(); };
        connect_.setButtonText("Connect");
        connect_.onClick = [this] { toggleConnection(); };
        test_.setButtonText("Test connection");
        test_.onClick = [this] { startConnectionTest(); };
        backup_.setButtonText("Download & save backup...");
        backup_.onClick = [this] { chooseBackupDestination(); };
        cancel_.setButtonText("Cancel read");
        cancel_.onClick = [this] {
            if (backupSession_)
                backupSession_->cancel();
            if (panelReceiver_)
                panelReceiver_->cancel();
            setStatus("Receive cancelled safely between complete SysEx messages.");
            updateControls();
        };
        import_.setButtonText("Import backup...");
        import_.onClick = [this] { chooseImport(); };
        export_.setButtonText("Export current...");
        export_.onClick = [this] { chooseExport(); };
        exportTrace_.setButtonText("Export trace...");
        exportTrace_.onClick = [this] { chooseTraceExport(); };
        dumpModeLabel_.setText("Panel dump", juce::dontSendNotification);
        dumpMode_.addItem("FULL", 1);
        dumpMode_.addItem("SEQUENCE", 2);
        dumpMode_.addItem("SETUP", 3);
        dumpMode_.setSelectedId(1);
        receiveDump_.setButtonText("Receive device dump...");
        receiveDump_.onClick = [this] { choosePanelDumpDestination(); };

        status_.setMultiLine(true);
        status_.setReadOnly(true);
        status_.setText("Select the UM-ONE input/output ports, confirm the DR-5 is stopped, then connect.");
        summary_.setMultiLine(true);
        summary_.setReadOnly(true);
        summary_.setText("No backup loaded.");

        for (auto* child : std::initializer_list<juce::Component*> {
                 &title_, &safety_, &inputLabel_, &input_, &outputLabel_, &output_,
                 &deviceIdLabel_, &deviceId_, &stopped_, &refresh_, &connect_, &test_,
                 &backup_, &cancel_, &import_, &export_, &exportTrace_, &progressBar_,
                 &dumpModeLabel_, &dumpMode_, &receiveDump_, &status_, &summary_})
            addAndMakeVisible(child);

        refreshPorts();
        updateControls();
        startTimer(20);
        setSize(920, 650);
    }

    ~MainComponent() override
    {
        stopTimer();
        transport_.close();
        setLookAndFeel(nullptr);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16);
        title_.setBounds(area.removeFromTop(32));
        safety_.setBounds(area.removeFromTop(28));
        area.removeFromTop(4);

        auto ports = area.removeFromTop(74);
        auto inputArea = ports.removeFromLeft(300);
        inputLabel_.setBounds(inputArea.removeFromTop(22));
        input_.setBounds(inputArea.removeFromTop(28));
        ports.removeFromLeft(12);
        auto outputArea = ports.removeFromLeft(300);
        outputLabel_.setBounds(outputArea.removeFromTop(22));
        output_.setBounds(outputArea.removeFromTop(28));
        ports.removeFromLeft(12);
        deviceIdLabel_.setBounds(ports.removeFromTop(22));
        deviceId_.setBounds(ports.removeFromTop(28));

        auto connection = area.removeFromTop(34);
        stopped_.setBounds(connection.removeFromLeft(270));
        refresh_.setBounds(connection.removeFromLeft(120));
        connection.removeFromLeft(8);
        connect_.setBounds(connection.removeFromLeft(100));
        connection.removeFromLeft(8);
        test_.setBounds(connection.removeFromLeft(130));

        area.removeFromTop(8);
        auto actions = area.removeFromTop(34);
        backup_.setBounds(actions.removeFromLeft(190));
        actions.removeFromLeft(8);
        cancel_.setBounds(actions.removeFromLeft(105));
        actions.removeFromLeft(18);
        import_.setBounds(actions.removeFromLeft(125));
        actions.removeFromLeft(8);
        export_.setBounds(actions.removeFromLeft(125));
        actions.removeFromLeft(8);
        exportTrace_.setBounds(actions.removeFromLeft(125));

        area.removeFromTop(8);
        auto panelDump = area.removeFromTop(34);
        dumpModeLabel_.setBounds(panelDump.removeFromLeft(85));
        dumpMode_.setBounds(panelDump.removeFromLeft(120));
        panelDump.removeFromLeft(8);
        receiveDump_.setBounds(panelDump.removeFromLeft(190));

        area.removeFromTop(8);
        progressBar_.setBounds(area.removeFromTop(24));
        area.removeFromTop(8);
        auto editors = area;
        status_.setBounds(editors.removeFromLeft(editors.getWidth() / 2).reduced(0, 0));
        editors.removeFromLeft(8);
        summary_.setBounds(editors);
    }

private:
    unsigned displayedDeviceId() const
    {
        return static_cast<unsigned>(deviceId_.getSelectedId());
    }

    bdr5::protocol::Byte wireDeviceId() const
    {
        return bdr5::protocol::displayedDeviceIdToWire(displayedDeviceId());
    }

    bool transferActive() const
    {
        return (backupSession_ && backupSession_->state() == bdr5::app::BackupState::reading)
            || (testSession_ && testSession_->state() == bdr5::protocol::ReadState::waiting)
            || (panelReceiver_ && panelReceiver_->state() == bdr5::app::PanelDumpState::receiving);
    }

    void refreshPorts()
    {
        if (transport_.isConnected())
            return;
        inputs_ = bdr5::transport::JuceMidiTransport::availableInputs();
        outputs_ = bdr5::transport::JuceMidiTransport::availableOutputs();
        input_.clear();
        output_.clear();
        for (std::size_t index = 0; index < inputs_.size(); ++index)
            input_.addItem(inputs_[index].name, static_cast<int>(index + 1U));
        for (std::size_t index = 0; index < outputs_.size(); ++index)
            output_.addItem(outputs_[index].name, static_cast<int>(index + 1U));
        if (!inputs_.empty()) input_.setSelectedId(1);
        if (!outputs_.empty()) output_.setSelectedId(1);
        setStatus("Found " + std::to_string(inputs_.size()) + " MIDI inputs and "
                  + std::to_string(outputs_.size()) + " MIDI outputs.");
        updateControls();
    }

    void toggleConnection()
    {
        try {
            if (transport_.isConnected()) {
                transport_.close();
                backupSession_.reset();
                testSession_.reset();
                panelReceiver_.reset();
                setStatus("MIDI ports disconnected.");
            } else {
                const auto inputIndex = static_cast<std::size_t>(input_.getSelectedId() - 1);
                const auto outputIndex = static_cast<std::size_t>(output_.getSelectedId() - 1);
                if (inputIndex >= inputs_.size() || outputIndex >= outputs_.size())
                    throw std::runtime_error("select both a MIDI input and output");
                transport_.open(inputs_[inputIndex].identifier, outputs_[outputIndex].identifier);
                setStatus("Connected. The app has not sent any data; use Test connection when ready.");
            }
        } catch (const std::exception& error) {
            showError(error.what());
        }
        updateControls();
    }

    void startConnectionTest()
    {
        try {
            parser_.reset();
            testSession_ = std::make_unique<bdr5::protocol::ReadSession>(
                transport_, clock_, wireDeviceId(), bdr5::protocol::Address {{0x10, 0, 0}},
                bdr5::domain::kSetupSize,
                bdr5::protocol::ReadSession::Options {std::chrono::milliseconds(1500), 1});
            testSession_->start();
            setStatus("Connection test: waiting for the 24-byte setup response for displayed SysEx ID "
                      + std::to_string(displayedDeviceId()) + "...");
        } catch (const std::exception& error) {
            showError(error.what());
        }
        updateControls();
    }

    void chooseBackupDestination()
    {
        const auto filename = "DR5-backup-" + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S")
                            + ".dr5x";
        chooser_ = std::make_unique<juce::FileChooser>(
            "Save verified DR-5 backup",
            lastFolder().getChildFile(filename), "*.dr5x");
        const juce::Component::SafePointer<MainComponent> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe](const juce::FileChooser& chooser) {
                if (safe == nullptr || chooser.getResult() == juce::File {}) return;
                safe->rememberFolder(chooser.getResult());
                safe->startBackup(chooser.getResult());
            });
    }

    void startBackup(const juce::File& destination)
    {
        try {
            pendingBackup_ = destination;
            traceStartedUtc_ = juce::Time::getCurrentTime().toISO8601(true).toStdString();
            parser_.reset();
            backupHandled_ = false;
            backupSession_ = std::make_unique<bdr5::app::FullBackupSession>(
                transport_, clock_, wireDeviceId(),
                bdr5::protocol::ReadSession::Options {std::chrono::milliseconds(2000), 1},
                true);
            backupSession_->start();
            setStatus("Downloading " + backupSession_->currentRegion() + "...");
        } catch (const std::exception& error) {
            showError(error.what());
        }
        updateControls();
    }

    void finishBackup()
    {
        backupHandled_ = true;
        try {
            currentImage_ = backupSession_->image();
            legacyDocument_.reset();
            const auto created = juce::Time::getCurrentTime().toISO8601(true).toStdString();
            const auto archive = bdr5::files::serializeDr5x(
                *currentImage_, wireDeviceId(), created);
            const std::filesystem::path path(pendingBackup_.getFullPathName().toStdString());
            bdr5::files::saveAtomically(path, archive);
            summary_.setText(imageSummary(*currentImage_));
            setStatus("Backup complete, reopened, verified, and saved atomically:\n"
                      + path.string() + "\n\nUse Export trace to retain transfer diagnostics.");
        } catch (const std::exception& error) {
            showError(std::string("Download completed, but the backup was not saved: ") + error.what());
        }
        updateControls();
    }

    void chooseImport()
    {
        chooser_ = std::make_unique<juce::FileChooser>(
            "Import DR-5 backup", lastFolder(),
            "*.dr5x;*.syx;*.dr5");
        const juce::Component::SafePointer<MainComponent> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& chooser) {
                if (safe != nullptr && chooser.getResult() != juce::File {}) {
                    safe->rememberFolder(chooser.getResult());
                    safe->importFile(chooser.getResult());
                }
            });
    }

    void importFile(const juce::File& file)
    {
        try {
            const std::filesystem::path path(file.getFullPathName().toStdString());
            const auto bytes = bdr5::files::readBinaryFile(path);
            const auto extension = file.getFileExtension().toLowerCase();
            if (extension == ".dr5x") {
                currentImage_ = bdr5::files::parseDr5x(bytes).image;
                legacyDocument_.reset();
            } else if (extension == ".syx") {
                currentImage_ = bdr5::domain::fromFullDump(
                    bdr5::files::parseConcatenatedSysEx(bytes));
                legacyDocument_.reset();
            } else if (extension == ".dr5") {
                legacyDocument_ = bdr5::files::parseLegacyFile(bytes);
                currentImage_ = legacyDocument_->image;
            } else {
                throw std::runtime_error("supported imports are .dr5x, .syx, and .dr5");
            }
            summary_.setText(imageSummary(*currentImage_));
            setStatus("Imported and validated " + path.string());
        } catch (const std::exception& error) {
            showError(error.what());
        }
        updateControls();
    }

    void chooseExport()
    {
        chooser_ = std::make_unique<juce::FileChooser>(
            "Export current backup",
            lastFolder().getChildFile("DR5-export.dr5x"), "*.dr5x;*.syx;*.dr5");
        const juce::Component::SafePointer<MainComponent> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe](const juce::FileChooser& chooser) {
                if (safe != nullptr && chooser.getResult() != juce::File {}) {
                    safe->rememberFolder(chooser.getResult());
                    safe->exportFile(chooser.getResult());
                }
            });
    }

    void exportFile(const juce::File& file)
    {
        try {
            if (!currentImage_)
                throw std::runtime_error("there is no current backup to export");
            std::vector<bdr5::protocol::Byte> bytes;
            const auto extension = file.getFileExtension().toLowerCase();
            if (extension == ".dr5x") {
                bytes = bdr5::files::serializeDr5x(*currentImage_, wireDeviceId(),
                    juce::Time::getCurrentTime().toISO8601(true).toStdString());
            } else if (extension == ".syx") {
                bytes = bdr5::files::serializeConcatenatedSysEx(
                    bdr5::protocol::makeFullDumpMessages(*currentImage_, wireDeviceId()));
            } else if (extension == ".dr5") {
                auto document = legacyDocument_.value_or(bdr5::files::LegacyDocument {});
                document.image = *currentImage_;
                if (!legacyDocument_) {
                    for (std::size_t i = 0; i < document.image.kits.size(); ++i)
                        document.kitTemplates[i] = bdr5::files::wireKitToLegacy(document.image.kits[i]);
                }
                bytes = bdr5::files::serializeLegacyFile(document);
            } else {
                throw std::runtime_error("use a .dr5x, .syx, or .dr5 filename");
            }
            const std::filesystem::path path(file.getFullPathName().toStdString());
            bdr5::files::saveAtomically(path, bytes);
            setStatus("Exported and verified " + path.string());
        } catch (const std::exception& error) {
            showError(error.what());
        }
    }

    bdr5::app::PanelDumpKind selectedPanelDumpKind() const
    {
        if (dumpMode_.getSelectedId() == 2)
            return bdr5::app::PanelDumpKind::sequence;
        if (dumpMode_.getSelectedId() == 3)
            return bdr5::app::PanelDumpKind::setup;
        return bdr5::app::PanelDumpKind::full;
    }

    std::string selectedPanelDumpName() const
    {
        if (dumpMode_.getSelectedId() == 2) return "SEQUENCE";
        if (dumpMode_.getSelectedId() == 3) return "SETUP";
        return "FULL";
    }

    void choosePanelDumpDestination()
    {
        const auto name = dumpMode_.getSelectedId() == 2 ? std::string("sequence")
                        : dumpMode_.getSelectedId() == 3 ? std::string("setup")
                                                        : std::string("full");
        const auto filename = "DR5-panel-" + name + "-"
                            + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S").toStdString()
                            + ".syx";
        chooser_ = std::make_unique<juce::FileChooser>(
            "Save passive DR-5 panel dump", lastFolder().getChildFile(filename), "*.syx");
        const juce::Component::SafePointer<MainComponent> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe](const juce::FileChooser& chooser) {
                if (safe == nullptr || chooser.getResult() == juce::File {}) return;
                safe->rememberFolder(chooser.getResult());
                safe->armPanelDump(chooser.getResult());
            });
    }

    void armPanelDump(const juce::File& destination)
    {
        try {
            pendingPanelDump_ = destination;
            parser_.reset();
            panelHandled_ = false;
            traceStartedUtc_ = juce::Time::getCurrentTime().toISO8601(true).toStdString();
            panelReceiver_ = std::make_unique<bdr5::app::PanelDumpReceiver>(
                clock_, wireDeviceId(), selectedPanelDumpKind(), std::chrono::seconds(5));
            panelReceiver_->start();
            progressValue_ = 0.0;
            setStatus("Passive " + selectedPanelDumpName()
                      + " receiver armed. The app has sent nothing. Start the matching dump "
                        "from the DR-5 panel now; waiting for its first SysEx message...");
        } catch (const std::exception& error) {
            showError(error.what());
        }
        updateControls();
    }

    void finishPanelDump()
    {
        panelHandled_ = true;
        try {
            const auto bytes = panelReceiver_->serializedSysEx();
            const std::filesystem::path path(pendingPanelDump_.getFullPathName().toStdString());
            bdr5::files::saveAtomically(path, bytes);
            if (panelReceiver_->kind() == bdr5::app::PanelDumpKind::full) {
                currentImage_ = panelReceiver_->image();
                legacyDocument_.reset();
                summary_.setText(imageSummary(*currentImage_));
            }
            progressValue_ = 1.0;
            setStatus("Passive " + selectedPanelDumpName() + " dump completed, validated, "
                      "reopened, and saved atomically:\n" + path.string()
                      + "\nNo MIDI data was sent by the receiver.");
        } catch (const std::exception& error) {
            showError(std::string("Panel dump completed, but was not saved: ") + error.what());
        }
        updateControls();
    }

    const bdr5::app::TransferTrace* latestTrace() const
    {
        if (panelReceiver_ && !panelReceiver_->trace().events().empty())
            return &panelReceiver_->trace();
        if (backupSession_ && !backupSession_->trace().events().empty())
            return &backupSession_->trace();
        return nullptr;
    }

    void chooseTraceExport()
    {
        const auto filename = "DR5-transfer-trace-"
                            + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S")
                            + ".txt";
        chooser_ = std::make_unique<juce::FileChooser>(
            "Export transfer trace",
            lastFolder().getChildFile(filename), "*.txt");
        const juce::Component::SafePointer<MainComponent> safe(this);
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe](const juce::FileChooser& chooser) {
                if (safe == nullptr || chooser.getResult() == juce::File {}) return;
                try {
                    safe->rememberFolder(chooser.getResult());
                    const auto* currentTrace = safe->latestTrace();
                    if (currentTrace == nullptr)
                        throw std::runtime_error("there is no transfer trace to export");
                    const auto exportedUtc = juce::Time::getCurrentTime().toISO8601(true).toStdString();
                    const auto trace = std::string("Transfer started UTC: ")
                                     + safe->traceStartedUtc_ + "\nExported UTC: "
                                     + exportedUtc + "\n"
                                     + currentTrace->toText();
                    bdr5::files::saveAtomically(
                        std::filesystem::path(chooser.getResult().getFullPathName().toStdString()),
                        textBytes(trace));
                    safe->setStatus("Transfer trace exported.");
                } catch (const std::exception& error) {
                    safe->showError(error.what());
                }
            });
    }

    juce::File lastFolder() const
    {
        const auto stored = settings_->getValue("lastFolder");
        if (stored.isNotEmpty()) {
            const juce::File folder(stored);
            if (folder.isDirectory())
                return folder;
        }
        return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    }

    void rememberFolder(const juce::File& selected)
    {
        const auto folder = selected.isDirectory() ? selected : selected.getParentDirectory();
        settings_->setValue("lastFolder", folder.getFullPathName());
        settings_->saveIfNeeded();
    }

    void timerCallback() override
    {
        for (const auto& packet : transport_.drainIncoming()) {
            for (const auto& message : parser_.feed(packet)) {
                if (testSession_) testSession_->onMessage(message);
                if (backupSession_) backupSession_->onMessage(message);
                if (panelReceiver_) panelReceiver_->onMessage(message);
            }
        }

        if (testSession_ && testSession_->state() == bdr5::protocol::ReadState::waiting)
            testSession_->tick();
        if (backupSession_ && backupSession_->state() == bdr5::app::BackupState::reading) {
            backupSession_->tick();
            progressValue_ = backupSession_->progress();
            if (backupSession_->recoveringGap()) {
                setStatus("A MIDI message was missed. The DR-5 is still sending this stream; "
                          "retry starts at its safe end and combines only checksum-valid data...");
            } else {
                setStatus("Downloading " + backupSession_->currentRegion() + " (request "
                          + std::to_string(backupSession_->completedRequests() + 1U) + "/"
                          + std::to_string(backupSession_->requestCount()) + ")");
            }
        }
        if (panelReceiver_
            && panelReceiver_->state() == bdr5::app::PanelDumpState::receiving) {
            panelReceiver_->tick();
            progressValue_ = panelReceiver_->progress();
            if (panelReceiver_->payloadBytes() > 0U)
                setStatus("Receiving passive " + selectedPanelDumpName() + " panel dump: "
                          + std::to_string(panelReceiver_->payloadBytes()) + " bytes received...");
        }

        if (testSession_) {
            if (testSession_->state() == bdr5::protocol::ReadState::complete) {
                setStatus("Connection test passed: received the complete 24-byte setup block.");
                testSession_.reset();
                updateControls();
            } else if (testSession_->state() == bdr5::protocol::ReadState::failed) {
                const auto error = testSession_->error();
                testSession_.reset();
                showError("Connection test failed: " + error
                          + ". Check both UM-ONE ports and the displayed SysEx ID.");
                updateControls();
            }
        }

        if (backupSession_ && !backupHandled_) {
            if (backupSession_->state() == bdr5::app::BackupState::complete)
                finishBackup();
            else if (backupSession_->state() == bdr5::app::BackupState::incomplete) {
                backupHandled_ = true;
                progressValue_ = 1.0;
                setStatus("Diagnostic read finished, including sequence data, but Chords did not "
                          "respond. No backup file was committed because the image is incomplete. "
                          "Use Export trace to retain the results.");
                juce::AlertWindow::showMessageBoxAsync(
                    juce::MessageBoxIconType::WarningIcon, "BDR5 Manager",
                    "Read continued through sequence data, but Chords are unavailable. "
                    "No incomplete backup was saved as valid.");
                updateControls();
            }
            else if (backupSession_->state() == bdr5::app::BackupState::failed) {
                backupHandled_ = true;
                showError("Backup failed safely: " + backupSession_->error()
                          + ". No device data was written and no backup file was committed.");
                updateControls();
            }
        }

        if (panelReceiver_ && !panelHandled_) {
            if (panelReceiver_->state() == bdr5::app::PanelDumpState::complete)
                finishPanelDump();
            else if (panelReceiver_->state() == bdr5::app::PanelDumpState::failed) {
                panelHandled_ = true;
                showError("Passive panel dump failed: " + panelReceiver_->error()
                          + ". No file was committed and the receiver sent no MIDI data.");
                updateControls();
            }
        }
    }

    void updateControls()
    {
        const auto connected = transport_.isConnected();
        const auto active = transferActive();
        input_.setEnabled(!connected && !active);
        output_.setEnabled(!connected && !active);
        deviceId_.setEnabled(!active);
        refresh_.setEnabled(!connected && !active);
        connect_.setEnabled(!active && (connected || (!inputs_.empty() && !outputs_.empty())));
        connect_.setButtonText(connected ? "Disconnect" : "Connect");
        test_.setEnabled(connected && stopped_.getToggleState() && !active);
        backup_.setEnabled(connected && stopped_.getToggleState() && !active);
        dumpMode_.setEnabled(!active);
        receiveDump_.setEnabled(connected && stopped_.getToggleState() && !active);
        cancel_.setEnabled((backupSession_ && backupSession_->state() == bdr5::app::BackupState::reading)
                           || (panelReceiver_ && panelReceiver_->state()
                               == bdr5::app::PanelDumpState::receiving));
        import_.setEnabled(!active);
        export_.setEnabled(currentImage_.has_value() && !active);
        exportTrace_.setEnabled(latestTrace() != nullptr && !active);
    }

    void setStatus(const std::string& text)
    {
        status_.setText(text, false);
    }

    void showError(const std::string& message)
    {
        setStatus("ERROR: " + message);
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "BDR5 Manager", message);
    }

    AppClock clock_;
    bdr5::transport::JuceMidiTransport transport_;
    bdr5::protocol::SysExStreamParser parser_;
    std::unique_ptr<bdr5::protocol::ReadSession> testSession_;
    std::unique_ptr<bdr5::app::FullBackupSession> backupSession_;
    std::unique_ptr<bdr5::app::PanelDumpReceiver> panelReceiver_;
    std::optional<bdr5::domain::MemoryImage> currentImage_;
    std::optional<bdr5::files::LegacyDocument> legacyDocument_;
    std::vector<bdr5::transport::MidiPort> inputs_;
    std::vector<bdr5::transport::MidiPort> outputs_;
    std::unique_ptr<juce::FileChooser> chooser_;
    std::unique_ptr<juce::PropertiesFile> settings_ = createSettings();
    juce::File pendingBackup_;
    juce::File pendingPanelDump_;
    std::string traceStartedUtc_;
    bool backupHandled_ = false;
    bool panelHandled_ = false;
    double progressValue_ = 0.0;
    CompactLookAndFeel lookAndFeel_;

    juce::Label title_, safety_, inputLabel_, outputLabel_, deviceIdLabel_, dumpModeLabel_;
    juce::ComboBox input_, output_, deviceId_, dumpMode_;
    juce::ToggleButton stopped_;
    juce::TextButton refresh_, connect_, test_, backup_, cancel_, import_, export_, exportTrace_,
                     receiveDump_;
    juce::ProgressBar progressBar_;
    juce::TextEditor status_, summary_;
};

class MainWindow final : public juce::DocumentWindow {
public:
    MainWindow()
        : DocumentWindow("BDR5 Manager", juce::Colours::darkgrey,
                         DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new MainComponent(), true);
        centreWithSize(920, 650);
        setResizable(true, true);
        setVisible(true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class Application final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "BDR5 Manager"; }
    const juce::String getApplicationVersion() override { return "0.2.0"; }
    void initialise(const juce::String&) override { window_ = std::make_unique<MainWindow>(); }
    void shutdown() override { window_.reset(); }

private:
    std::unique_ptr<MainWindow> window_;
};

} // namespace

START_JUCE_APPLICATION(Application)
