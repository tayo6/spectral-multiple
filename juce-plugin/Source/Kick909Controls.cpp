#include "Kick909Controls.h"

namespace
{
    // Tile anatomy in SVG units: label row, dark value window, curve sub-row.
    constexpr float tileLabelH = 10.5f;
    constexpr float tileValueH = 23.0f;
    constexpr float tileCurveH = 10.5f;
    constexpr float tileTotalH = tileLabelH + tileValueH + tileCurveH; // 44

    /** juce::Rectangle has no scaled() member - scale the SVG rect manually. */
    juce::Rectangle<float> scaleRect (juce::Rectangle<float> r, float s) noexcept
    {
        return { r.getX() * s, r.getY() * s, r.getWidth() * s, r.getHeight() * s };
    }
}

//==============================================================================
KickParamTile::KickParamTile (const Config& config)
    : cfg (config)
{
    setTooltip (cfg.tooltip);
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void KickParamTile::bind (std::function<float()> valueReader,
                          std::function<void (float)> valueWriter,
                          std::function<juce::String()> curveText,
                          std::function<void()> curveCycle)
{
    reader = std::move (valueReader);
    writer = std::move (valueWriter);
    curveReader = std::move (curveText);
    curveCycler = std::move (curveCycle);
    repaint();
}

float KickParamTile::value() const
{
    return reader ? reader() : cfg.defaultValue;
}

void KickParamTile::commit (float plain)
{
    if (! writer)
        return;

    const auto clamped = cfg.range.getRange().clipValue (plain);
    if (std::abs (clamped - value()) > 1.0e-9f)
    {
        if (dragging)
        {
            writer (clamped);
        }
        else
        {
            if (gestureBegin) gestureBegin();
            writer (clamped);
            if (gestureEnd) gestureEnd();
        }
    }

    repaint();
}

bool KickParamTile::hitCurveRow (juce::Point<int> pos) const
{
    if (! cfg.curveRow || ! curveCycler)
        return false;

    const float scale = (float) getHeight() / tileTotalH;
    return (float) pos.y > (tileLabelH + tileValueH) * scale;
}

void KickParamTile::paint (juce::Graphics& g)
{
    const float scale = (float) getHeight() / tileTotalH;
    const auto b = getLocalBounds().toFloat();

    // Label row
    g.setColour (k909::labelInk);
    g.setFont (k909::labelFont (scale));
    g.drawText (cfg.label, b.withHeight (tileLabelH * scale), juce::Justification::centredLeft);

    // Dark value window
    const auto valueBox = b.withY (tileLabelH * scale)
                           .withHeight (cfg.curveRow ? tileValueH * scale
                                                     : (tileValueH + tileCurveH) * scale)
                           .reduced (0.0f, 0.5f * scale);
    k909::drawValueWindow (g, valueBox, scale);

    const float v = value();
    g.setColour (cfg.valueColour);
    g.setFont (k909::valueFont (scale));
    g.drawText (cfg.format ? cfg.format (v) : juce::String (v, 3),
                valueBox.reduced (5.0f * scale, 0.0f).withTrimmedRight (5.0f * scale),
                juce::Justification::centredLeft);

    // Optional Curve sub-row (ADSR tiles)
    if (cfg.curveRow)
    {
        const auto curveBox = b.withY ((tileLabelH + tileValueH) * scale)
                               .withHeight (tileCurveH * scale);
        g.setColour (k909::subLabelInk);
        g.setFont (k909::subFont (scale));
        g.drawText (curveReader ? curveReader() : juce::String(),
                    curveBox.withTrimmedLeft (2.0f * scale), juce::Justification::centredLeft);
    }
}

void KickParamTile::resized() {}

void KickParamTile::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;

    if (hitCurveRow (e.getPosition()))
    {
        if (curveCycler)
            curveCycler();
        return;
    }

    dragStartValue = value();
    dragging = true;
    if (gestureBegin)
        gestureBegin();
}

void KickParamTile::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;

    const float speed = e.mods.isShiftDown() ? 500.0f : 130.0f;
    const float delta = (float) (e.getMouseDownY() - e.y) / speed;
    commit (dragStartValue + delta * (cfg.range.getRange().getLength()));
}

void KickParamTile::mouseUp (const juce::MouseEvent&)
{
    if (dragging && gestureEnd)
        gestureEnd();
    dragging = false;
}

