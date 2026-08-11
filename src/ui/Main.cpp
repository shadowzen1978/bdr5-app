#include <juce_gui_basics/juce_gui_basics.h>

namespace {

class MainWindow final : public juce::DocumentWindow {
public:
    MainWindow()
        : DocumentWindow("BDR5 Manager", juce::Colours::darkgrey,
                         DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new juce::Component(), true);
        centreWithSize(760, 480);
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
    const juce::String getApplicationVersion() override { return "0.1.0"; }

    void initialise(const juce::String&) override
    {
        window = std::make_unique<MainWindow>();
    }

    void shutdown() override { window.reset(); }

private:
    std::unique_ptr<MainWindow> window;
};

} // namespace

START_JUCE_APPLICATION(Application)

