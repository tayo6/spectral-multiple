#include "Kick909WaveScope.h"

#include <cmath>

namespace
{
    /** Log frequency axis 20 Hz .. 20 kHz -> 0..1 across the plot width. */
    float frequencyToNorm (float hz)
    {
        return std::log (juce::jmax (20.0f, hz) / 20.0f) / std::log (1000.0f);
    }
}

//==============================================================================
KickWaveScope::KickWaveScope (WaveLensProcessor& processor)
    : proc (processor)
{
    setName ("WaveScope");
    setTooltip ("Drag to pan, wheel to zoom, click to audition; drag the flags to trim or set the loop");
}

//--------------------------------------------------------------------------
void KickWaveScope::setSelectedLayer (int layerIndex)
{
    layer = juce::jlimit (0, WaveLensProcessor::kMaxSignals - 1, layerIndex);
    repaint();
}

void KickWaveScope::setMasterOverlay (bool active)
{
    masterOverlay = active;
    repaint();
}

void KickWaveScope::setSpectrumMode (bool)
{
    // The automatable "view" parameter is the single source of truth;
    // paint() re-reads it, so a plain repaint is all that is needed.
    repaint();
}

void KickWaveScope::setZoom (float zoomFactor_, bool notify)
{
    zoomFactor = juce::jlimit (1.0f, 32.0f, zoomFactor_);
    viewStart = juce::jlimit (0.0f, 1.0f - 1.0f / zoomFactor, viewStart);

    if (notify && onZoomChanged)
        onZoomChanged (zoomFactor);

    repaint();
}

void KickWaveScope::refreshPlayhead()
{
    float bestRemaining = -1.0f;
    float bestPlayhead = -1.0f;

    for (int v = 0; v < LayeredSampleEngine::kMaxVoicesPerLayer; ++v)
    {
        const auto snap = proc.getVoiceTailSnapshot (layer, v);
        if (! snap.active)
            continue;

        const float remaining = (float) (snap.inRelease ? snap.releaseRemainingSeconds
                                                        : snap.remainingSeconds);
        if (remaining > bestRemaining)
        {
            bestRemaining = remaining;
            bestPlayhead = (float) snap.playheadNorm;
        }
    }

    if (bestPlayhead != playheadNorm)
    {
        playheadNorm = bestPlayhead;
        repaint();
    }
}

//--------------------------------------------------------------------------
float KickWaveScope::waveHeight() const
{
    const float scale = (float) getWidth() / k909::waveW;
    return scale > 0.001f ? (float) getHeight() / scale : k909::waveH;
}

juce::Rectangle<float> KickWaveScope::plotArea() const
{
    const float scale = (float) getWidth() / k909::waveW;
    return getLocalBounds().toFloat().reduced (2.0f * scale, 2.0f * scale)
             .withTrimmedTop (k909::rulerH * scale);
}

float KickWaveScope::xToNorm (float x, juce::Rectangle<float> plot) const
{
    const float visible = (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth());
    return juce::jlimit (0.0f, 1.0f, viewStart + visible / zoomFactor);
}

float KickWaveScope::normToX (float norm, juce::Rectangle<float> plot) const
{
    return plot.getX() + (norm - viewStart) * zoomFactor * plot.getWidth();
}

float KickWaveScope::getParam (const juce::String& paramId) const
{
    return proc.apvts.getRawParameterValue (paramId)->load (std::memory_order_relaxed);
}

void KickWaveScope::setParam (const juce::String& paramId, float plain)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (paramId)))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
        p->endChangeGesture();
    }
}

//--------------------------------------------------------------------------
void KickWaveScope::paint (juce::Graphics& g)
{
    // The automatable view parameter (Waveform / Spectrum) drives the mode.
    spectrum = getParam (ids::view) > 0.5f;

    const float scale = (float) getWidth() / k909::waveW;

    g.setColour (k909::waveBg);
    g.fillRect (getLocalBounds().toFloat());
    g.setColour (k909::waveBorder);
    g.drawRect (getLocalBounds().toFloat(), 1.0f * scale);

    const auto plot = plotArea();

    if (spectrum)
    {
        paintSpectrum (g, plot);
        return;
    }

    paintRuler (g, plot);
    paintWaveform (g, plot);
    paintFlags (g, plot);
}