void KickParamTile::mouseDoubleClick (const juce::MouseEvent&)
{
    commit (cfg.defaultValue);
}

void KickParamTile::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const float interval = cfg.integer ? cfg.range.interval
                                       : cfg.range.getRange().getLength() * 0.01f;
    const float step = e.mods.isShiftDown() ? interval : interval * 4.0f;
    commit (value() + (wheel.deltaY > 0.0f ? step : -step));
}

//==============================================================================
KickToggleTile::KickToggleTile (const Config& config)
    : cfg (config)
{
    setTooltip (cfg.tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void KickToggleTile::bind (std::function<bool()> valueReader,
                           std::function<void (bool)> valueWriter)
{
    reader = std::move (valueReader);
    writer = std::move (valueWriter);
    repaint();
}

bool KickToggleTile::isOn() const
{
    return reader ? reader() : false;
}

void KickToggleTile::paint (juce::Graphics& g)
{
    const float scale = (float) getHeight() / tileTotalH;
    const auto b = getLocalBounds().toFloat();
    const bool on = isOn();

    g.setColour (k909::labelInk);
    g.setFont (k909::labelFont (scale));
    g.drawText (cfg.label, b.withHeight (tileLabelH * scale), juce::Justification::centredLeft);

    const auto buttonBox = b.withY (tileLabelH * scale)
                            .withHeight ((tileValueH + tileCurveH) * scale)
                            .reduced (0.0f, 1.0f * scale);

    g.setColour (on ? k909::btnActive : k909::btnMuted);
    g.fillRoundedRectangle (buttonBox, 2.5f * scale);
    g.setColour (on ? juce::Colour (0xff4a4d52) : juce::Colour (0xff43464b));
    g.drawRoundedRectangle (buttonBox, 2.5f * scale, 1.0f * scale);

    g.setColour (on ? k909::titleInk : juce::Colour (0xffe2e5e8));
    g.setFont (k909::btnFont (scale));
    g.drawText (on ? cfg.onText : cfg.offText, buttonBox, juce::Justification::centred);
}

void KickToggleTile::mouseDown (const juce::MouseEvent&)
{
    if (writer)
        writer (! isOn());
    repaint();
}

void KickToggleTile::mouseUp (const juce::MouseEvent&)
{
    repaint();
}

//==============================================================================
KickKnobTile::KickKnobTile (juce::String labelText, juce::String tooltip)
    : label (std::move (labelText))
{
    setTooltip (std::move (tooltip));
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void KickKnobTile::bind (std::function<float()> valueReader,
                         std::function<void (float)> valueWriter)
{
    reader = std::move (valueReader);
    writer = std::move (valueWriter);
    repaint();
}

void KickKnobTile::commit (float plain)
{
    if (! writer)
        return;

    const float clamped = juce::jlimit (-1.0f, 1.0f, plain);
    if (std::abs (clamped - (reader ? reader() : 0.0f)) > 1.0e-6f)
    {
        if (dragging)
        {
            writer (clamped);
        }
        else
        {
            if (gestureBegin) gestureBegin();
            writer (clamped);
            if (gestureEnd) gestureEnd();
        }
    }

    repaint();
}

void KickKnobTile::paint (juce::Graphics& g)
{
    const float scale = (float) getHeight() / (tileLabelH + tileValueH + tileCurveH);
    const auto b = getLocalBounds().toFloat();

    g.setColour (k909::labelInk);
    g.setFont (k909::labelFont (scale));
    g.drawText (label, b.withHeight (tileLabelH * scale), juce::Justification::centredLeft);

    const float v = reader ? reader() : 0.0f;
    const float norm = juce::jlimit (0.0f, 1.0f, (v + 1.0f) * 0.5f);

    const float knobSize = juce::jmin ((tileValueH + tileCurveH) * scale,
                                       (float) getWidth() * 0.72f);
    auto knobArea = b.withY (tileLabelH * scale).withHeight ((tileValueH + tileCurveH) * scale);
    const auto circle = juce::Rectangle<float> (knobArea.getCentreX() - knobSize * 0.5f,
                                                knobArea.getCentreY() - knobSize * 0.5f,
                                                knobSize, knobSize);

    // Dial face + rim
    g.setColour (k909::valueBox);
    g.fillEllipse (circle);
    g.setColour (k909::valueBoxEdge);
    g.drawEllipse (circle, 1.0f * scale);

    // Indicator line from the centre to the value angle (-135 .. +135 deg)
    const float angle = juce::degreesToRadians (135.0f - norm * 270.0f);
    const float r = knobSize * 0.5f - 2.5f * scale;
    g.setColour (k909::waveTrace);
    g.drawLine (circle.getCentreX(), circle.getCentreY(),
                circle.getCentreX() + std::sin (angle) * r,
                circle.getCentreY() - std::cos (angle) * r,
                2.0f * scale);
}

void KickKnobTile::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;

    dragStartValue = reader ? reader() : 0.0f;
    dragStartX = (float) e.x;
    dragStartY = (float) e.y;
    dragging = true;
    if (gestureBegin)
        gestureBegin();
}

void KickKnobTile::mouseDrag (const juce::MouseEvent& e)
{
    const float speed = e.mods.isShiftDown() ? 600.0f : 150.0f;
    const float delta = ((float) (dragStartY - e.y) + (float) (e.x - dragStartX)) / speed;
    commit (dragStartValue + delta * 2.0f);
}

void KickKnobTile::mouseUp (const juce::MouseEvent&)
{
    if (dragging && gestureEnd)
        gestureEnd();
    dragging = false;
}

void KickKnobTile::mouseDoubleClick (const juce::MouseEvent&)
{
    commit (0.0f);
}

void KickKnobTile::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
    commit ((reader ? reader() : 0.0f) + (wheel.deltaY > 0.0f ? step : -step));
}

//==============================================================================
KickSampleTile::KickSampleTile()
{
    setTooltip ("Click to load an audio sample; right-click for options; drop a file here");
}

void KickSampleTile::setText (juce::String text, bool missing, bool loaded)
{
    if (displayText == text && missingFile == missing && hasSample == loaded)
        return;

    displayText = std::move (text);
    missingFile = missing;
    hasSample = loaded;
    repaint();
}

void KickSampleTile::paint (juce::Graphics& g)
{
    const float scale = (float) getHeight() / (tileLabelH + tileValueH + tileCurveH);
    const auto b = getLocalBounds().toFloat();

    g.setColour (k909::labelInk);
    g.setFont (k909::labelFont (scale));
    g.drawText ("Sample", b.withHeight (tileLabelH * scale), juce::Justification::centredLeft);

    const auto valueBox = b.withY (tileLabelH * scale)
                           .withHeight ((tileValueH + tileCurveH) * scale)
                           .reduced (0.0f, 0.5f * scale);
    k909::drawValueWindow (g, valueBox, scale);

    if (isHover)
    {
        g.setColour (juce::Colour (0x22ffffff));
        g.fillRoundedRectangle (valueBox, 2.5f * scale);
    }

    g.setFont (k909::valueFont (scale));
    if (missingFile)
    {
        g.setColour (juce::Colour (0xffe8a13c));
        g.drawText ("Missing: " + displayText, valueBox.reduced (4.0f * scale, 0.0f),
                    juce::Justification::centredLeft);
    }
    else if (hasSample)
    {
        g.setColour (k909::valueInk);
        g.drawText (displayText, valueBox.reduced (5.0f * scale, 0.0f).withTrimmedRight (5.0f * scale),
                    juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (k909::valueDim);
        g.drawText ("Click to load a sample", valueBox.reduced (5.0f * scale, 0.0f),
                    juce::Justification::centredLeft);
    }
}

void KickSampleTile::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Browse for a sample...");
        menu.addItem (2, "Clear this pad", hasSample);
        menu.addSeparator();
        menu.addItem (3, "Toggle reverse");
        menu.addItem (4, "Toggle polarity");

        juce::Component::SafePointer<KickSampleTile> safeThis (this);
        menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int result)
            {
                if (safeThis == nullptr)
                    return;
                if (result == 1 && safeThis->onBrowse) safeThis->onBrowse();
                if (result == 2 && safeThis->onClear) safeThis->onClear();
                if (result == 3 && safeThis->onToggleReverse) safeThis->onToggleReverse();
                if (result == 4 && safeThis->onTogglePolarity) safeThis->onTogglePolarity();
            });
        return;
    }

    if (onBrowse)
        onBrowse();
}

