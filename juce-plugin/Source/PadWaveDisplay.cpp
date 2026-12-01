#include "PadWaveDisplay.h"

using namespace padui;

namespace pad
{
bool isAudioFile (const juce::String& path)
{
    static const char* extensions[] = { ".wav", ".aif", ".aiff", ".flac", ".ogg",
                                        ".mp3", ".opus", ".aac", ".m4a", ".mp4", ".3gp" };
    for (auto* e : extensions)
        if (path.endsWithIgnoreCase (e))
            return true;
    return false;
}
} // namespace pad

//==============================================================================
PadWaveDisplay::ZoomFader::ZoomFader()
{
    setTooltip ("Wave display zoom (drag; double-click to reset)");
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void PadWaveDisplay::ZoomFader::setZoom (float newZoom, bool notify)
{
    zoom = juce::jlimit (0.25f, 8.0f, newZoom);
    if (notify && onZoomChanged)
        onZoomChanged (zoom);
    repaint();
}

void PadWaveDisplay::ZoomFader::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // Relative geometry (design: 24 x 74 box, track at x+1, y 8..72).
    const float trackX = b.getX() + b.getWidth() * (1.0f / 24.0f);
    const float topY = b.getY() + b.getHeight() * (8.0f / 74.0f);
    const float botY = b.getY() + b.getHeight() * (72.0f / 74.0f);
    const float handleHalf = b.getHeight() * (9.0f / 74.0f);

    g.setColour (kSliderTrack);
    g.drawLine (trackX, topY, trackX, botY, juce::jmax (1.0f, b.getWidth() * 0.066f));

    // Handle: left-pointing triangle; centre = 1.0x, top = 8x, bottom = 0.25x.
    const float t = (std::log2 (zoom) + 2.0f) / 5.0f; // 0..1
    const float cy = juce::jlimit (topY + handleHalf, botY - handleHalf,
                                   botY - t * (botY - topY));

    juce::Path handle;
    handle.addTriangle (b.getRight(), cy - handleHalf,
                        b.getX() + b.getWidth() * 0.06f, cy,
                        b.getRight(), cy + handleHalf);
    g.setColour (kSliderHandleFill);
    g.fillPath (handle);
    g.setColour (kSliderHandleStroke);
    g.strokePath (handle, juce::PathStrokeType (juce::jmax (0.8f, b.getWidth() * 0.04f)));
}

void PadWaveDisplay::ZoomFader::mouseDown (const juce::MouseEvent&)
{
    dragStartZoom = zoom;
}

void PadWaveDisplay::ZoomFader::mouseDrag (const juce::MouseEvent& e)
{
    const float delta = -0.02f * (float) e.getDistanceFromDragStartY();
    setZoom (dragStartZoom * std::pow (2.0f, delta), true);
}

void PadWaveDisplay::ZoomFader::mouseDoubleClick (const juce::MouseEvent&)
{
    setZoom (1.0f, true);
}

//==============================================================================
void PadWaveDisplay::ChannelButton::paintButton (juce::Graphics& g, bool, bool)
{
    auto b = getLocalBounds().toFloat();
    const bool active = getToggleState();

    g.setColour (kBtnChannelFill);
    g.fillRect (b);
    g.setColour (active ? kDotOrange : kBtnChannelStroke);
    g.drawRect (b, 1.0f);

    // Design: 22 x 20 button, 11.5 px text, baseline 14 px from the top.
    g.setColour (active ? kText : kTextSecondary);
    g.setFont (valueFontSm().withPointHeight (b.getHeight() * 11.5f / 20.0f));
    g.drawSingleLineText (text, juce::roundToInt (b.getCentreX()),
                          juce::roundToInt (b.getY() + b.getHeight() * 0.7f),
                          juce::Justification::horizontallyCentred);
}

//==============================================================================
PadWaveDisplay::PadWaveDisplay (WaveLensProcessor& processor)
    : proc (processor)
{
    for (int i = 0; i < 4; ++i)
    {
        channelBtns[i].setToggleState (i == 0, juce::dontSendNotification);
        channelBtns[i].onClick = [this, i]
        {
            channelView = (ChannelView) i;
            for (int j = 0; j < 4; ++j)
                channelBtns[j].setToggleState (j == i, juce::dontSendNotification);
            repaint();
        };
        addAndMakeVisible (channelBtns[i]);
    }

    zoomFader.onZoomChanged = [this] (float) { repaint(); };
    addAndMakeVisible (zoomFader);

    startTimerHz (30);
}

