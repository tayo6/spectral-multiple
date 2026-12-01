#include "PadControlArea.h"

namespace
{
using namespace padui;

/** Elide a string to a pixel width, marking the cut with a tilde. */
juce::String elideToWidth (const juce::String& text, const juce::Font& font, float maxWidth)
{
    if (font.getStringWidth (text) <= maxWidth)
        return text;
    juce::String elided = text;
    while (elided.isNotEmpty() && font.getStringWidth (elided) > maxWidth)
        elided = elided.dropLastCharacters (1);
    return elided.dropLastCharacters (1) + "~";
}

/** The 4 design curve presets as (FL mode, tension) pairs. */
struct CurvePreset
{
    CurveShape shape;
    int mode;      // engine FL curve mode (1 = Smooth, 2 = Single curve)
    float tension; // engine segment tension
};

const CurvePreset curvePresets[] {
    { CurveShape::Log,    2,  0.8f },
    { CurveShape::Exp,    2, -0.8f },
    { CurveShape::Lin,    2,  0.0f },
    { CurveShape::SCurve, 1,  0.0f }
};

/** Map (mode, tension) back to the closest displayed shape. */
CurveShape shapeFromParams (int mode, float tension)
{
    for (const auto& preset : curvePresets)
        if (mode == preset.mode && std::abs (tension - preset.tension) < 0.05f)
            return preset.shape;
    if (mode == 1)
        return CurveShape::SCurve;
    if (mode == 2)
        return tension > 0.25f ? CurveShape::Log
             : tension < -0.25f ? CurveShape::Exp
             : CurveShape::Lin;
    return CurveShape::Lin; // legacy Hold / Sine / Stairs ... display their own name
}
} // namespace

//==============================================================================
PadControlArea::PadField::PadField (WaveLensProcessor& processor,
                                    Kind fieldKind,
                                    std::function<juce::String (int)> primaryIdFor,
                                    std::function<juce::String (int)> auxiliaryIdFor,
                                    std::function<juce::String (PadField&)> valueFormat,
                                    bool showTriangle,
                                    juce::Justification textJustification,
                                    std::function<void (PadField&)> onClick)
    : kind (fieldKind),
      idForLayer (std::move (primaryIdFor)),
      auxIdForLayer (std::move (auxiliaryIdFor)),
      format (std::move (valueFormat)),
      hasTriangle (showTriangle),
      justification (textJustification),
      clickAction (std::move (onClick)),
      proc (processor)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setLayer (0);
}

void PadControlArea::PadField::setLayer (int layerIndex)
{
    layer = juce::jlimit (0, 5, layerIndex);
    currentId = idForLayer != nullptr ? idForLayer (layer) : juce::String();
    currentAuxId = auxIdForLayer != nullptr ? auxIdForLayer (layer) : juce::String();
    repaint();
}

juce::RangedAudioParameter* PadControlArea::PadField::getPrimaryParam() const
{
    if (currentId.isEmpty())
        return nullptr;
    return dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (currentId));
}

juce::RangedAudioParameter* PadControlArea::PadField::getAuxiliaryParam() const
{
    if (currentAuxId.isEmpty())
        return nullptr;
    return dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (currentAuxId));
}

float PadControlArea::PadField::getPlainValue() const
{
    if (currentId.isEmpty())
        return 0.0f;
    if (auto* raw = proc.apvts.getRawParameterValue (currentId))
        return raw->load();
    return 0.0f;
}

void PadControlArea::PadField::setPlainValue (float plainValue)
{
    if (auto* param = getPrimaryParam())
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

//==============================================================================
void PadControlArea::PadField::paintButtonBody (juce::Graphics& g, bool mutedStyle) const
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (mutedStyle ? kBtnMutedFill : kBtnActiveFill);
    g.fillRect (b);
    g.setColour (mutedStyle ? kBtnMutedStroke : kBtnActiveStroke);
    g.drawRect (b, 1.0f);
}

