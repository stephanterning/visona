#include "ui/SettingsPanel.h"

#include <stdexcept>

void runSettingsPanelUiChecks();

namespace
{

class Fixture : public visona::AudioSettings
{
public:
    juce::AudioDeviceManager& deviceManager() noexcept override
    {
        return manager;
    }
    const visona::SourceLayout& layout() const noexcept override
    {
        return stereo;
    }
    int inputChannel(std::size_t) const override
    {
        return -1;
    }
    void setInputChannel(std::size_t, int) override {}
    int syncInputChannel() const override
    {
        return -1;
    }
    void setSyncInputChannel(int) override {}
    juce::String selectDeviceType(const juce::String&) override
    {
        return {};
    }
    juce::String selectDevice(const juce::String&) override
    {
        return {};
    }
    juce::String selectSampleRate(double) override
    {
        return {};
    }
    juce::String selectBufferSize(int) override
    {
        return {};
    }
    juce::String midiInput() const override
    {
        return {};
    }
    juce::String midiInputName() const override
    {
        return {};
    }
    juce::String selectMidiInput(const juce::String&) override
    {
        return {};
    }

private:
    juce::AudioDeviceManager manager;
    visona::SourceLayout stereo{2};
};

void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <typename Component>
Component& childOf(juce::Component& parent, const juce::String& name = {})
{
    for (auto* child : parent.getChildren())
        if (auto* match = dynamic_cast<Component*>(child))
            if (name.isEmpty() || match->getName() == name)
                return *match;
    throw std::runtime_error("Expected settings component is missing");
}

} // namespace

void runSettingsPanelUiChecks()
{
    Fixture fixture;
    visona::SettingsPanel panel(fixture);
    panel.setSize(296, 260);
    auto& viewport = childOf<juce::Viewport>(panel);
    auto& rows = *viewport.getViewedComponent();
    auto& slider = childOf<juce::Slider>(rows);
    auto& minus = childOf<juce::Button>(rows, "Decrease display brightness");
    auto& plus = childOf<juce::Button>(rows, "Increase display brightness");
    check(!slider.isVisible() && !minus.isVisible() && !plus.isVisible(),
          "Brightness appeared without a display");

    int requested = 0;
    panel.onDisplayBrightnessChange = [&](int percent) { requested = percent; };
    const auto compactHeight = panel.preferredHeight();
    panel.setDisplayBrightness(80);
    check(slider.isVisible() && juce::roundToInt(slider.getValue()) == 80 && requested == 0,
          "Display reading changed the hardware or failed to update the slider");
    check(panel.preferredHeight() > compactHeight && viewport.getVerticalScrollBar().isVisible(),
          "The brightness row clipped the existing settings");
    check(minus.getRight() <= slider.getX() && slider.getRight() <= plus.getX() &&
              slider.getWidth() > 54,
          "Brightness buttons crowded the slider on a small display");

    minus.onClick();
    check(requested == 70, "Brightness minus did not subtract ten percentage points");
    plus.onClick();
    check(requested == 80, "Brightness plus did not add ten percentage points");
    panel.setDisplayBrightness(8);
    minus.onClick();
    check(requested == 1 && juce::roundToInt(slider.getMinimum()) == 1,
          "Brightness could be set too low");
    panel.setDisplayBrightness(1);
    check(!minus.isEnabled(), "Brightness minus stayed enabled at the minimum");
    plus.onClick();
    check(requested == 10, "Brightness plus at one percent did not go to ten percent");
    plus.onClick();
    check(requested == 20, "Brightness plus did not resume ten percentage point steps");
    panel.setDisplayBrightnessUpdating();
    check(!slider.isEnabled() && !plus.isEnabled(),
          "Brightness controls stayed enabled during discovery");
    panel.setDisplayBrightness(std::nullopt);
    check(!slider.isVisible() && !minus.isVisible() && !plus.isVisible() &&
              panel.preferredHeight() == compactHeight,
          "Brightness controls stayed visible after the display was lost");
}
