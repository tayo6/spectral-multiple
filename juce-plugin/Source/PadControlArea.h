#pragma once

#include "PluginProcessor.h"
#include "PadUI.h"
#include <functional>
#include <memory>

/**
    Bottom control area of the pad design: the eleven columns of pad controls.

    Every control is a PadField - a design-exact button painted straight from
    the SVG geometry (Reverse, Delay Shift, Sample + hot-swap, Root, Detune,
    Width, Vol, Pan, Sample Start/End, Loop Start/End, Pogo rotary, Mixer /
    Insert, Voices and the AHDSR value + curve rows). Labels are painted by
    the area itself.

    Fields act on the selected pad (0..5). With the master pad (6) selected
    every control is greyed out and disabled - the master pad only offers the
    overlaid wave / spectrum view.

    Interactions: drag vertically to change values (Shift = fine, double-click
    = default), click toggles / cycles choice controls, clicking Sample (or
    dropping a file onto it) loads a sample into the selected pad.
*/
class PadControlArea final : public juce::Component,
                             public juce::FileDragAndDropTarget,
                             private juce::Timer
{
public:
    explicit PadControlArea (WaveLensProcessor& processor);
    ~PadControlArea() override;

    std::function<void()> onSampleStateChanged;

    void setSelectedPad (int padIndex); // 0..5, 6 = master (disabled)

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;

    class PadField final : public juce::Component,
                           public juce::SettableTooltipClient
    {
    public:
        enum class Kind
        {
            FloatDrag,  // drag a float parameter, text from formatter
            IntDrag,    // drag an int parameter (Voices)
            Toggle,     // Reverse: click toggles, "On" / "Off"
            Choice,     // Mixer / Insert: click cycles, indexed labels
            RootNote,   // pitch in semitones shown as a note name, cyan segment
            Curve,      // AHDSR per-segment curve selector (glyph + name)
            Sample,     // sample name + hot-swap icon, click loads a file
            Knob        // Pogo rotary dial
        };

        PadField (WaveLensProcessor& processor, Kind kind,
                  std::function<juce::String (int)> idForLayer,
                  std::function<juce::String (int)> auxIdForLayer,
                  std::function<juce::String (PadField&)> valueFormat,
                  bool showTriangle, juce::Justification textJustification,
                  std::function<void (PadField&)> clickAction = {});

        void setLayer (int layerIndex);
        int getLayer() const noexcept { return layer; }

        /** Current plain value of the primary parameter (used by formatters). */
        float getPlainValue() const;

        /** Sample length of the selected pad's sample (drives index fields). */
        juce::int64 sourceSamples = 0;

        void setExternalValues (juce::String sampleName, juce::int64 sampleCount)
        {
            name = sampleName;
            sourceSamples = sampleCount;
        }

        void paint (juce::Graphics&) override;
        void resized() override;

        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

    private:
        juce::RangedAudioParameter* getPrimaryParam() const;
        juce::RangedAudioParameter* getAuxiliaryParam() const;
        void setPlainValue (float plainValue);

        void paintButtonBody (juce::Graphics&, bool mutedStyle) const;
        void paintCurveGlyphAndText (juce::Graphics&);

        const Kind kind;
        const std::function<juce::String (int)> idForLayer;
        const std::function<juce::String (int)> auxIdForLayer;
        const std::function<juce::String (PadField&)> format;
        const bool hasTriangle;
        const juce::Justification justification;
        const std::function<void (PadField&)> clickAction;
        WaveLensProcessor& proc;

        int layer = 0;
        juce::String currentId, currentAuxId;
        juce::String name;

        // Drag state.
        bool dragging = false;
        bool dragWasGesture = false;
        double dragStartPlain = 0.0;
        int dragStartY = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadField)
    };

    void refreshSampleState();
    void promptSampleLoad();

    /** All 24 fields in a fixed order (layout + enable/sync iteration). */
    std::array<PadField*, 24> allFields();

    WaveLensProcessor& proc;
    int selectedPad = 0;
    bool sampleStateRefreshed = false;

    std::unique_ptr<PadField> reverseBtn;
    std::unique_ptr<PadField> delayShiftBtn;
    std::unique_ptr<PadField> sampleBtn;
    std::unique_ptr<PadField> rootBtn;
    std::unique_ptr<PadField> detuneBtn;
    std::unique_ptr<PadField> widthBtn;
    std::unique_ptr<PadField> volBtn;
    std::unique_ptr<PadField> panBtn;
    std::unique_ptr<PadField> sampleStartBtn;
    std::unique_ptr<PadField> sampleEndBtn;
    std::unique_ptr<PadField> loopStartBtn;
    std::unique_ptr<PadField> loopEndBtn;
    std::unique_ptr<PadField> pogoKnob;
    std::unique_ptr<PadField> pogoValueBtn;
    std::unique_ptr<PadField> routeBtn;
    std::unique_ptr<PadField> voicesBtn;
    std::unique_ptr<PadField> attackBtn;
    std::unique_ptr<PadField> attackCurveBtn;
    std::unique_ptr<PadField> decayBtn;
    std::unique_ptr<PadField> decayCurveBtn;
    std::unique_ptr<PadField> sustainBtn;
    std::unique_ptr<PadField> sustainCurveBtn;
    std::unique_ptr<PadField> releaseBtn;
    std::unique_ptr<PadField> releaseCurveBtn;

    std::shared_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadControlArea)
};