PadWaveDisplay::~PadWaveDisplay()
{
    stopTimer();
}

void PadWaveDisplay::setSelectedPad (int padIndex)
{
    selectedPad = juce::jlimit (0, 6, padIndex);
    previewsValid = false;
    repaint();
}

void PadWaveDisplay::setSpectrumMode (bool shouldBeSpectrum)
{
    spectrumMode = shouldBeSpectrum;
    repaint();
}

void PadWaveDisplay::setMaximized (bool shouldBeMaximized)
{
    maximized = shouldBeMaximized;
    resized();
    repaint();
}

void PadWaveDisplay::refreshPreviews()
{
    const bool needAll = selectedPad >= 6;
    const int count = needAll ? 6 : 1;
    for (int i = 0; i < count; ++i)
        previews[(size_t) (needAll ? i : selectedPad)] = proc.getWaveformPreview (needAll ? i : selectedPad);
    previewsValid = true;
}

void PadWaveDisplay::timerCallback()
{
    // Cache the previews (lock-guarded) once per frame and repaint.
    refreshPreviews();
    repaint();
}

//==============================================================================
juce::Rectangle<float> PadWaveDisplay::displayRect() const noexcept
{
    const float h = (float) getHeight();
    return { 0.0f, 0.0f, 1042.0f * designScale(), h };
}

void PadWaveDisplay::resized()
{
    const float s = designScale();

    zoomFader.setBounds (juce::Rectangle<int> ((int) (1050.0f * s), 0,
                                               juce::roundToInt (24.0f * s),
                                               juce::roundToInt (74.0f * s)));

    for (int i = 0; i < 4; ++i)
    {
        const float y = display::kChannelBtnOffset (i) - display::kY;
        channelBtns[i].setBounds (juce::Rectangle<int> ((int) (1050.0f * s),
                                                        juce::roundToInt (y * s),
                                                        juce::roundToInt (display::kToolbarBtnW * s),
                                                        juce::roundToInt (display::kToolbarBtnH * s)));
    }
}

//==============================================================================
void PadWaveDisplay::paint (juce::Graphics& g)
{
    // First paint may happen before any timer tick (headless snapshots,
    // tightly serialised hosts): fetch previews lazily so the wave is there.
    if (! previewsValid)
        refreshPreviews();

    const auto box = displayRect();

    // Dark display container.
    g.setColour (kDisplayBg);
    g.fillRect (box);
    g.setColour (kDisplayStroke);
    g.drawRect (box, 1.0f);

    if (spectrumMode)
    {
        paintSpectrum (g, box);
        paintFrequencyRuler (g, box);
    }
    else
    {
        // Centre zero-crossing line.
        g.setColour (kCentreLine);
        g.drawLine (box.getX() + 1.0f, box.getCentreY(), box.getRight() - 1.0f, box.getCentreY(), 1.0f);

        paintWaveform (g, box);
        paintTimeRuler (g, box);
        paintFlags (g, box);
    }
}

namespace pad
{
/** Pick a "nice" ruler step (ms) so 6..9 major ticks fit the duration. */
float niceRulerStepMs (double durationMs)
{
    static const float steps[] = { 10.0f, 25.0f, 50.0f, 100.0f, 200.0f, 250.0f,
                                   500.0f, 1000.0f, 2000.0f, 5000.0f };
    for (float step : steps)
        if (durationMs / (double) step <= 9.0)
            return step;
    return 5000.0f;
}

juce::String timeRulerLabel (double ms)
{
    if (ms <= 0.5)
        return "0:00";
    const int totalMs = (int) (ms + 0.5);
    const int minutes = totalMs / 60000;
    const int seconds = (totalMs / 1000) % 60;
    const int millis = totalMs % 1000;
    return juce::String (minutes) + ":" + juce::String (seconds).paddedLeft ('0', 2)
         + ":" + juce::String (millis).paddedLeft ('0', 3);
}
} // namespace pad