bool KickSampleTile::isInterestedInFileDrag (const juce::StringArray& files)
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

void KickSampleTile::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() == 1 && onFileDropped)
        onFileDropped (juce::File (files[0]));
}

//==============================================================================
KickMeterTile::KickMeterTile()
{
    setTooltip ("Live master output level (peak)");
}

void KickMeterTile::bind (std::function<float()> levelReader)
{
    reader = std::move (levelReader);
}

void KickMeterTile::paint (juce::Graphics& g)
{
    const float scale = (float) getHeight() / (tileLabelH + tileValueH + tileCurveH);
    const auto b = getLocalBounds().toFloat();

    g.setColour (k909::labelInk);
    g.setFont (k909::labelFont (scale));
    g.drawText ("Out", b.withHeight (tileLabelH * scale), juce::Justification::centredLeft);

    const auto valueBox = b.withY (tileLabelH * scale)
                           .withHeight ((tileValueH + tileCurveH) * scale)
                           .reduced (0.0f, 0.5f * scale);
    k909::drawValueWindow (g, valueBox, scale);

    const float level = reader ? juce::jlimit (0.0f, 1.0f, reader()) : 0.0f;
    const float db = juce::Decibels::gainToDecibels (level, -60.0f);

    g.setColour (k909::valueInk);
    g.setFont (k909::valueFont (scale));
    g.drawText (juce::String (db, 1) + " dB", valueBox.reduced (5.0f * scale, 0.0f).withTrimmedRight (5.0f * scale),
                juce::Justification::centredLeft);

    // Thin level strip along the bottom of the window
    const auto strip = valueBox.withTrimmedTop (valueBox.getHeight() - 4.0f * scale)
                             .reduced (3.0f * scale, 1.0f * scale);
    g.setColour (juce::Colour (0x59262a2e));
    g.fillRect (strip);
    g.setColour (level > 0.99f ? juce::Colour (0xffe05d44) : k909::waveTrace);
    g.fillRect (strip.withWidth (strip.getWidth() * level));
}

