#include "SettingsPanel.h"

#include "ChannelNames.h"
#include "Palette.h"

#include <algorithm>
#include <cmath>

namespace visona
{

namespace
{

constexpr int padding = 20;
constexpr int titleHeight = 40;
constexpr int rowHeight = 44;
constexpr int rowGap = 8;
constexpr int labelWidth = 130;
constexpr int errorHeight = 48;
constexpr int brightnessLabelHeight = 24;
constexpr int minimumBrightness = 1;
constexpr int maximumBrightness = 100;
constexpr int brightnessStep = 10;

juce::String sampleRateText(double sampleRate)
{
    const auto kilohertz = sampleRate / 1000.0;
    const bool whole = std::abs(kilohertz - std::round(kilohertz)) < 1.0e-9;
    return juce::String(kilohertz, whole ? 0 : 1) + " kHz";
}

juce::String bufferSizeText(int bufferSize, double sampleRate)
{
    auto text = juce::String(bufferSize) + " samples";
    if (sampleRate > 0.0)
        text << " (" << juce::String(bufferSize * 1000.0 / sampleRate, 1) << " ms)";
    return text;
}

} // namespace

SettingsPanel::SettingsPanel(AudioSettings& settings)
    : settings_(settings)
{
    setOpaque(true);

    title_.setText("Settings", juce::dontSendNotification);
    title_.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    title_.setColour(juce::Label::textColourId, palette::text);
    addAndMakeVisible(title_);

    closeButton_.setButtonText("Done");
    closeButton_.onClick = [this]
    {
        if (onClose)
            onClose();
    };
    addAndMakeVisible(closeButton_);

    viewport_.setViewedComponent(&rows_, false);
    viewport_.setScrollBarsShown(true, false);
    viewport_.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
    addAndMakeVisible(viewport_);

    brightnessLabel_.setText("Display Brightness", juce::dontSendNotification);
    brightnessLabel_.setColour(juce::Label::textColourId, palette::textDim);
    brightnessLabel_.setFont(juce::FontOptions(15.0f));
    brightnessSlider_.setTitle("Display Brightness");
    brightnessSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    brightnessSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, true, 54, 28);
    brightnessSlider_.setTextValueSuffix("%");
    brightnessSlider_.setRange(minimumBrightness, maximumBrightness, 1);
    brightnessSlider_.setChangeNotificationOnlyOnRelease(true);
    brightnessSlider_.setViewportIgnoreDragFlag(true);
    brightnessSlider_.setColour(juce::Slider::trackColourId, palette::level);
    brightnessSlider_.setColour(juce::Slider::thumbColourId, palette::text);
    brightnessSlider_.onValueChange = [this]
    {
        if (onDisplayBrightnessChange)
            onDisplayBrightnessChange(juce::roundToInt(brightnessSlider_.getValue()));
    };
    brightnessMinus_.setRepeatSpeed(-1, -1);
    brightnessPlus_.setRepeatSpeed(-1, -1);
    brightnessMinus_.onClick = [this]
    {
        brightnessSlider_.setValue(brightnessSlider_.getValue() - brightnessStep,
                                   juce::sendNotificationSync);
    };
    brightnessPlus_.onClick = [this]
    {
        const auto current = juce::roundToInt(brightnessSlider_.getValue());
        const auto next = current == minimumBrightness ? brightnessStep : current + brightnessStep;
        brightnessSlider_.setValue(next, juce::sendNotificationSync);
    };
    rows_.addChildComponent(brightnessLabel_);
    rows_.addChildComponent(brightnessSlider_);
    rows_.addChildComponent(brightnessMinus_);
    rows_.addChildComponent(brightnessPlus_);

    addRow(deviceTypeRow_, "Audio system");
    addRow(deviceRow_, "Audio device");
    addRow(sampleRateRow_, "Sample rate");
    addRow(bufferSizeRow_, "Buffer size");