//--------------------------------------------------------------------------
void KickWaveScope::paintRuler (juce::Graphics& g, juce::Rectangle<float> plot)
{
    const auto preview = proc.getWaveformPreview (layer);
    if (! preview.loaded)
        return;

    const float scale = (float) getWidth() / k909::waveW;
    const float rulerTop = 1.0f * scale;
    const float totalMs = (float) preview.durationMs;
    const float visibleMs = totalMs / zoomFactor;

    // Major tick target: 100 ms at default zoom, scaled up as needed.
    static constexpr float candidates[] = { 10.0f, 25.0f, 50.0f, 100.0f, 250.0f, 500.0f,
                                            1000.0f, 2000.0f, 5000.0f, 10000.0f };
    float major = candidates[sizeof (candidates) / sizeof (candidates[0]) - 1];
    for (auto c : candidates)
        if (visibleMs / c <= 10.5f) { major = c; break; }
    const float minor = major * 0.25f; // 100 ms major / 25 ms minor per the SVG

    g.setFont (k909::rulerFont (scale));

    auto tick = [&] (float ms, bool isMajor)
    {
        const float norm = ms / totalMs;
        const float x = normToX (norm, plot);
        if (x < plot.getX() - 1.0f || x > plot.getRight() + 1.0f)
            return;

        const float len = isMajor ? 6.0f * scale : 3.0f * scale;
        g.setColour (isMajor ? k909::rulerInk : k909::gridDark);
        g.drawVerticalLine (juce::roundToInt (x), rulerTop, rulerTop + len);

        if (isMajor)
        {
            juce::String label;
            if (major >= 1000.0f)
                label = juce::String (juce::roundToInt (ms * 0.001f)) + "s";
            else
                label = juce::String (juce::roundToInt (ms)) + "ms";

            g.setColour (k909::rulerInk);
            const auto textBox = juce::Rectangle<float> (x + 3.0f * scale, rulerTop + 1.0f * scale,
                                                         60.0f * scale, 9.0f * scale);
            g.drawText (label, textBox, juce::Justification::centredLeft);
        }
    };

    const float startMs = viewStart * totalMs;
    const float endMs = startMs + visibleMs;
    for (float ms = std::floor (startMs / minor) * minor; ms <= endMs + minor; ms += minor)
        tick (ms, std::abs (std::fmod (ms + 0.01f * minor, major)) < 0.5f * minor);
}

//--------------------------------------------------------------------------
void KickWaveScope::drawTrace (juce::Graphics& g, juce::Rectangle<float> plot,
                               const LayeredSampleEngine::WaveformPreview& preview,
                               juce::Colour colour, float alpha,
                               float trimStart, float trimEnd)
{
    if (! preview.loaded)
        return;

    const int points = LayeredSampleEngine::kPreviewPoints;
    const float centreY = plot.getCentreY();
    const float halfH = plot.getHeight() * 0.5f;

    juce::Path wave;
    bool started = false;

    for (int px = (int) plot.getX(); px <= (int) plot.getRight(); ++px)
    {
        const float norm = xToNorm ((float) px, plot);
        const int idx = juce::jlimit (0, points - 1, juce::roundToInt (norm * (float) (points - 1)));

        // Only draw inside the pad's trim window; a faint stub marks the rest.
        const bool inTrim = norm >= trimStart && norm <= trimEnd;
        if (! inTrim && alpha > 0.5f)
            continue;

        const float lo = preview.minimum[(size_t) idx];
        const float hi = preview.maximum[(size_t) idx];

        const float yTop = centreY - hi * halfH;
        const float yBottom = centreY - lo * halfH;

        if (! started)
        {
            wave.startNewSubPath ((float) px, yTop);
            started = true;
        }
        else
        {
            wave.lineTo ((float) px, yTop);
        }
        wave.lineTo ((float) px, yBottom);
    }

    if (started)
    {
        g.setColour (colour.withAlpha (alpha));
        g.strokePath (wave, juce::PathStrokeType (1.0f));
    }
}