//==============================================================================
void KickPadBar::setSelected (int layerIndex)
{
    selected = juce::jlimit (0, numPads - 1, layerIndex);
    repaint();
}

void KickPadBar::setMasterOverlay (bool active)
{
    masterActive = active;
    repaint();
}

void KickPadBar::setLoadedMask (int mask)
{
    loadedMask = mask;
    repaint();
}

int KickPadBar::eventPosToPart (juce::Point<int> local) const
{
    const float scale = getWidth() / k909::canvasW;
    for (int i = 0; i < numPads; ++i)
    {
        const auto box = scaleRect ({ k909::padFirstX + (float) i * (k909::padW + k909::padGap),
                                       k909::padY, k909::padW, k909::padH },
                                     scale);
        if (box.contains (local.toFloat()))
            return i;
    }

    const auto masterBox = scaleRect ({ k909::masterX, k909::padY, 30.0f, k909::padH }, scale);
    if (masterBox.contains (local.toFloat()))
        return -1;

    return -2;
}

void KickPadBar::updateHover (int part)
{
    const int newPad = part >= 0 ? part : -1;
    const bool newMaster = part == -1;
    if (newPad != hoverPad || newMaster != hoverMaster)
    {
        hoverPad = newPad;
        hoverMaster = newMaster;
        repaint();
    }
}

void KickPadBar::paint (juce::Graphics& g)
{
    const float scale = getWidth() / k909::canvasW;

    for (int i = 0; i < numPads; ++i)
    {
        const bool active = (i == selected);
        const bool loaded = (loadedMask & (1 << i)) != 0;
        auto box = scaleRect ({ k909::padFirstX + (float) i * (k909::padW + k909::padGap),
                                 k909::padY, k909::padW, k909::padH },
                               scale);

        if (! active)
        {
            g.setColour (hoverPad == i ? k909::pillMuted.brighter (0.12f) : k909::pillMuted);
            g.fillRoundedRectangle (box, box.getHeight() * 0.5f);

            // Sample-loaded indicator dot
            const float dotR = 2.2f * scale;
            g.setColour (loaded ? juce::Colour (0xffd9dcdf) : juce::Colour (0xff6a6d70));
            g.fillEllipse (box.getRight() - 8.0f * scale - dotR,
                           box.getCentreY() - dotR, dotR * 2.0f, dotR * 2.0f);

            g.setColour (juce::Colour (0xfff4f5f6));
            g.setFont (k909::padFont (scale));
            g.drawText ("PAD " + juce::String (i + 1),
                        box.withTrimmedRight (12.0f * scale), juce::Justification::centred);
        }
        else
        {
            // Active pad: plain text, no pill (per the SVG)
            g.setColour (k909::titleInk);
            g.setFont (k909::padFont (scale));
            g.drawText ("PAD " + juce::String (i + 1), box, juce::Justification::centred);
            g.drawHorizontalLine (juce::roundToInt (box.getBottom() - 1.5f * scale),
                                  box.getX() + 8.0f * scale, box.getRight() - 8.0f * scale);
        }
    }

    // Master overlay dot + label
    auto mBox = scaleRect ({ k909::masterX, k909::padY, 30.0f, k909::padH }, scale);
    const float dotR = 3.0f * scale;
    g.setColour (masterActive ? k909::accent : k909::pillMuted);
    g.fillEllipse (mBox.getX() + 1.0f * scale, mBox.getCentreY() - dotR, dotR * 2.0f, dotR * 2.0f);

    g.setColour (hoverMaster ? k909::titleInk : k909::titleInk.withAlpha (0.85f));
    g.setFont (k909::padFont (scale));
    g.drawText ("M", mBox.withTrimmedLeft (2.0f * scale + dotR * 2.0f), juce::Justification::centredLeft);
}