    const auto& layout = settings_.layout();
    for (std::size_t channel = 0; channel < layout.totalChannelCount(); ++channel)
    {
        auto& row = *inputRows_.emplace_back(std::make_unique<Row>());
        addRow(row, channelName(layout, channel) + " input");
        row.choices.onChange = [this, channel, &row]
        {
            if (const auto id = row.choices.getSelectedId(); id > 0)
                settings_.setInputChannel(channel, id - 1);
        };
    }

    // Item 1 is off, and item n + 2 device input n.
    addRow(syncRow_, "Visona Sync");
    syncRow_.choices.setTooltip("The input that Visona Sync's bar impulses come in on. Visona "
                                "measures how late the audio arrives after MIDI Clock from them.");
    syncRow_.choices.onChange = [this]
    {
        if (const auto id = syncRow_.choices.getSelectedId(); id > 0)
            settings_.setSyncInputChannel(id - 2);
    };

    addRow(midiRow_, "MIDI input");
    midiRow_.choices.onChange = [this]
    {
        if (const auto index = midiRow_.choices.getSelectedItemIndex(); index >= 0)
            if (midiIdentifiers_[index] != settings_.midiInput())
                showResult(settings_.selectMidiInput(midiIdentifiers_[index]));
    };

    deviceTypeRow_.choices.onChange = [this]
    {
        if (const auto index = deviceTypeRow_.choices.getSelectedItemIndex(); index >= 0)
            showResult(settings_.selectDeviceType(deviceTypes_[index]));
    };
    deviceRow_.choices.onChange = [this]
    {
        if (const auto index = deviceRow_.choices.getSelectedItemIndex(); index >= 0)
            showResult(settings_.selectDevice(devices_[index]));
    };
    sampleRateRow_.choices.onChange = [this]
    {
        if (const auto index = sampleRateRow_.choices.getSelectedItemIndex(); index >= 0)
            showResult(settings_.selectSampleRate(sampleRates_[index]));
    };
    bufferSizeRow_.choices.onChange = [this]
    {
        if (const auto index = bufferSizeRow_.choices.getSelectedItemIndex(); index >= 0)
            showResult(settings_.selectBufferSize(bufferSizes_[index]));
    };

    colourLabel_.setText("Waveform colour", juce::dontSendNotification);
    colourLabel_.setColour(juce::Label::textColourId, palette::textDim);
    colourLabel_.setFont(juce::FontOptions(15.0f));
    colourSwatches_.onColourChange = [this](std::size_t index)
    {
        if (onWaveformColourChange)
            onWaveformColourChange(index);
    };
    rows_.addAndMakeVisible(colourLabel_);
    rows_.addAndMakeVisible(colourSwatches_);
    writeHeadButton_.onClick = [this]
    {
        if (onWriteHeadChange)
            onWriteHeadChange(writeHeadButton_.getToggleState());
    };
    rows_.addAndMakeVisible(writeHeadButton_);

    viewLabel_.setText("View", juce::dontSendNotification);
    viewLabel_.setColour(juce::Label::textColourId, palette::textDim);
    viewLabel_.setFont(juce::FontOptions(15.0f));
    diagnosticsButton_.setButtonText("Diagnostics");
    fullScreenButton_.setButtonText("Full screen");
    diagnosticsButton_.onClick = [this]
    {
        if (onDiagnostics)
            onDiagnostics();
    };
    fullScreenButton_.onClick = [this]
    {
        if (onFullScreen)
            onFullScreen();
    };
    rows_.addChildComponent(viewLabel_);
    rows_.addChildComponent(diagnosticsButton_);
    rows_.addChildComponent(fullScreenButton_);

    errorLabel_.setColour(juce::Label::textColourId, palette::error);
    errorLabel_.setJustificationType(juce::Justification::topLeft);
    errorLabel_.setMinimumHorizontalScale(1.0f);
    addChildComponent(errorLabel_);

    settings_.deviceManager().addChangeListener(this);
    refresh();
}

SettingsPanel::~SettingsPanel()
{
    settings_.deviceManager().removeChangeListener(this);
}