void PadControlArea::PadField::paint (juce::Graphics& g)
{
    const bool enabled = isEnabled();
    const auto b = getLocalBounds().toFloat();
    const float scale = (float) getHeight() / 19.0f; // design height of a value field

    if (kind == Kind::Knob)
    {
        // Pogo rotary dial (design: 270-degree arc, centre top tick, pointer).
        const float kScale = (float) getWidth() / 48.0f; // design knob zone width
        const juce::Point<float> centre = b.getCentre();
        const float arcR = b.getWidth() * (14.0f / 48.0f);
        const float knobR = b.getWidth() * (10.2f / 48.0f);
        const float value = juce::jlimit (-1.0f, 1.0f, getPlainValue());
        const float startAngle = juce::MathConstants<float>::pi * 0.75f;
        const float endAngle = juce::MathConstants<float>::pi * 2.25f;

        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (enabled ? kKnobArc : kKnobArc.withAlpha (0.45f));
        g.strokePath (arc, juce::PathStrokeType (2.2f * kScale, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

        g.setColour (enabled ? kKnobTick : kKnobTick.withAlpha (0.45f));
        g.drawLine (centre.x, centre.y - arcR - 2.5f * kScale,
                    centre.x, centre.y - arcR + 0.5f * kScale, 1.6f * kScale);

        g.setColour (enabled ? kKnobFill : kKnobFill.withAlpha (0.6f));
        g.fillEllipse (centre.x - knobR, centre.y - knobR, 2.0f * knobR, 2.0f * knobR);
        g.setColour (enabled ? kKnobStroke : kKnobStroke.withAlpha (0.5f));
        g.drawEllipse (centre.x - knobR, centre.y - knobR, 2.0f * knobR, 2.0f * knobR, 1.1f * kScale);

        const float angle = startAngle + (value + 1.0f) * 0.5f * (endAngle - startAngle);
        const juce::Point<float> tip (centre.x + std::cos (angle) * knobR * 0.92f,
                                      centre.y + std::sin (angle) * knobR * 0.92f);
        g.setColour (kKnobPointer);
        g.drawLine ({ centre, tip }, 1.8f * kScale);
        return;
    }

    if (kind == Kind::Sample)
    {
        // Muted button (161 of the field's 191 design px) + hot-swap icon.
        const auto buttonRect = b.withWidth (b.getWidth() * (161.0f / 191.0f));
        paintButtonBody (g, true);

        const juce::Font font (valueFont().withPointHeight (12.0f * scale));
        const juce::String text = enabled ? (name.isEmpty() ? "-" : name) : "Master";
        g.setColour (enabled ? kText : kDisabledText);
        g.setFont (font);
        g.drawSingleLineText (elideToWidth (text, font, buttonRect.getWidth() - 12.0f * scale),
                              juce::roundToInt (buttonRect.getX() + 6.0f * scale),
                              juce::roundToInt (b.getY() + 14.0f * scale));

        if (enabled)
            drawHotSwapIcon (g, { buttonRect.getRight() + 17.0f * scale, b.getCentreY() }, scale);
        return;
    }

    if (kind == Kind::RootNote)
    {
        // Base fill + cyan left segment (27 of 58 design px) + full border.
        paintButtonBody (g, false);
        g.setColour (enabled ? kRootCyan : kRootCyan.withAlpha (0.4f));
        g.fillRect (b.getX(), b.getY(), b.getWidth() * (27.0f / 58.0f), b.getHeight());
        g.setColour (kBtnActiveStroke);
        g.drawRect (b, 1.0f);

        g.setColour (enabled ? kText : kDisabledText);
        g.setFont (valueFont().withPointHeight (12.0f * scale));
        g.drawSingleLineText (format != nullptr ? format (*this) : juce::String(),
                              juce::roundToInt (b.getCentreX()),
                              juce::roundToInt (b.getY() + 14.0f * scale),
                              juce::Justification::horizontallyCentred);
        if (hasTriangle)
            drawValueTriangle (g, b, scale);
        return;
    }

    paintButtonBody (g, false);

    if (kind == Kind::Curve)
    {
        paintCurveGlyphAndText (g);
        drawCurveTriangle (g, b, scale);
        return;
    }

    // Generic value / toggle button.
    g.setColour (enabled ? kText : kDisabledText);
    g.setFont (valueFont().withPointHeight (12.0f * scale));
    g.drawSingleLineText (format != nullptr ? format (*this) : juce::String(),
                          juce::roundToInt (b.getCentreX()),
                          juce::roundToInt (b.getY() + 14.0f * scale),
                          juce::Justification::horizontallyCentred);

    if (hasTriangle && enabled)
        drawValueTriangle (g, b, scale);
}

void PadControlArea::PadField::paintCurveGlyphAndText (juce::Graphics& g)
{
    const bool enabled = isEnabled();
    const auto b = getLocalBounds().toFloat();
    const float scale = (float) getHeight() / 19.0f;

    CurveShape shape = CurveShape::Lin;
    bool legacy = false;
    juce::String legacyName;

    if (! currentAuxId.isEmpty())
    {
        // AHDSR curves: FL mode + tension parameters.
        const int mode = juce::roundToInt (getPlainValue());
        const float tension = getAuxiliaryParam() != nullptr
            ? proc.apvts.getRawParameterValue (currentAuxId)->load()
            : 0.0f;

        static const juce::StringArray legacyNames { "Hold", "Smooth", "Single", "Sine",
                                                     "Stairs", "Sm-St", "Pulse", "Wave" };
        switch (mode)
        {
            case 1:
            case 2:
                shape = shapeFromParams (mode, tension);
                break;
            default:
                legacy = true;
                legacyName = legacyNames[juce::jlimit (0, 7, mode)];
                break;
        }
    }
    else
    {
        // Sustain curve: choice parameter { Log, Exp, Lin, S-Crv }.
        switch (juce::roundToInt (getPlainValue()))
        {
            case 0:  shape = CurveShape::Log; break;
            case 1:  shape = CurveShape::Exp; break;
            case 3:  shape = CurveShape::SCurve; break;
            default: shape = CurveShape::Lin; break;
        }
    }

    const juce::String text = legacy ? legacyName : curveShapeName (shape);
    const bool drawGlyph = ! legacy && enabled;

    if (drawGlyph)
        drawCurveGlyph (g, b, shape, scale);

    g.setColour (enabled ? kText : kDisabledText);
    g.setFont (valueFontSm().withPointHeight (11.5f * scale));
    g.drawSingleLineText (text,
                          juce::roundToInt (b.getX() + (drawGlyph ? 23.0f : 10.0f) * scale),
                          juce::roundToInt (b.getY() + 13.5f * scale));
}

void PadControlArea::PadField::resized() {}

//==============================================================================
void PadControlArea::PadField::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;

    dragging = true;
    dragWasGesture = false;
    dragStartY = e.y;
    dragStartPlain = getPlainValue();

    if (kind == Kind::FloatDrag || kind == Kind::IntDrag
        || kind == Kind::RootNote || kind == Kind::Knob)
        if (auto* param = getPrimaryParam())
            param->beginChangeGesture();
}

void PadControlArea::PadField::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || ! dragging)
        return;

    if (std::abs (e.y - dragStartY) < 3 && ! dragWasGesture)
        return;
    dragWasGesture = true;

    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const float dy = (float) (dragStartY - e.y);

    switch (kind)
    {
        case Kind::FloatDrag:
        {
            if (auto* param = getPrimaryParam())
            {
                const auto range = param->getNormalisableRange();
                const double span = (double) range.end - (double) range.start;
                const double delta = (double) dy * fine * span / 140.0;
                setPlainValue ((float) juce::jlimit ((double) range.start, (double) range.end,
                                                    dragStartPlain + delta));
            }
            break;
        }
        case Kind::IntDrag:
        {
            const int delta = juce::roundToInt (dy * fine / 12.0f);
            setPlainValue ((float) juce::jlimit (1, 16, juce::roundToInt (dragStartPlain) + delta));
            break;
        }
        case Kind::RootNote:
        {
            const int delta = juce::roundToInt (dy * fine / 9.0f);
            setPlainValue ((float) juce::jlimit (-24, 24, juce::roundToInt (dragStartPlain) + delta));
            break;
        }
        case Kind::Knob:
        {
            const float delta = dy * fine / 80.0f;
            setPlainValue (juce::jlimit (-1.0f, 1.0f, (float) dragStartPlain + delta));
            break;
        }
        case Kind::Toggle:
        case Kind::Choice:
        case Kind::Curve:
        case Kind::Sample:
        default:
            break;
    }

    repaint();
}

