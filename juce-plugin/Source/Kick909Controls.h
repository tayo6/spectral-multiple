#pragma once

#include "PluginProcessor.h"
#include "Kick909Theme.h"

#include <functional>

/**
    Kick-909 bottom-row control set.

    Every tile is driven by two closures supplied by the editor:
      - read()  -> current plain parameter value (fresh atomic read, safe in paint)
      - write(v) -> push a new plain value to the APVTS with host gestures
    so switching pads simply rebinds the closures - no attachment lifetime
    juggling. All interaction behaviour (drag / wheel / double-click reset /
    click-to-cycle) matches the SVG's tri-indicator value windows.
*/
class KickParamTile final : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    struct Config
    {
        juce::String label;
        float defaultValue = 0.0f;
        juce::NormalisableRange<float> range { 0.0f, 1.0f, 0.001f };
        std::function<juce::String (float)> format;
        bool integer = false;              // snap drags to the range interval
        bool curveRow = false;             // ADSR tiles carry a "Curve" sub-row
        juce::Colour valueColour = k909::valueInk;
        juce::String tooltip;
    };

    explicit KickParamTile (const Config& config);

    void bind (std::function<float()> valueReader,
               std::function<void (float)> valueWriter,
               std::function<juce::String()> curveText = {},
               std::function<void()> curveCycle = {});

    /** Wrap mouse drags in host automation gestures (bound by the editor). */
    std::function<void()> gestureBegin, gestureEnd;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    float value() const;
    void commit (float plain);
    bool hitCurveRow (juce::Point<int> pos) const;

    const Config cfg;
    std::function<float()> reader;
    std::function<void (float)> writer;
    std::function<juce::String()> curveReader;
    std::function<void()> curveCycler;

    float dragStartValue = 0.0f;
    bool dragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickParamTile)
};

//==============================================================================
/** Rectangular click-toggle (Reverse, Mixer / Insert). */
class KickToggleTile final : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    struct Config
    {
        juce::String label;                 // small label above the button
        juce::String onText, offText;       // text inside the button
        juce::String tooltip;
    };

    explicit KickToggleTile (const Config& config);

    void bind (std::function<bool()> valueReader,
               std::function<void (bool)> valueWriter);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    const Config cfg;
    std::function<bool()> reader;
    std::function<void (bool)> writer;
    bool isOn() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickToggleTile)
};

//==============================================================================
/** Rotary tile used for Pogo. */
class KickKnobTile final : public juce::Component,
                          public juce::SettableTooltipClient
{
public:
    explicit KickKnobTile (juce::String labelText, juce::String tooltip);

    void bind (std::function<float()> valueReader,
               std::function<void (float)> valueWriter);

    std::function<void()> gestureBegin, gestureEnd;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void commit (float plain);

    const juce::String label;
    std::function<float()> reader;
    std::function<void (float)> writer;

    float dragStartValue = 0.0f;
    float dragStartX = 0.0f, dragStartY = 0.0f;
    bool dragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickKnobTile)
};

//==============================================================================
/** Sample name window: click = load, right-click = menu, accepts file drops. */
class KickSampleTile final : public juce::Component,
                             public juce::SettableTooltipClient,
                             public juce::FileDragAndDropTarget
{
public:
    KickSampleTile();

    std::function<void()> onBrowse;
    std::function<void()> onClear;
    std::function<void()> onToggleReverse;
    std::function<void()> onTogglePolarity;
    std::function<void (const juce::File&)> onFileDropped;

    void setText (juce::String text, bool missing, bool loaded);

    void paint (juce::Graphics&) override;
    void resized() override {}

    void mouseDown (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { isHover = false; repaint(); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    juce::String displayText;
    bool missingFile = false;
    bool hasSample = false;
    bool isHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickSampleTile)
};

//==============================================================================
/** Read-only live level window ("Out"). */
class KickMeterTile final : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    KickMeterTile();

    void bind (std::function<float()> levelReader);

    void paint (juce::Graphics&) override;

private:
    std::function<float()> reader;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickMeterTile)
};

//==============================================================================
/** PAD 1..6 pill strip + the "M" master-overlay dot label. */
class KickPadBar final : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    KickPadBar() = default;

    std::function<void (int)> onPadSelected;
    std::function<void()> onMasterToggled;

    void setSelected (int layerIndex);
    void setMasterOverlay (bool active);
    void setLoadedMask (int mask);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { updateHover (eventPosToPart (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { updateHover (-2); }

private:
    int selected = 0;
    int loadedMask = 0;
    bool masterActive = false;
    int hoverPad = -1;
    bool hoverMaster = false;

    static constexpr int numPads = 6;
    int eventPosToPart (juce::Point<int> local) const;
    void updateHover (int part);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickPadBar)
};

//==============================================================================
/** Circular header icon buttons: power, maximise/restore, waveform/spectrum. */
class KickHeaderIcon final : public juce::Button
{
public:
    enum class Kind { Power, Maximise, View };

    KickHeaderIcon (Kind kind, juce::String tooltip);

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    void drawGlyph (juce::Graphics&, juce::Rectangle<float> circle, bool active);
    const Kind kind;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickHeaderIcon)
};

//==============================================================================
/** Vertical zoom rail with the SVG's triangle handle. */
class KickZoomRail final : public juce::Component
{
public:
    KickZoomRail() = default;

    std::function<void (float)> onZoomChanged; // 1..32

    void setZoom (float zoomFactor);
    float getZoom() const noexcept { return zoom; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void commitFromY (float y);

    float zoom = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickZoomRail)
};

//==============================================================================
/** B / M / L / R scope-channel buttons (exclusive). */
class KickChannelBar final : public juce::Component
{
public:
    KickChannelBar() = default;

    // channel order as displayed: Both, Mid, Left, Right
    std::function<void (int)> onChannelSelected; // 0=B, 1=M, 2=L, 3=R

    void setSelected (int index); // -1 = none of the four

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    int selected = 0;
    static constexpr int numButtons = 4;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickChannelBar)
};