void PadWaveDisplay::paintTimeRuler (juce::Graphics& g, juce::Rectangle<float> box)
{
    const double durationMs = (selectedPad < 6 && previews[(size_t) selectedPad].loaded)
                                  ? previews[(size_t) selectedPad].durationMs
                                  : 0.0;
    if (durationMs <= 0.0)
        return;

    const float bottom = box.getBottom();
    const float majorTop = bottom - display::kRulerMajorTop;
    const float minorTop = bottom - display::kRulerMinorTop;
    const float labelBaseline = bottom - display::kRulerLabelBaseline;

    g.setFont (labelFont());
    const float stepMs = pad::niceRulerStepMs (durationMs);

    // Major ticks + labels.
    for (int i = 0;; ++i)
    {
        const double ms = (double) stepMs * (double) i;
        const float x = box.getX() + (float) (ms / durationMs) * box.getWidth();
        if (x > box.getRight() - 2.0f)
            break;

        g.setColour (kTickMajor);
        g.drawLine (x, majorTop, x, bottom, 1.0f);
        g.setColour (kRulerText);
        g.drawSingleLineText (pad::timeRulerLabel (ms), juce::roundToInt (x + 4.0f),
                              juce::roundToInt (labelBaseline));
    }

    // Minor ticks: three between each pair of major ticks.
    g.setColour (kTickMinor);
    for (int k = 0;; ++k)
    {
        bool anyDrawn = false;
        for (int q = 1; q <= 3; ++q)
        {
            const double ms = (double) stepMs * ((double) k + (double) q * 0.25);
            const float x = box.getX() + (float) (ms / durationMs) * box.getWidth();
            if (x > box.getRight() - 2.0f)
                continue;
            g.drawLine (x, minorTop, x, bottom, 1.0f);
            anyDrawn = true;
        }
        if (! anyDrawn)
            break;
    }
}

void PadWaveDisplay::paintFrequencyRuler (juce::Graphics& g, juce::Rectangle<float> box)
{
    const float bottom = box.getBottom();
    const float majorTop = bottom - display::kRulerMajorTop;
    const float minorTop = bottom - display::kRulerMinorTop;
    const float labelBaseline = bottom - display::kRulerLabelBaseline;

    // 7 log-even major ticks 20 Hz .. 20 kHz (design ruler geometry).
    static const char* labels[] = { "20", "63", "200", "630", "2k", "6.3k", "20k" };

    g.setFont (labelFont());
    for (int i = 0; i < 7; ++i)
    {
        const float t = (float) i / 6.0f;
        const float x = box.getX() + t * box.getWidth();
        g.setColour (kTickMajor);
        g.drawLine (x, majorTop, x, bottom, 1.0f);
        g.setColour (kRulerText);
        g.drawSingleLineText (labels[i], juce::roundToInt (x + 4.0f), juce::roundToInt (labelBaseline));

        if (i < 6)
        {
            g.setColour (kTickMinor);
            for (int m = 1; m <= 3; ++m)
            {
                const float mx = box.getX() + (t + (float) m * (1.0f / 24.0f)) * box.getWidth();
                g.drawLine (mx, minorTop, mx, bottom, 1.0f);
            }
        }
    }
}