void PadControlArea::PadField::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;

    if (dragWasGesture)
    {
        if (kind == Kind::FloatDrag || kind == Kind::IntDrag
            || kind == Kind::RootNote || kind == Kind::Knob)
            if (auto* param = getPrimaryParam())
                param->endChangeGesture();
    }
    else
    {
        // Plain click: toggle / cycle / open actions.
        switch (kind)
        {
            case Kind::Toggle:
                setPlainValue (getPlainValue() > 0.5f ? 0.0f : 1.0f);
                break;

            case Kind::Choice:
                setPlainValue ((float) ((juce::roundToInt (getPlainValue()) + 1) % 2));
                break;

            case Kind::IntDrag: // Voices: click steps up and wraps.
                setPlainValue ((float) (juce::roundToInt (getPlainValue()) >= 16
                                            ? 1
                                            : juce::roundToInt (getPlainValue()) + 1));
                break;

            case Kind::Curve:
            {
                CurveShape current = CurveShape::Lin;
                if (! currentAuxId.isEmpty())
                {
                    current = shapeFromParams (juce::roundToInt (getPlainValue()),
                                               proc.apvts.getRawParameterValue (currentAuxId)->load());
                }
                else
                {
                    switch (juce::roundToInt (getPlainValue()))
                    {
                        case 0:  current = CurveShape::Log; break;
                        case 1:  current = CurveShape::Exp; break;
                        case 3:  current = CurveShape::SCurve; break;
                        default: current = CurveShape::Lin; break;
                    }
                }

                const auto& next = curvePresets[((int) current + 1) % 4];
                if (! currentAuxId.isEmpty())
                {
                    setPlainValue ((float) next.mode);
                    if (auto* tensionParam = getAuxiliaryParam())
                        tensionParam->setValueNotifyingHost (tensionParam->convertTo0to1 (next.tension));
                }
                else
                {
                    setPlainValue ((float) (int) next.shape);
                }
                break;
            }

            case Kind::FloatDrag:
            case Kind::RootNote:
            case Kind::Knob:
                break; // drag-only fields: plain clicks do nothing

            case Kind::Sample:
            default:
                if (clickAction != nullptr)
                    clickAction (*this);
                break;
        }
    }

    dragging = false;
    dragWasGesture = false;
    repaint();
}