void SettingsPanel::setViewControlsVisible(bool visible)
{
    if (visible == viewLabel_.isVisible())
        return;
    viewLabel_.setVisible(visible);
    diagnosticsButton_.setVisible(visible);
    fullScreenButton_.setVisible(visible && fullScreenVisible_);
    notifyPreferredHeight();
}

void SettingsPanel::setFullScreenVisible(bool visible)
{
    fullScreenVisible_ = visible;
    fullScreenButton_.setVisible(viewLabel_.isVisible() && visible);
}

void SettingsPanel::setWaveformColour(std::size_t index)
{
    colourSwatches_.setColour(index);
}

void SettingsPanel::setWriteHeadVisible(bool visible)
{
    writeHeadButton_.setToggleState(visible, juce::dontSendNotification);
}

void SettingsPanel::setDisplayBrightness(std::optional<int> percent)
{
    if (percent)
        brightnessSlider_.setValue(*percent, juce::dontSendNotification);
    brightnessSlider_.setEnabled(true);
    brightnessMinus_.setEnabled(percent && *percent > minimumBrightness);
    brightnessPlus_.setEnabled(percent && *percent < maximumBrightness);
    if (percent.has_value() != brightnessSlider_.isVisible())
    {
        brightnessSlider_.setVisible(percent.has_value());
        brightnessLabel_.setVisible(percent.has_value());
        brightnessMinus_.setVisible(percent.has_value());
        brightnessPlus_.setVisible(percent.has_value());
        notifyPreferredHeight();
    }
}

void SettingsPanel::setDisplayBrightnessUpdating()
{
    brightnessSlider_.setEnabled(false);
    brightnessMinus_.setEnabled(false);
    brightnessPlus_.setEnabled(false);
}

void SettingsPanel::setViewToggles(bool diagnostics, bool fullScreen)
{
    diagnosticsButton_.setToggleState(diagnostics, juce::dontSendNotification);
    fullScreenButton_.setToggleState(fullScreen, juce::dontSendNotification);
}

int SettingsPanel::preferredHeight() const
{
    return 2 * padding + titleHeight + rowGap + rowsHeight() +
           (errorLabel_.isVisible() ? errorHeight : 0);
}

int SettingsPanel::rowsHeight() const
{
    // The input rows, Visona Sync, MIDI, waveform colour, write head and optional view controls.
    auto rows = static_cast<int>(inputRows_.size()) + 4 + (viewLabel_.isVisible() ? 1 : 0);
    for (const auto* row : {&deviceTypeRow_, &deviceRow_, &sampleRateRow_, &bufferSizeRow_})
        if (row->choices.isVisible())
            ++rows;
    const auto brightnessHeight =
        brightnessSlider_.isVisible() ? brightnessLabelHeight + rowHeight + rowGap : 0;
    return rows * (rowHeight + rowGap) + brightnessHeight;
}

void SettingsPanel::refresh()
{
    auto* const device = settings_.deviceManager().getCurrentAudioDevice();
    refreshDeviceTypes();
    refreshDevices();
    refreshSampleRates(device);
    refreshBufferSizes(device);
    refreshInputChannels(device);
    refreshMidiInputs();
    notifyPreferredHeight();
}

void SettingsPanel::paint(juce::Graphics& g)
{
    g.fillAll(palette::background);
    const auto area = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(palette::surface);
    g.fillRoundedRectangle(area, 10.0f);
    g.setColour(palette::outline);
    g.drawRoundedRectangle(area, 10.0f, 1.0f);
}