void KickPadBar::mouseDown (const juce::MouseEvent& e)
{
    const int part = eventPosToPart (e.getPosition());
    if (part >= 0)
    {
        if (onPadSelected)
            onPadSelected (part);
        return;
    }

    if (part == -1 && onMasterToggled)
        onMasterToggled();
}

//==============================================================================
KickHeaderIcon::KickHeaderIcon (Kind kind_, juce::String tooltip)
    : juce::Button ("Icon"), kind (kind_)
{
    setTooltip (std::move (tooltip));
    setClickingTogglesState (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void KickHeaderIcon::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto circle = getLocalBounds().toFloat().reduced (1.0f);
    const bool active = getToggleState();

    g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.45f : 0.28f));
    g.fillEllipse (circle);

    drawGlyph (g, circle, active);

    g.setColour (active ? k909::accent
                        : (highlighted ? juce::Colour (0xff3d4247) : juce::Colour (0xff5d646b)));
    g.drawEllipse (circle, down ? 2.0f : 1.3f);
}

void KickHeaderIcon::drawGlyph (juce::Graphics& g, juce::Rectangle<float> circle, bool active)
{
    const auto ink = active ? k909::accent : juce::Colour (0xff2f3439);
    g.setColour (ink);

    const float cx = circle.getCentreX();
    const float cy = circle.getCentreY();
    const float r = circle.getWidth() * 0.5f;

    if (kind == Kind::Power)
    {
        // Classic standby symbol: open ring + vertical stroke
        const float strokeW = juce::jmax (1.4f, r * 0.16f);
        auto ring = circle.reduced (r * 0.22f);
        juce::Path arc;
        arc.addCentredArc (cx, cy, ring.getWidth() * 0.5f, ring.getHeight() * 0.5f,
                           0.0f, juce::degreesToRadians (50.0f),
                           juce::degreesToRadians (310.0f), true);
        g.strokePath (arc, juce::PathStrokeType (strokeW));
        g.drawLine (cx, cy - r * 0.78f, cx, cy - r * 0.10f, strokeW);
    }
    else if (kind == Kind::Maximise)
    {
        // Circular-arrows restore/maximise glyph
        const float ir = r * 0.52f;
        juce::Path loop;
        loop.addCentredArc (cx, cy, ir, ir, 0.0f,
                            juce::degreesToRadians (110.0f),
                            juce::degreesToRadians (430.0f), true);
        g.strokePath (loop, juce::PathStrokeType (juce::jmax (1.3f, r * 0.14f)));

        // Arrow head on the arc at the top-left
        const float ang = juce::degreesToRadians (110.0f);
        const float hx = cx + std::cos (ang) * ir;
        const float hy = cy - std::sin (ang) * ir;
        const float s = r * 0.30f;
        juce::Path head;
        head.startNewSubPath (hx - s * 0.5f, hy - s * 0.72f);
        head.lineTo (hx + s * 0.62f, hy + s * 0.10f);
        head.lineTo (hx - s * 0.62f, hy + s * 0.52f);
        head.closeSubPath();
        g.fillPath (head);
    }
    else
    {
        // Floppy-disk "view / snapshot" glyph
        auto body = circle.reduced (r * 0.34f);
        g.fillRoundedRectangle (body, r * 0.14f);

        // Shutter
        auto shutter = body.removeFromTop (body.getHeight() * 0.42f)
                            .withSizeKeepingCentre (body.getWidth() * 0.44f, body.getHeight() * 0.62f);
        g.setColour (juce::Colour (0xffBCBFC2));
        g.fillRect (shutter);

        // Label strip
        g.setColour (juce::Colour (0xffBCBFC2));
        g.fillRect (body.withSizeKeepingCentre (body.getWidth() * 0.68f, body.getHeight() * 0.34f));
    }
}

