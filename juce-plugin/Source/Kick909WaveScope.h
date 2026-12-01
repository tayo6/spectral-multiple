#pragma once

#include "PluginProcessor.h"
#include "Kick909Theme.h"

#include <functional>

/**
    Kick-909 waveform / spectrum display (SVG box at 15,40 / 1042 x 164).

    Waveform mode:
      - dark #242424 box, orange #F8A61C min/max trace of the selected pad
      - master overlay (header M) draws every loaded pad faintly behind it
      - time ruler with auto major ticks (100 ms @ default zoom, 4 minors each)
      - gray triangle flags for Sample Start / End (drag to trim)
      - orange loop band + flags for Loop Start / End (drag to set the loop)
      - orange playhead driven by the engine's live voice snapshots

    Spectrum mode (header floppy icon):
      - live FFT of the selected pad's engine output (log frequency axis)

    Mouse: drag = pan, wheel = zoom, click = audition the pad,
           drag a flag = move the corresponding marker, drop a file = load.
*/
class KickWaveScope final : public juce::Component,
                            public juce::SettableTooltipClient,
                            public juce::FileDragAndDropTarget
{
public:
    explicit KickWaveScope (WaveLensProcessor& processor);

    std::function<void()> onBrowseRequested;                 // click on empty scope
    std::function<void (const juce::File&)> onSampleDropped; // file drop
    std::function<void (float)> onZoomChanged;               // 1..32

    void setSelectedLayer (int layerIndex);
    void setMasterOverlay (bool active);
    bool isMasterOverlayWanted() const noexcept { return masterOverlay; }
    void setSpectrumMode (bool spectrum);
    void setZoom (float zoomFactor, bool notify);
    void refreshPlayhead();                                   // called by the editor timer

    void paint (juce::Graphics&) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    enum class DragMode { None, Pan, TrimStart, TrimEnd, LoopStart, LoopEnd };

    // ---- geometry helpers (canvas units -> local pixels) -------------------
    float waveHeight() const;             // current box height in canvas units
    juce::Rectangle<float> plotArea() const;

    // ---- painting ----------------------------------------------------------
    void paintWaveform (juce::Graphics&, juce::Rectangle<float> plot);
    void paintSpectrum (juce::Graphics&, juce::Rectangle<float> plot);
    void paintRuler (juce::Graphics&, juce::Rectangle<float> plot);
    void paintFlags (juce::Graphics&, juce::Rectangle<float> plot);

    void drawTrace (juce::Graphics&, juce::Rectangle<float> plot,
                    const LayeredSampleEngine::WaveformPreview& preview,
                    juce::Colour colour, float alpha,
                    float trimStart, float trimEnd);

    // ---- interaction --------------------------------------------------------
    DragMode flagAt (juce::Point<int> localPos) const;
    float xToNorm (float x, juce::Rectangle<float> plot) const;
    float normToX (float norm, juce::Rectangle<float> plot) const;
    void setParam (const juce::String& paramId, float plain);
    float getParam (const juce::String& paramId) const;

    WaveLensProcessor& proc;

    int layer = 0;
    bool masterOverlay = false;
    bool spectrum = false;
    float zoomFactor = 1.0f;
    float viewStart = 0.0f;      // 0..(1 - 1/zoom) of the sample
    float playheadNorm = -1.0f;  // -1 = hidden

    DragMode dragMode = DragMode::None;
    float dragStartView = 0.0f;
    juce::Point<int> dragStartPos;
    bool dragWasMovement = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickWaveScope)
};