void PadWaveDisplay::paintWaveform (juce::Graphics& g, juce::Rectangle<float> box)
{
    if (! previewsValid)
        return;

    const float zoom = zoomFader.getZoom();
    const float centreY = box.getCentreY();
    const float halfH = box.getHeight() * 0.5f - 3.0f;
    const int trimLayer = juce::jlimit (0, 5, selectedPad);
    const bool singlePad = selectedPad < 6;
    const float trimStartPlain = proc.apvts.getRawParameterValue (ids::layerTrimStart (trimLayer))->load();
    const float trimEndPlain = proc.apvts.getRawParameterValue (ids::layerTrimEnd (trimLayer))->load();

    // Master pad: overlay every loaded pad. Single pad: just its trace.
    for (int layer = 0; layer < 6; ++layer)
    {
        if (selectedPad < 6 && layer != selectedPad)
            continue;

        const auto& preview = previews[(size_t) layer];
        if (! preview.loaded)
            continue;

        const float alpha = (selectedPad >= 6) ? 0.65f : 1.0f;

        // Per-channel envelope selection (B / M / L / R).
        const float* minEnv = preview.minimum.data();
        const float* maxEnv = preview.maximum.data();
        if (channelView != ChannelView::Both)
        {
            if (channelView == ChannelView::Left)
            {
                minEnv = preview.minimumL.data();
                maxEnv = preview.maximumL.data();
            }
            else if (channelView == ChannelView::Right)
            {
                minEnv = preview.minimumR.data();
                maxEnv = preview.maximumR.data();
            }
        }

        const int points = LayeredSampleEngine::kPreviewPoints;
        auto yFor = [centreY, halfH, zoom] (float v)
        { return centreY - juce::jlimit (-1.0f, 1.0f, v * zoom) * halfH; };

        juce::Path wave;
        bool started = false;
        for (int p = 0; p < points; ++p)
        {
            const float x = box.getX() + (float) p / (float) (points - 1) * box.getWidth();
            const float upper = yFor (maxEnv[p]);
            if (! started)
            {
                wave.startNewSubPath (x, upper);
                started = true;
            }
            else
                wave.lineTo (x, upper);
        }
        for (int p = points - 1; p >= 0; --p)
        {
            const float x = box.getX() + (float) p / (float) (points - 1) * box.getWidth();
            wave.lineTo (x, yFor (minEnv[p]));
        }
        wave.closeSubPath();

        // Dim the regions trimmed away from playback (single-pad view only).
        const bool trimmed = singlePad && (trimStartPlain > 0.002f || trimEndPlain < 0.998f);
        g.saveState();
        g.reduceClipRegion (box.toNearestInt());
        if (trimmed)
        {
            g.setColour (kWaveStroke.withAlpha (0.28f * alpha));
            g.strokePath (wave, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            juce::Rectangle<float> audible (box.getX() + trimStartPlain * box.getWidth(), box.getY(),
                                            (trimEndPlain - trimStartPlain) * box.getWidth(), box.getHeight());
            g.reduceClipRegion (audible.toNearestInt());
        }
        g.setColour (kWaveStroke.withAlpha (alpha));
        g.strokePath (wave, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
        g.restoreState();
    }
}

void PadWaveDisplay::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> box)
{
    if (! previewsValid)
        return;

    constexpr int bins = WaveLensProcessor::kSpectrumBins;
    const float bottom = box.getBottom() - 2.0f;
    const float top = box.getY() + 4.0f;
    const float dbFloor = -100.0f;

    auto yForDb = [top, bottom, dbFloor] (float db)
    { return juce::jmap (juce::jlimit (dbFloor, 0.0f, db), dbFloor, 0.0f, bottom, top); };

    for (int layer = 0; layer < 6; ++layer)
    {
        if (selectedPad < 6 && layer != selectedPad)
            continue;

        const auto& preview = previews[(size_t) layer];
        if (! preview.loaded)
            continue;

        // Static per-sample spectrum: filled area (per channel view).
        juce::Path area;
        area.startNewSubPath (box.getX(), bottom);
        for (int b = 0; b < bins; ++b)
        {
            const float x = box.getX() + (float) b / (float) (bins - 1) * box.getWidth();
            float db;
            switch (channelView)
            {
                case ChannelView::Left:   db = preview.spectrumDbL[(size_t) b]; break;
                case ChannelView::Right:  db = preview.spectrumDbR[(size_t) b]; break;
                case ChannelView::Mid:    db = 0.5f * (preview.spectrumDbL[(size_t) b]
                                                     + preview.spectrumDbR[(size_t) b]); break;
                case ChannelView::Both:
                default:                  db = juce::jmax (preview.spectrumDbL[(size_t) b],
                                                           preview.spectrumDbR[(size_t) b]); break;
            }
            area.lineTo (x, yForDb (db));
        }
        area.lineTo (box.getRight(), bottom);
        area.closeSubPath();

        g.setColour (kWaveStroke.withAlpha (selectedPad >= 6 ? 0.20f : 0.30f));
        g.fillPath (area);
    }

    // Live monitor spectrum on top (only while the host is rendering audio).
    for (int layer = 0; layer < 6; ++layer)
    {
        if (selectedPad < 6 && layer != selectedPad)
            continue;

        juce::Path live;
        bool started = false;
        for (int b = 0; b < bins; ++b)
        {
            const float db = proc.spectrumDb[(size_t) layer][(size_t) b].load();
            if (db <= dbFloor + 0.5f)
                continue;
            const float x = box.getX() + (float) b / (float) (bins - 1) * box.getWidth();
            if (! started)
            {
                live.startNewSubPath (x, yForDb (db));
                started = true;
            }
            else
                live.lineTo (x, yForDb (db));
        }

        if (started)
        {
            g.setColour (kWaveStroke.withAlpha (selectedPad >= 6 ? 0.55f : 0.9f));
            g.strokePath (live, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }
    }
}

void PadWaveDisplay::paintFlags (juce::Graphics& g, juce::Rectangle<float> box)
{
    if (selectedPad >= 6)
        return;

    const auto& preview = previews[(size_t) selectedPad];
    const float x0 = box.getX();
    const float w = box.getWidth();

    auto drawFlag = [&g, box] (float x, bool pointRight, juce::Colour fill)
    {
        const float top = box.getY() + display::kFlagTop;
        const float mid = box.getY() + display::kFlagMid;
        const float bot = box.getY() + display::kFlagBottom;
        const float width = display::kFlagW * (pointRight ? 1.0f : -1.0f);

        juce::Path flag;
        flag.startNewSubPath (x, top);
        flag.lineTo (x + width, mid);
        flag.lineTo (x, bot);
        flag.closeSubPath();

        g.setColour (fill);
        g.fillPath (flag);
        g.setColour (kFlagStroke);
        g.strokePath (flag, juce::PathStrokeType (1.0f));
    };

    // Sample start / end (grey, from the design). Only movable inside the
    // loaded sample; the design's edge flags sit at 0 / 1 by default.
    const float trimStart = proc.apvts.getRawParameterValue (ids::layerTrimStart (selectedPad))->load();
    const float trimEnd = proc.apvts.getRawParameterValue (ids::layerTrimEnd (selectedPad))->load();
    drawFlag (x0 + trimStart * w, true, kFlagFill);
    drawFlag (x0 + trimEnd * w, false, kFlagFill);

    // Loop flags (orange) appear once a real loop region is set.
    const float loopStart = proc.apvts.getRawParameterValue (ids::layerLoopStart (selectedPad))->load();
    const float loopEnd = proc.apvts.getRawParameterValue (ids::layerLoopEnd (selectedPad))->load();
    if (preview.loaded && loopEnd < trimEnd - 5.0e-4f && loopEnd - loopStart > 5.0e-4f)
    {
        drawFlag (x0 + loopStart * w, true, kLoopFlagFill);
        drawFlag (x0 + loopEnd * w, false, kLoopFlagFill);
    }
}

//==============================================================================
bool PadWaveDisplay::flagHitTest (juce::Point<float> pos, DragTarget& target) const
{
    if (selectedPad >= 6)
        return false;

    const auto box = displayRect();
    const auto plain = [this] (const juce::String& id)
    { return proc.apvts.getRawParameterValue (id)->load(); };

    struct Candidate
    {
        DragTarget target;
        float normalised;
    };

    const float trimStart = plain (ids::layerTrimStart (selectedPad));
    const float trimEnd = plain (ids::layerTrimEnd (selectedPad));
    const float loopStart = plain (ids::layerLoopStart (selectedPad));
    const float loopEnd = plain (ids::layerLoopEnd (selectedPad));
    const bool loopActive = loopEnd < trimEnd - 5.0e-4f && loopEnd - loopStart > 5.0e-4f;

    Candidate candidates[] {
        { DragTarget::SampleStart, trimStart },
        { DragTarget::SampleEnd, trimEnd }
    };
    if (loopActive)
    {
        // Loop flags are smaller; check them first.
        Candidate loopCandidates[] {
            { DragTarget::LoopStart, loopStart },
            { DragTarget::LoopEnd, loopEnd }
        };
        for (const auto& c : loopCandidates)
            if (std::abs (pos.x - (box.getX() + c.normalised * box.getWidth())) < 7.0f
                && pos.y < box.getY() + display::kFlagBottom + 4.0f)
            {
                target = c.target;
                return true;
            }
    }

    for (const auto& c : candidates)
        if (std::abs (pos.x - (box.getX() + c.normalised * box.getWidth())) < 8.0f
            && pos.y < box.getY() + display::kFlagBottom + 4.0f)
        {
            target = c.target;
            return true;
        }

    return false;
}

void PadWaveDisplay::mouseDown (const juce::MouseEvent& e)
{
    DragTarget target;
    if (flagHitTest (e.position.toFloat(), target))
    {
        beginFlagDrag (target);
        return;
    }

    // Clicking the display auditions the selected pad.
    if (selectedPad < 6 && displayRect().contains (e.position.toFloat()))
        proc.requestPreview (selectedPad);
}

void PadWaveDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragTarget == DragTarget::None)
        return;

    const auto box = displayRect();
    const float normalised = juce::jlimit (0.0f, 1.0f,
        (e.position.x - box.getX()) / juce::jmax (1.0f, box.getWidth()));
    updateFlagDrag (normalised);
}