//==============================================================================
void KickZoomRail::setZoom (float zoomFactor)
{
    zoom = juce::jlimit (1.0f, 32.0f, zoomFactor);
    repaint();
}

void KickZoomRail::commitFromY (float y)
{
    // Top of the track = zoomed out (1x), bottom = zoomed in (32x).
    const float norm = juce::jlimit (0.0f, 1.0f, y / (float) getHeight());
    const float next = 1.0f * std::pow (32.0f, norm);
    setZoom (next);
    if (onZoomChanged)
        onZoomChanged (zoom);
}

void KickZoomRail::paint (juce::Graphics& g)
{
    const float scale = (float) getWidth() / k909::railW;
    const auto b = getLocalBounds().toFloat().reduced (4.0f * scale, 0.0f);

    // Track
    const auto track = b.withSizeKeepingCentre (4.0f * scale, getHeight() - 14.0f * scale);
    g.setColour (juce::Colour (0xff8a8d90));
    g.fillRoundedRectangle (track, 2.0f * scale);

    // Triangle handle at the current zoom position
    const float norm = std::log (zoom) / std::log (32.0f);
    const float cy = track.getY() + norm * track.getHeight();
    const float s = 7.0f * scale;
    juce::Path tri;
    tri.addTriangle (track.getCentreX() - s, cy,
                     track.getCentreX() + s, cy - s * 0.85f,
                     track.getCentreX() + s, cy + s * 0.85f);
    g.setColour (k909::handleGrey);
    g.fillPath (tri);

    // Zoom factor caption under the rail
    g.setColour (juce::Colour (0xff3d4247));
    g.setFont (k909::rulerFont (scale * 1.4f));
    g.drawText (juce::String (zoom, zoom < 10.0f ? 1 : 0) + "x",
                getLocalBounds().toFloat().withTrimmedTop (getHeight() - 12.0f * scale),
                juce::Justification::centred);
}

void KickZoomRail::mouseDown (const juce::MouseEvent& e)
{
    commitFromY ((float) e.y);
}

void KickZoomRail::mouseDrag (const juce::MouseEvent& e)
{
    commitFromY ((float) e.y);
}

void KickZoomRail::mouseDoubleClick (const juce::MouseEvent&)
{
    setZoom (1.0f);
    if (onZoomChanged)
        onZoomChanged (zoom);
}

//==============================================================================
void KickChannelBar::setSelected (int index)
{
    selected = juce::jlimit (-1, numButtons - 1, index);
    repaint();
}

void KickChannelBar::paint (juce::Graphics& g)
{
    const float scale = (float) getWidth() / k909::railW;
    static const char* labels[numButtons] = { "B", "M", "L", "R" };

    auto b = getLocalBounds().toFloat();
    for (int i = 0; i < numButtons; ++i)
    {
        const auto box = b.removeFromTop (k909::chanBtnH * scale);
        const bool on = (i == selected);

        g.setColour (on ? k909::btnActive : k909::btnMuted);
        g.fillRoundedRectangle (box.reduced (1.0f * scale), 2.5f * scale);
        g.setColour (on ? juce::Colour (0xff4a4d52) : juce::Colour (0xff43464b));
        g.drawRoundedRectangle (box.reduced (1.0f * scale), 2.5f * scale, 1.0f * scale);

        g.setColour (on ? k909::titleInk : juce::Colour (0xffe2e5e8));
        g.setFont (k909::btnFont (scale));
        g.drawText (labels[i], box, juce::Justification::centred);

        b.removeFromTop (k909::chanBtnGap * scale);
    }
}

void KickChannelBar::mouseDown (const juce::MouseEvent& e)
{
    const float scale = (float) getWidth() / k909::railW;
    const float step = (k909::chanBtnH + k909::chanBtnGap) * scale;
    const int index = (int) ((float) e.y / step);

    if (juce::isPositiveAndBelow (index, numButtons))
    {
        selected = index;
        if (onChannelSelected)
            onChannelSelected (index);
        repaint();
    }
}