void PadControlArea::PadField::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! isEnabled())
        return;

    if (auto* param = getPrimaryParam())
    {
        param->setValueNotifyingHost (param->getDefaultValue());
        if (kind == Kind::Curve && ! currentAuxId.isEmpty())
            if (auto* tensionParam = getAuxiliaryParam())
                tensionParam->setValueNotifyingHost (tensionParam->getDefaultValue());
        repaint();
    }
}

//==============================================================================
PadControlArea::PadControlArea (WaveLensProcessor& processor)
    : proc (processor)
{
    auto make = [this] (PadField::Kind kind,
                        std::function<juce::String (int)> idFor,
                        std::function<juce::String (int)> auxFor,
                        std::function<juce::String (PadField&)> fmt,
                        bool tri,
                        std::function<void (PadField&)> click = {})
    {
        return std::make_unique<PadField> (proc, kind, std::move (idFor), std::move (auxFor),
                                           std::move (fmt), tri, juce::Justification::centred,
                                           std::move (click));
    };

    reverseBtn = make (PadField::Kind::Toggle, ids::layerReverse, {},
                       [] (PadField& f) { return f.getPlainValue() > 0.5f ? "On" : "Off"; }, false);
    reverseBtn->setTooltip ("Reverse playback (click)");

    delayShiftBtn = make (PadField::Kind::FloatDrag, ids::layerDelay, {},
                          [] (PadField& f) { return formatMs (f.getPlainValue()); }, true);
    delayShiftBtn->setTooltip ("Delay shift (drag; Shift = fine; double-click = 0 ms)");

    sampleBtn = make (PadField::Kind::Sample, {}, {}, nullptr, false,
                      [this] (PadField&) { promptSampleLoad(); });
    sampleBtn->setTooltip ("Click to load a sample into the selected pad (or drop a file here)");

    rootBtn = make (PadField::Kind::RootNote, ids::layerPitch, {},
                    [] (PadField& f) { return noteName (f.getPlainValue()); }, false);
    rootBtn->setTooltip ("Root note (drag; double-click = C3)");

    detuneBtn = make (PadField::Kind::FloatDrag, ids::layerDetune, {},
                      [] (PadField& f) { return juce::String (f.getPlainValue(), 1) + " ct"; }, true);
    detuneBtn->setTooltip ("Detune (drag; double-click = 0 ct)");

    widthBtn = make (PadField::Kind::FloatDrag, ids::layerWidth, {},
                     [] (PadField& f) { return formatPercent (f.getPlainValue(), false); }, true);
    widthBtn->setTooltip ("Stereo width (drag; double-click = 100 %)");

    volBtn = make (PadField::Kind::FloatDrag, ids::layerGain, {},
                   [] (PadField& f) { return formatGainDb (f.getPlainValue()); }, true);
    volBtn->setTooltip ("Volume (drag; double-click = 0.0 dB)");

    panBtn = make (PadField::Kind::FloatDrag, ids::layerPan, {},
                   [] (PadField& f) { return formatPan (f.getPlainValue()); }, false);
    panBtn->setTooltip ("Pan (drag; double-click = centre)");

    sampleStartBtn = make (PadField::Kind::FloatDrag, ids::layerTrimStart, {},
                           [] (PadField& f)
                           { return formatSampleIndex ((double) f.getPlainValue() * (double) f.sourceSamples); },
                           false);
    sampleStartBtn->setTooltip ("Sample start (drag, or drag the grey flag on the wave)");

    sampleEndBtn = make (PadField::Kind::FloatDrag, ids::layerTrimEnd, {},
                         [] (PadField& f)
                         { return formatSampleIndex ((double) f.getPlainValue() * (double) f.sourceSamples); },
                         false);
    sampleEndBtn->setTooltip ("Sample end (drag, or drag the grey flag on the wave)");

    loopStartBtn = make (PadField::Kind::FloatDrag, ids::layerLoopStart, {},
                         [] (PadField& f)
                         { return formatSampleIndex ((double) f.getPlainValue() * (double) f.sourceSamples); },
                         false);
    loopStartBtn->setTooltip ("Loop start (loops engage once loop end is before the sample end)");

    loopEndBtn = make (PadField::Kind::FloatDrag, ids::layerLoopEnd, {},
                       [] (PadField& f)
                       { return formatSampleIndex ((double) f.getPlainValue() * (double) f.sourceSamples); },
                       false);
    loopEndBtn->setTooltip ("Loop end (drag before the sample end to enable looping)");

    pogoKnob = make (PadField::Kind::Knob, ids::layerPogo, {}, nullptr, false);
    pogoKnob->setTooltip ("Pogo pitch bend (drag vertically; double-click = 0)");

    pogoValueBtn = make (PadField::Kind::FloatDrag, ids::layerPogo, {},
                         [] (PadField& f) { return formatPercent (f.getPlainValue(), true); }, true);

    routeBtn = make (PadField::Kind::Choice, ids::layerRoute, {},
                     [] (PadField& f) { return juce::String (juce::roundToInt (f.getPlainValue()) + 1); }, true);
    routeBtn->setTooltip ("Mixer / Insert: 1 = Master mixer, 2 = dedicated insert bus only");

    voicesBtn = make (PadField::Kind::IntDrag, ids::layerVoices, {},
                      [] (PadField& f) { return juce::String (juce::roundToInt (f.getPlainValue())); }, true);
    voicesBtn->setTooltip ("Overlapping voices (drag; click steps; double-click = 4)");

    attackBtn = make (PadField::Kind::FloatDrag, ids::layerAttack, {},
                      [] (PadField& f) { return formatMs (f.getPlainValue()); }, true);
    attackCurveBtn = make (PadField::Kind::Curve, ids::layerAttackCurve, ids::layerAttackTension,
                           nullptr, false);
    attackCurveBtn->setTooltip ("Attack curve (click cycles Log / Exp / Lin / S-Crv)");

    decayBtn = make (PadField::Kind::FloatDrag, ids::layerDecay, {},
                     [] (PadField& f) { return formatMs (f.getPlainValue()); }, true);
    decayCurveBtn = make (PadField::Kind::Curve, ids::layerDecayCurve, ids::layerDecayTension,
                          nullptr, false);
    decayCurveBtn->setTooltip ("Decay curve (click cycles Log / Exp / Lin / S-Crv)");

    sustainBtn = make (PadField::Kind::FloatDrag, ids::layerSustain, {},
                       [] (PadField& f) { return formatPercent (f.getPlainValue(), false); }, true);
    sustainCurveBtn = make (PadField::Kind::Curve, ids::layerSustainCurve, {}, nullptr, false);
    sustainCurveBtn->setTooltip ("Sustain curve (click cycles Log / Exp / Lin / S-Crv)");

    releaseBtn = make (PadField::Kind::FloatDrag, ids::layerRelease, {},
                       [] (PadField& f) { return formatMs (f.getPlainValue()); }, true);
    releaseCurveBtn = make (PadField::Kind::Curve, ids::layerReleaseCurve, ids::layerReleaseTension,
                            nullptr, false);
    releaseCurveBtn->setTooltip ("Release curve (click cycles Log / Exp / Lin / S-Crv)");

    for (auto* field : allFields())
        addAndMakeVisible (field);

    setSelectedPad (0);
    startTimerHz (10);
}