//--------------------------------------------------------------------------
void KickWaveScope::paintWaveform (juce::Graphics& g, juce::Rectangle<float> plot)
{
    const float scale = (float) getWidth() / k909::waveW;

    // Zero line
    g.setColour (k909::zeroLine);
    g.drawHorizontalLine (juce::roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());

    const auto preview = proc.getWaveformPreview (layer);

    // Master overlay: every other loaded pad stacked faintly behind
    if (masterOverlay)
    {
        for (int l = 0; l < WaveLensProcessor::kMaxSignals; ++l)
        {
            if (l == layer)
                continue;
            drawTrace (g, plot, proc.getWaveformPreview (l), k909::waveTrace, 0.16f, 0.0f, 1.0f);
        }
    }

    if (! preview.loaded)
    {
        g.setColour (k909::rulerInk.withAlpha (0.55f));
        g.setFont (k909::rulerFont (scale * 1.6f));
        g.drawText ("PAD " + juce::String (layer + 1) + ": click to load a sample",
                    plot, juce::Justification::centred);
        return;
    }

    const float trimStart = getParam (ids::layerTrimStart (layer));
    const float trimEnd = getParam (ids::layerTrimEnd (layer));
    drawTrace (g, plot, preview, k909::waveTrace, 0.95f, trimStart, trimEnd);

    // Playhead
    if (playheadNorm >= 0.0f && playheadNorm <= 1.0f)
    {
        const float x = normToX (playheadNorm, plot);
        if (x >= plot.getX() && x <= plot.getRight())
        {
            g.setColour (k909::accent.withAlpha (0.85f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
        }
    }
}

//--------------------------------------------------------------------------
void KickWaveScope::paintFlags (juce::Graphics& g, juce::Rectangle<float> plot)
{
    const auto preview = proc.getWaveformPreview (layer);
    if (! preview.loaded)
        return;

    const float scale = (float) getWidth() / k909::waveW;
    const float flagH = 7.0f * scale;
    const float topY = plot.getY() - 2.0f * scale;

    const float trimStart = getParam (ids::layerTrimStart (layer));
    const float trimEnd = getParam (ids::layerTrimEnd (layer));
    const float loopStart = getParam (ids::layerLoopStart (layer));
    const float loopEnd = getParam (ids::layerLoopEnd (layer));

    // Sustain loop band (engaged region highlighted, per the SVG)
    const float loopX1 = normToX (loopStart, plot);
    const float loopX2 = normToX (loopEnd, plot);
    if (loopEnd - loopStart > 0.001f)
    {
        g.setColour (k909::waveTrace.withAlpha (0.14f));
        g.fillRect (juce::Rectangle<float> (loopX1, plot.getY(), loopX2 - loopX1, plot.getHeight()));
    }

    auto flag = [&] (float norm, juce::Colour colour)
    {
        const float x = normToX (norm, plot);
        if (x < plot.getX() - 1.0f || x > plot.getRight() + 1.0f)
            return;

        g.setColour (colour);
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());

        juce::Path tri;
        tri.addTriangle (x, topY,
                         x, topY + flagH,
                         x + flagH * 0.72f, topY + flagH * 0.5f);
        g.fillPath (tri);
    };

    flag (trimStart, k909::flagGrey);
    flag (trimEnd, k909::flagGrey);
    flag (loopStart, k909::waveTrace);
    flag (loopEnd, k909::waveTrace);
}

//--------------------------------------------------------------------------
void KickWaveScope::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> plot)
{
    const float scale = (float) getWidth() / k909::waveW;

    // dB gridlines
    g.setFont (k909::rulerFont (scale));
    for (int db = -20; db >= -80; db -= 20)
    {
        const float y = plot.getY() + (float) (-db) / 100.0f * plot.getHeight();
        g.setColour (k909::gridDark);
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (k909::rulerInk.withAlpha (0.7f));
        g.drawText (juce::String (db) + " dB",
                    juce::Rectangle<float> (plot.getX() + 3.0f * scale, y - 9.0f * scale,
                                            44.0f * scale, 9.0f * scale),
                    juce::Justification::centredLeft);
    }

    // Frequency gridlines + labels
    static constexpr float marks[] = { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f };
    for (auto hz : marks)
    {
        const float x = plot.getX() + frequencyToNorm (hz) * plot.getWidth();
        g.setColour (k909::gridDark);
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());

        juce::String label;
        if (hz >= 1000.0f)
            label = juce::String (juce::roundToInt (hz * 0.001f)) + "k";
        else
            label = juce::String (juce::roundToInt (hz));

        g.setColour (k909::rulerInk);
        g.drawText (label, juce::Rectangle<float> (x + 2.0f * scale, plot.getBottom() - 10.0f * scale,
                                                   34.0f * scale, 9.0f * scale),
                    juce::Justification::centredLeft);
    }

    // Spectrum: master overlay blends every layer, otherwise the selected pad
    juce::Path curve;
    const int bins = WaveLensProcessor::kSpectrumBins;
    bool started = false;
    bool anySignal = false;

    for (int b = 0; b < bins; ++b)
    {
        float db = proc.spectrumDb[(size_t) layer][(size_t) b].load (std::memory_order_relaxed);
        if (masterOverlay)
        {
            for (int l = 0; l < WaveLensProcessor::kMaxSignals; ++l)
                db = juce::jmax (db, proc.spectrumDb[(size_t) l][(size_t) b].load (std::memory_order_relaxed));
        }

        if (db > -95.0f)
            anySignal = true;

        const float norm = (float) b / (float) (bins - 1);
        const float x = plot.getX() + norm * plot.getWidth();
        const float clampedDb = juce::jlimit (-100.0f, 0.0f, db);
        const float y = plot.getY() + (-clampedDb / 100.0f) * plot.getHeight();

        if (! started)
        {
            curve.startNewSubPath (x, y);
            started = true;
        }
        else
        {
            curve.lineTo (x, y);
        }
    }

    if (started)
    {
        auto fill = curve;
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();

        g.setColour (k909::waveTrace.withAlpha (0.22f));
        g.fillPath (fill);
        g.setColour (k909::waveTrace);
        g.strokePath (curve, juce::PathStrokeType (1.4f * scale));
    }

    // Idle watermark: only while the analysed signal is essentially silent,
    // so the label never sits on top of a live spectrum curve.
    if (! anySignal)
    {
        g.setColour (k909::rulerInk.withAlpha (0.55f));
        g.setFont (k909::rulerFont (scale * 1.5f));
        g.drawText ("SPECTRUM", plot.withTrimmedTop (plot.getHeight() * 0.5f - 6.0f * scale)
                                     .withHeight (12.0f * scale), juce::Justification::centred);
    }
}