void PadWaveDisplay::mouseUp (const juce::MouseEvent&)
{
    endFlagDrag();
}

void PadWaveDisplay::beginFlagDrag (DragTarget target)
{
    const int layer = juce::jlimit (0, 5, selectedPad);

    juce::String id;
    switch (target)
    {
        case DragTarget::SampleStart: id = ids::layerTrimStart (layer); break;
        case DragTarget::SampleEnd:   id = ids::layerTrimEnd (layer); break;
        case DragTarget::LoopStart:   id = ids::layerLoopStart (layer); break;
        case DragTarget::LoopEnd:     id = ids::layerLoopEnd (layer); break;
        case DragTarget::None:
        default: return;
    }

    dragParam = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id));
    if (dragParam == nullptr)
        return;

    const auto range = dragParam->getNormalisableRange();
    dragPlainMin = (float) range.start;
    dragPlainMax = (float) range.end;
    dragTarget = target;

    // Remember the opposite bound so drags never cross it.
    const auto plain = [this, layer] (const juce::String& otherId)
    { return proc.apvts.getRawParameterValue (otherId)->load(); };
    switch (target)
    {
        case DragTarget::SampleStart: dragOtherPlain = plain (ids::layerTrimEnd (layer)); dragNeedsLowerBound = true; break;
        case DragTarget::SampleEnd:   dragOtherPlain = plain (ids::layerTrimStart (layer)); dragNeedsLowerBound = false; break;
        case DragTarget::LoopStart:   dragOtherPlain = plain (ids::layerLoopEnd (layer)); dragNeedsLowerBound = true; break;
        case DragTarget::LoopEnd:     dragOtherPlain = plain (ids::layerLoopStart (layer)); dragNeedsLowerBound = false; break;
        case DragTarget::None:
        default: break;
    }

    dragParam->beginChangeGesture();
}