void SettingsPanel::resized()
{
    auto area = getLocalBounds().reduced(padding);

    auto titleRow = area.removeFromTop(titleHeight);
    closeButton_.setBounds(titleRow.removeFromRight(96));
    title_.setBounds(titleRow);
    area.removeFromTop(rowGap);

    if (errorLabel_.isVisible())
        errorLabel_.setBounds(area.removeFromBottom(errorHeight));
    viewport_.setBounds(area);
    const auto contentHeight = rowsHeight();
    const auto scrollBarWidth =
        contentHeight > area.getHeight() ? viewport_.getScrollBarThickness() : 0;
    rows_.setSize(std::max(0, area.getWidth() - scrollBarWidth), contentHeight);
    area = rows_.getLocalBounds();

    const auto placeRow = [&](juce::Label& label, juce::Component& control)
    {
        if (!control.isVisible())
            return;
        auto bounds = area.removeFromTop(rowHeight);
        label.setBounds(bounds.removeFromLeft(labelWidth));
        control.setBounds(bounds);
        area.removeFromTop(rowGap);
    };
    if (brightnessSlider_.isVisible())
    {
        brightnessLabel_.setBounds(area.removeFromTop(brightnessLabelHeight));
        auto bounds = area.removeFromTop(rowHeight);
        brightnessMinus_.setBounds(bounds.removeFromLeft(rowHeight));
        brightnessPlus_.setBounds(bounds.removeFromRight(rowHeight));
        brightnessSlider_.setBounds(bounds);
        area.removeFromTop(rowGap);
    }
    for (auto* row : {&deviceTypeRow_, &deviceRow_, &sampleRateRow_, &bufferSizeRow_})
        placeRow(row->label, row->choices);
    for (auto& row : inputRows_)
        placeRow(row->label, row->choices);
    placeRow(syncRow_.label, syncRow_.choices);
    placeRow(midiRow_.label, midiRow_.choices);
    placeRow(colourLabel_, colourSwatches_);

    writeHeadButton_.setBounds(area.removeFromTop(rowHeight));
    area.removeFromTop(rowGap);

    if (viewLabel_.isVisible())
    {
        auto bounds = area.removeFromTop(rowHeight);
        viewLabel_.setBounds(bounds.removeFromLeft(labelWidth));
        diagnosticsButton_.setBounds(bounds.removeFromLeft((bounds.getWidth() - rowGap) / 2));
        bounds.removeFromLeft(rowGap);
        fullScreenButton_.setBounds(bounds);
        area.removeFromTop(rowGap);
    }
}

void SettingsPanel::visibilityChanged()
{
    if (isVisible())
    {
        viewport_.setViewPosition(0, 0);
        refresh();
    }
}

void SettingsPanel::changeListenerCallback(juce::ChangeBroadcaster*)
{
    refresh();
}

void SettingsPanel::addRow(Row& row, const juce::String& labelText)
{
    row.label.setText(labelText, juce::dontSendNotification);
    row.label.setColour(juce::Label::textColourId, palette::textDim);
    row.label.setFont(juce::FontOptions(15.0f));
    rows_.addAndMakeVisible(row.label);
    rows_.addAndMakeVisible(row.choices);
}

void SettingsPanel::showResult(const juce::String& error)
{
    errorLabel_.setText(error, juce::dontSendNotification);
    errorLabel_.setVisible(error.isNotEmpty());
    notifyPreferredHeight();
}

void SettingsPanel::notifyPreferredHeight()
{
    resized();
    if (onPreferredHeightChanged)
        onPreferredHeightChanged();
}

void SettingsPanel::refreshDeviceTypes()
{
    auto& deviceManager = settings_.deviceManager();
    deviceTypes_.clear();
    for (auto* type : deviceManager.getAvailableDeviceTypes())
        deviceTypes_.add(type->getTypeName());

    auto& choices = deviceTypeRow_.choices;
    choices.clear(juce::dontSendNotification);
    choices.addItemList(deviceTypes_, 1);
    choices.setSelectedItemIndex(deviceTypes_.indexOf(deviceManager.getCurrentAudioDeviceType()),
                                 juce::dontSendNotification);

    // On macOS there is only CoreAudio, so the row only appears where there is a choice.
    const bool hasChoice = deviceTypes_.size() > 1;
    deviceTypeRow_.label.setVisible(hasChoice);
    choices.setVisible(hasChoice);
}