PadControlArea::~PadControlArea()
{
    stopTimer();
}

std::array<PadControlArea::PadField*, 24> PadControlArea::allFields()
{
    return { reverseBtn.get(), delayShiftBtn.get(), sampleBtn.get(), rootBtn.get(),
             detuneBtn.get(), widthBtn.get(), volBtn.get(), panBtn.get(),
             sampleStartBtn.get(), sampleEndBtn.get(), loopStartBtn.get(), loopEndBtn.get(),
             pogoKnob.get(), pogoValueBtn.get(), routeBtn.get(), voicesBtn.get(),
             attackBtn.get(), attackCurveBtn.get(), decayBtn.get(), decayCurveBtn.get(),
             sustainBtn.get(), sustainCurveBtn.get(), releaseBtn.get(), releaseCurveBtn.get() };
}

void PadControlArea::timerCallback()
{
    refreshSampleState();
    repaint();
}

void PadControlArea::refreshSampleState()
{
    const int layer = selectedPad < 6 ? selectedPad : 0;
    const auto preview = proc.getWaveformPreview (layer);
    const juce::String name = selectedPad < 6 ? proc.getSampleName (layer) : juce::String();
    const juce::int64 samples = preview.loaded ? preview.sourceSamples : 0;

    sampleBtn->setExternalValues (name, samples);
    sampleStartBtn->setExternalValues (name, samples);
    sampleEndBtn->setExternalValues (name, samples);
    loopStartBtn->setExternalValues (name, samples);
    loopEndBtn->setExternalValues (name, samples);
}

