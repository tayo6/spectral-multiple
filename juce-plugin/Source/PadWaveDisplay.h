#pragma once

#include "PluginProcessor.h"
#include "PadUI.h"
#include <functional>

/**
    The dark waveform / audio-frequency display of the pad design, including
    the right-hand channel toolbar (vertical zoom fader + B / M / L / R).

    Wave mode   : the selected pad's sample is drawn as the orange envelope
                  trace with the time ruler, draggable sample start / end
                  flags and loop flags (master pad overlays all six pads).
    Spectrum    : the pad's static sample spectrum plus the live FFT trace
                  from the processor monitor (master overlays all six).
    Maximised   : the display grows over the control area (header toggle).

    Clicking the display auditions the selected pad. Dropping an audio file
    onto it loads the sample into the selected pad.
*/
class PadWaveDisplay final : public juce::Component,
                             public juce::FileDragAndDropTarget,
                             private juce::Timer
{
public:
    explicit PadWaveDisplay (WaveLensProcessor& processor);
    ~PadWaveDisplay() override;

    std::function<void()> onSampleStateChanged;

    void setSelectedPad (int padIndex);          // 0..5, 6 = master overlay
    void setSpectrumMode (bool spectrumMode);
    void setMaximized (bool maximized);
    int getSelectedPad() const noexcept { return selectedPad; }

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void refreshPreviews();

    /** Vertical display-gain fader next to the B/M/L/R buttons. */
    class ZoomFader final : public juce::Component,
                            public juce::SettableTooltipClient
    {
    public:
        std::function<void (float)> onZoomChanged;

        ZoomFader();

        float getZoom() const noexcept { return zoom; }
        void setZoom (float newZoom, bool notify);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

    private:
        float zoom = 1.0f;
        float dragStartZoom = 1.0f;
    };

    /** B / M / L / R channel-view button. */
    class ChannelButton final : public juce::Button
    {
    public:
        ChannelButton (juce::String label, juce::String tooltip)
            : juce::Button ("Channel" + label), text (label)
        {
            setTooltip (tooltip);
            setClickingTogglesState (true);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        juce::String text;
    };

    enum class ChannelView { Both = 0, Mid, Left, Right };
    enum class DragTarget { None, SampleStart, SampleEnd, LoopStart, LoopEnd };

    // Design-space helpers (local coordinates; component spans design x 15..1087).
    juce::Rectangle<float> displayRect() const noexcept;
    float designScale() const noexcept { return (float) getWidth() / 1072.0f; }

    void paintTimeRuler (juce::Graphics& g, juce::Rectangle<float> box);
    void paintFrequencyRuler (juce::Graphics& g, juce::Rectangle<float> box);
    void paintWaveform (juce::Graphics& g, juce::Rectangle<float> box);
    void paintSpectrum (juce::Graphics& g, juce::Rectangle<float> box);
    void paintFlags (juce::Graphics& g, juce::Rectangle<float> box);

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void beginFlagDrag (DragTarget target);
    void updateFlagDrag (float sampleNormalised);
    void endFlagDrag();

    void loadFileIntoSelectedPad (const juce::File& file);
    bool flagHitTest (juce::Point<float> pos, DragTarget& target) const;

    WaveLensProcessor& proc;

    int selectedPad = 0;
    bool spectrumMode = false;
    bool maximized = false;
    ChannelView channelView = ChannelView::Both;

    ZoomFader zoomFader;
    ChannelButton channelBtns[4] {
        { "B", "Wave display: both channels" },
        { "M", "Wave display: mono (mid) sum" },
        { "L", "Wave display: left channel" },
        { "R", "Wave display: right channel" }
    };

    DragTarget dragTarget = DragTarget::None;
    juce::RangedAudioParameter* dragParam = nullptr;
    float dragPlainMin = 0.0f, dragPlainMax = 1.0f, dragOtherPlain = 1.0f;
    bool dragNeedsLowerBound = false;

    std::array<LayeredSampleEngine::WaveformPreview, 6> previews;
    bool previewsValid = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadWaveDisplay)
};