//--------------------------------------------------------------------------
KickWaveScope::DragMode KickWaveScope::flagAt (juce::Point<int> localPos) const
{
    const auto preview = proc.getWaveformPreview (layer);
    if (! preview.loaded)
        return DragMode::None;

    const auto plot = plotArea();
    const float scale = (float) getWidth() / k909::waveW;
    const float tolerance = 8.0f * scale;
    const float x = (float) localPos.x;

    auto near = [&] (float norm)
    {
        return std::abs (normToX (norm, plot) - x) <= tolerance;
    };

    if (near (getParam (ids::layerLoopEnd (layer))))    return DragMode::LoopEnd;
    if (near (getParam (ids::layerLoopStart (layer))))  return DragMode::LoopStart;
    if (near (getParam (ids::layerTrimEnd (layer))))    return DragMode::TrimEnd;
    if (near (getParam (ids::layerTrimStart (layer))))  return DragMode::TrimStart;

    return DragMode::None;
}

//--------------------------------------------------------------------------
void KickWaveScope::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;

    const auto preview = proc.getWaveformPreview (layer);
    if (! preview.loaded)
    {
        if (onBrowseRequested)
            onBrowseRequested();
        return;
    }

    const auto flag = flagAt (e.getPosition());
    dragMode = flag == DragMode::None ? DragMode::Pan : flag;
    dragStartView = viewStart;
    dragStartPos = e.getPosition();
    dragWasMovement = false;
}