void PadControlArea::setSelectedPad (int padIndex)
{
    selectedPad = juce::jlimit (0, 6, padIndex);
    const int layer = selectedPad < 6 ? selectedPad : 0;
    const bool enabled = selectedPad < 6;

    for (auto* field : allFields())
    {
        field->setLayer (layer);
        field->setEnabled (enabled);
    }

    refreshSampleState();
    repaint();
}

//==============================================================================
void PadControlArea::paint (juce::Graphics& g)
{
    // First paint may happen before any timer tick (headless snapshots):
    // make sure the Sample field knows the pad's sample name and length.
    if (! sampleStateRefreshed)
    {
        refreshSampleState();
        sampleStateRefreshed = true;
    }

    const float scale = (float) getWidth() / kDesignWidth;
    if (scale <= 0.001f)
        return;

    const bool enabled = selectedPad < 6;

    struct Label
    {
        float x, baseline;
        const char* text;
        bool small;
        bool centred;
    };

    static const Label labels[] {
        { 15.0f,  222.0f, "Reverse",        false, false },
        { 15.0f,  264.0f, "Delay Shift",    true,  false },
        { 85.0f,  222.0f, "Sample",         false, false },
        { 85.0f,  264.0f, "Root",           false, false },
        { 149.0f, 264.0f, "Detune",         false, false },
        { 215.0f, 264.0f, "Width",          false, false },
        { 286.0f, 222.0f, "Vol",            false, false },
        { 286.0f, 264.0f, "Pan",            false, false },
        { 362.0f, 222.0f, "Sample Start",   false, false },
        { 362.0f, 264.0f, "Sample End",     false, false },
        { 460.0f, 222.0f, "Loop Start",     false, false },
        { 460.0f, 264.0f, "Loop End",       false, false },
        { 593.0f, 222.0f, "Pogo",           false, true  },
        { 642.0f, 222.0f, "Mixer / Insert", false, false },
        { 642.0f, 264.0f, "Voices",         false, false },
        { 752.0f, 222.0f, "Attack",         false, false },
        { 752.0f, 264.0f, "Curve",          false, false },
        { 838.0f, 222.0f, "Decay",          false, false },
        { 838.0f, 264.0f, "Curve",          false, false },
        { 924.0f, 222.0f, "Sustain",        false, false },
        { 924.0f, 264.0f, "Curve",          false, false },
        { 1010.0f, 222.0f, "Release",       false, false },
        { 1010.0f, 264.0f, "Curve",          false, false }
    };

    for (const auto& label : labels)
    {
        g.setColour (enabled ? kText : kDisabledText);
        g.setFont ((label.small ? labelFontSm() : labelFont())
                       .withPointHeight ((label.small ? 11.5f : 12.0f) * scale));
        // Local origin of this component sits at design y = 210.
        g.drawSingleLineText (label.text,
                              juce::roundToInt (label.x * scale),
                              juce::roundToInt ((label.baseline - 210.0f) * scale),
                              label.centred ? juce::Justification::horizontallyCentred
                                            : juce::Justification::left);
    }
}