void SettingsPanel::refreshDevices()
{
    auto& deviceManager = settings_.deviceManager();
    auto* const type = deviceManager.getCurrentDeviceTypeObject();
    devices_ = type != nullptr ? type->getDeviceNames(true) : juce::StringArray{};

    auto& choices = deviceRow_.choices;
    choices.clear(juce::dontSendNotification);
    choices.addItemList(devices_, 1);
    choices.setTextWhenNothingSelected(devices_.isEmpty() ? "No input devices" : "Choose a device");
    choices.setTextWhenNoChoicesAvailable("No input devices");

    const bool open = deviceManager.getCurrentAudioDevice() != nullptr;
    const auto current = deviceManager.getAudioDeviceSetup().inputDeviceName;
    choices.setSelectedItemIndex(open ? devices_.indexOf(current) : -1, juce::dontSendNotification);
}

void SettingsPanel::refreshSampleRates(juce::AudioIODevice* device)
{
    auto& choices = sampleRateRow_.choices;
    choices.clear(juce::dontSendNotification);
    sampleRates_ = device != nullptr ? device->getAvailableSampleRates() : juce::Array<double>{};
    for (int index = 0; index < sampleRates_.size(); ++index)
        choices.addItem(sampleRateText(sampleRates_[index]), index + 1);

    if (device != nullptr)
        choices.setSelectedItemIndex(sampleRates_.indexOf(device->getCurrentSampleRate()),
                                     juce::dontSendNotification);
    choices.setEnabled(device != nullptr);
}

void SettingsPanel::refreshBufferSizes(juce::AudioIODevice* device)
{
    auto& choices = bufferSizeRow_.choices;
    choices.clear(juce::dontSendNotification);
    bufferSizes_ = device != nullptr ? device->getAvailableBufferSizes() : juce::Array<int>{};
    const auto sampleRate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
    for (int index = 0; index < bufferSizes_.size(); ++index)
        choices.addItem(bufferSizeText(bufferSizes_[index], sampleRate), index + 1);

    if (device != nullptr)
        choices.setSelectedItemIndex(bufferSizes_.indexOf(device->getCurrentBufferSizeSamples()),
                                     juce::dontSendNotification);
    choices.setEnabled(device != nullptr);
}

void SettingsPanel::refreshInputChannels(juce::AudioIODevice* device)
{
    const auto inputNames =
        device != nullptr ? device->getInputChannelNames() : juce::StringArray{};
    for (std::size_t channel = 0; channel < inputRows_.size(); ++channel)
    {
        auto& choices = inputRows_[channel]->choices;
        choices.clear(juce::dontSendNotification);
        for (int input = 0; input < inputNames.size(); ++input)
            choices.addItem(inputChannelName(inputNames, input), input + 1);

        choices.setSelectedId(settings_.inputChannel(channel) + 1, juce::dontSendNotification);
        choices.setEnabled(!inputNames.isEmpty());
    }

    auto& sync = syncRow_.choices;
    sync.clear(juce::dontSendNotification);
    sync.addItem("Off", 1);
    for (int input = 0; input < inputNames.size(); ++input)
        sync.addItem(inputChannelName(inputNames, input), input + 2);
    sync.setSelectedId(settings_.syncInputChannel() + 2, juce::dontSendNotification);
    sync.setEnabled(!inputNames.isEmpty());
}

void SettingsPanel::refreshMidiInputs()
{
    auto& choices = midiRow_.choices;
    choices.clear(juce::dontSendNotification);
    midiIdentifiers_.clear();

    midiIdentifiers_.add({});
    choices.addItem("None", 1);
    const auto current = settings_.midiInput();
    bool found = current.isEmpty();
    for (const auto& device : juce::MidiInput::getAvailableDevices())
    {
        midiIdentifiers_.add(device.identifier);
        choices.addItem(device.name, midiIdentifiers_.size());
        found = found || device.identifier == current;
    }
    // A saved input that is missing stays chosen, so that the next start opens it again.
    if (!found)
    {
        midiIdentifiers_.add(current);
        choices.addItem(settings_.midiInputName() + " (not found)", midiIdentifiers_.size());
    }
    choices.setSelectedItemIndex(std::max(midiIdentifiers_.indexOf(current), 0),
                                 juce::dontSendNotification);
}

} // namespace visona