void KickWaveScope::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode == DragMode::None || ! e.mods.isLeftButtonDown())
        return;

    const auto plot = plotArea();

    if (std::abs (e.getDistanceFromDragStartX()) > 2 || std::abs (e.getDistanceFromDragStartY()) > 2)
        dragWasMovement = true;

    switch (dragMode)
    {
        case DragMode::Pan:
        {
            const float dxNorm = (float) (e.getDistanceFromDragStartX()) / plot.getWidth() / zoomFactor;
            viewStart = juce::jlimit (0.0f, 1.0f - 1.0f / zoomFactor, dragStartView - dxNorm);
            break;
        }

        case DragMode::TrimStart:
        {
            const float next = xToNorm ((float) e.x, plot);
            const float trimEnd = getParam (ids::layerTrimEnd (layer));
            setParam (ids::layerTrimStart (layer), juce::jlimit (0.0f, trimEnd - 0.001f, next));
            break;
        }

        case DragMode::TrimEnd:
        {
            const float next = xToNorm ((float) e.x, plot);
            const float trimStart = getParam (ids::layerTrimStart (layer));
            setParam (ids::layerTrimEnd (layer), juce::jlimit (trimStart + 0.001f, 1.0f, next));
            break;
        }

        case DragMode::LoopStart:
        {
            const float next = xToNorm ((float) e.x, plot);
            const float loopEnd = getParam (ids::layerLoopEnd (layer));
            setParam (ids::layerLoopStart (layer), juce::jlimit (0.0f, loopEnd - 0.001f, next));
            break;
        }

        case DragMode::LoopEnd:
        {
            const float next = xToNorm ((float) e.x, plot);
            const float loopStart = getParam (ids::layerLoopStart (layer));
            setParam (ids::layerLoopEnd (layer), juce::jlimit (loopStart + 0.001f, 1.0f, next));
            break;
        }

        case DragMode::None:
        default:
            break;
    }

    repaint();
}

void KickWaveScope::mouseUp (const juce::MouseEvent& e)
{
    if (dragMode == DragMode::None)
        return;

    // A click without movement auditions the pad.
    if (! dragWasMovement && ! e.mods.isPopupMenu())
        proc.requestTrigger();

    dragMode = DragMode::None;
    dragWasMovement = false;
}

void KickWaveScope::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto preview = proc.getWaveformPreview (layer);
    if (! preview.loaded)
        return;

    // Wheel = zoom around the pointer; shift+wheel = pan.
    if (e.mods.isShiftDown())
    {
        const float pan = (float) wheel.deltaX - (float) wheel.deltaY;
        viewStart = juce::jlimit (0.0f, 1.0f - 1.0f / zoomFactor, viewStart - pan / zoomFactor * 0.5f);
    }
    else
    {
        const float next = zoomFactor * (wheel.deltaY > 0.0f ? 1.25f : 0.8f);
        setZoom (next, true);
    }

    repaint();
}

void KickWaveScope::mouseDoubleClick (const juce::MouseEvent&)
{
    viewStart = 0.0f;
    setZoom (1.0f, true);
}

//--------------------------------------------------------------------------
bool KickWaveScope::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (files.size() != 1)
        return false;

    static const char* exts[] = { ".wav", ".aif", ".aiff", ".flac", ".ogg", ".mp3",
                                  ".opus", ".aac", ".m4a", ".mp4", ".3gp" };
    for (auto* ext : exts)
        if (files[0].endsWithIgnoreCase (ext))
            return true;

    return false;
}

void KickWaveScope::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() == 1 && onSampleDropped)
        onSampleDropped (juce::File (files[0]));
}