void PadControlArea::resized()
{
    const float scale = (float) getWidth() / kDesignWidth;
    if (scale <= 0.001f)
        return;

    // The area's local origin sits at design (0, 210); every field is placed
    // from the SVG coordinate table.
    auto place = [scale] (PadField* field, float x, float y, float w, float h)
    {
        field->setBounds (juce::Rectangle<int> (juce::roundToInt (x * scale),
                                                juce::roundToInt ((y - 210.0f) * scale),
                                                juce::roundToInt (w * scale),
                                                juce::roundToInt (h * scale)));
    };

    place (reverseBtn.get(),     15.0f, 228.0f,  62.0f, 19.0f);
    place (delayShiftBtn.get(),  15.0f, 270.0f,  62.0f, 19.0f);
    place (sampleBtn.get(),      85.0f, 228.0f, 191.0f, 19.0f); // 161 button + icon
    place (rootBtn.get(),        85.0f, 270.0f,  58.0f, 19.0f);
    place (detuneBtn.get(),     149.0f, 270.0f,  60.0f, 19.0f);
    place (widthBtn.get(),      215.0f, 270.0f,  60.0f, 19.0f);
    place (volBtn.get(),        286.0f, 228.0f,  66.0f, 19.0f);
    place (panBtn.get(),        286.0f, 270.0f,  66.0f, 19.0f);
    place (sampleStartBtn.get(),362.0f, 228.0f,  88.0f, 19.0f);
    place (sampleEndBtn.get(),  362.0f, 270.0f,  88.0f, 19.0f);
    place (loopStartBtn.get(),  460.0f, 228.0f,  84.0f, 19.0f);
    place (loopEndBtn.get(),    460.0f, 270.0f,  84.0f, 19.0f);
    place (pogoKnob.get(),       569.0f, 225.0f,  48.0f, 44.0f);
    place (pogoValueBtn.get(),  558.0f, 270.0f,  70.0f, 19.0f);
    place (routeBtn.get(),      642.0f, 228.0f,  96.0f, 19.0f);
    place (voicesBtn.get(),     642.0f, 270.0f,  96.0f, 19.0f);
    place (attackBtn.get(),     752.0f, 228.0f,  78.0f, 19.0f);
    place (attackCurveBtn.get(),752.0f, 270.0f,  78.0f, 19.0f);
    place (decayBtn.get(),      838.0f, 228.0f,  78.0f, 19.0f);
    place (decayCurveBtn.get(), 838.0f, 270.0f,  78.0f, 19.0f);
    place (sustainBtn.get(),    924.0f, 228.0f,  78.0f, 19.0f);
    place (sustainCurveBtn.get(),924.0f, 270.0f, 78.0f, 19.0f);
    place (releaseBtn.get(),   1010.0f, 228.0f,  78.0f, 19.0f);
    place (releaseCurveBtn.get(),1010.0f, 270.0f, 78.0f, 19.0f);
}

