#pragma once

#include "PluginProcessor.h"
#include "PadUI.h"
#include <functional>

/**
    Top header strip of the pad design (Docs/pad-ui-design.svg).

    Left:   device power dot + plug-in title.
    Centre: Pad 1..Pad 6 tabs + M (master pad). The selected tab is drawn as a
            seamless body-coloured notch; inactive tabs are grey pills. A pad's
            dot lights orange while a sample is loaded on it.
    Right:  two circular switch buttons -
              1. maximise / minimise the wave display
              2. switch the display between waves and audio frequency (FFT)
*/
class PadHeaderComponent final : public juce::Component
{
public:
    explicit PadHeaderComponent (WaveLensProcessor& processor);

    /** 0..5 = Pad 1..6, 6 = M (master overlay). */
    std::function<void (int padIndex)> onPadSelected;
    std::function<void (bool maximized)> onWaveMaximizeToggled;
    std::function<void (bool spectrumMode)> onSpectrumToggled;

    int getSelectedPad() const noexcept { return selectedPad; }
    bool isSpectrumMode() const noexcept;

    /** Refresh power / display-mode toggle states from the processor. */
    void syncFromProcessor();

    void setSelectedPad (int padIndex);
    void setSpectrumMode (bool spectrumMode, juce::NotificationType notification);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** Invisible hit-area button: painting is done by the header itself. */
    class HeaderZone final : public juce::Button
    {
    public:
        enum class Kind { Power, Pad, MasterPad, Maximize, Spectrum };

        HeaderZone (Kind k, juce::String name, juce::String tooltip)
            : juce::Button (name), kind (k)
        {
            setTooltip (tooltip);
            setClickingTogglesState (k != Kind::Pad && k != Kind::MasterPad);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        Kind getKind() const noexcept { return kind; }
        void paintButton (juce::Graphics&, bool, bool) override {}

    private:
        Kind kind;
    };

    void updateSpectrumFromParameter();

    WaveLensProcessor& proc;
    int selectedPad = 0;

    HeaderZone powerBtn { HeaderZone::Kind::Power, "PowerButton",
                          "Enable / bypass the plug-in" };
    HeaderZone padBtns[6] {
        { HeaderZone::Kind::Pad,      "Pad1Tab", "Select Pad 1 (PRE 1)" },
        { HeaderZone::Kind::Pad,      "Pad2Tab", "Select Pad 2 (PRE 2)" },
        { HeaderZone::Kind::Pad,      "Pad3Tab", "Select Pad 3 (PRE 3)" },
        { HeaderZone::Kind::Pad,      "Pad4Tab", "Select Pad 4 (MAIN 1)" },
        { HeaderZone::Kind::Pad,      "Pad5Tab", "Select Pad 5 (MAIN 2)" },
        { HeaderZone::Kind::Pad,      "Pad6Tab", "Select Pad 6 (MAIN 3)" }
    };
    HeaderZone masterBtn { HeaderZone::Kind::MasterPad, "MasterTab",
                           "Show the master pad: all six pad waves overlaid" };
    HeaderZone maximizeBtn { HeaderZone::Kind::Maximize, "WaveMaximizeButton",
                             "Maximise / minimise the wave display" };
    HeaderZone spectrumBtn { HeaderZone::Kind::Spectrum, "ViewModeButton",
                             "Switch between waves and audio frequency (FFT)" };

    std::atomic<float>* pView = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadHeaderComponent)
};