void PadWaveDisplay::updateFlagDrag (float sampleNormalised)
{
    if (dragParam == nullptr)
        return;

    float plain = juce::jlimit (dragPlainMin, dragPlainMax, sampleNormalised);
    plain = dragNeedsLowerBound ? juce::jmin (plain, dragOtherPlain - 0.004f)
                                : juce::jmax (plain, dragOtherPlain + 0.004f);
    plain = juce::jlimit (dragPlainMin, dragPlainMax, plain);

    dragParam->setValueNotifyingHost (dragParam->convertTo0to1 (plain));
    repaint();
}

void PadWaveDisplay::endFlagDrag()
{
    if (dragParam != nullptr)
        dragParam->endChangeGesture();
    dragParam = nullptr;
    dragTarget = DragTarget::None;
}

//==============================================================================
bool PadWaveDisplay::isInterestedInFileDrag (const juce::StringArray& files)
{
    return selectedPad < 6 && files.size() >= 1 && pad::isAudioFile (files[0]);
}

void PadWaveDisplay::filesDropped (const juce::StringArray& files, int, int)
{
    if (selectedPad < 6 && files.size() >= 1)
        loadFileIntoSelectedPad (juce::File (files[0]));
}

void PadWaveDisplay::loadFileIntoSelectedPad (const juce::File& file)
{
    if (selectedPad >= 6 || ! file.existsAsFile())
        return;

    juce::String error;
    if (! proc.loadSampleFile (selectedPad, file, error))
        juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon,
                                                "Sample load failed", error);
    else if (onSampleStateChanged)
        onSampleStateChanged();
}