//==============================================================================
void PadControlArea::promptSampleLoad()
{
    if (selectedPad >= 6)
        return;

    const int targetLayer = selectedPad;
    fileChooser = std::make_shared<juce::FileChooser> (
        "Load sample for Pad " + juce::String (targetLayer + 1),
        juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.opus;*.aac;*.m4a;*.mp4;*.3gp");

    juce::Component::SafePointer<PadControlArea> safeThis (this);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis, targetLayer, chooser = fileChooser] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr)
                return;
            const auto file = fc.getResult();
            if (file.existsAsFile())
            {
                juce::String error;
                if (! safeThis->proc.loadSampleFile (targetLayer, file, error))
                    juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon,
                                                            "Sample load failed", error);
                safeThis->refreshSampleState();
                if (safeThis->onSampleStateChanged)
                    safeThis->onSampleStateChanged();
            }
        });
}

bool PadControlArea::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (selectedPad >= 6 || files.isEmpty())
        return false;
    static const char* extensions[] = { ".wav", ".aif", ".aiff", ".flac", ".ogg",
                                        ".mp3", ".opus", ".aac", ".m4a", ".mp4", ".3gp" };
    for (auto* e : extensions)
        if (files[0].endsWithIgnoreCase (e))
            return true;
    return false;
}

void PadControlArea::filesDropped (const juce::StringArray& files, int, int)
{
    if (selectedPad >= 6 || files.isEmpty())
        return;

    const auto file = juce::File (files[0]);
    if (! file.existsAsFile())
        return;

    juce::String error;
    if (! proc.loadSampleFile (selectedPad, file, error))
        juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon,
                                                "Sample load failed", error);
    refreshSampleState();
    if (onSampleStateChanged)
        onSampleStateChanged();
}
