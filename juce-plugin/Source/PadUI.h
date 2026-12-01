#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Single source of truth for the pad UI design (Docs/pad-ui-design.svg).

    The editor renders a fixed 1100 x 302 design canvas that is uniformly
    scaled inside whatever rectangle the host provides. Every constant in
    this file mirrors an exact value from the SVG reference so the JUCE
    painting reproduces the design pixel-for-pixel at 1:1 scale.
*/
namespace padui
{
//==============================================================================
// Canvas
//==============================================================================
inline constexpr float kDesignWidth  = 1100.0f;
inline constexpr float kDesignHeight = 302.0f;

//==============================================================================
// Colours (exact SVG values)
//==============================================================================
inline const juce::Colour kFrame            { 0xff525252 }; // outer device frame
inline const juce::Colour kHeaderStrip      { 0xffBCBFC2 }; // top header strip
inline const juce::Colour kBody             { 0xffA4A4A4 }; // main body / active tab
inline const juce::Colour kTabPill          { 0xff8F9294 }; // inactive pad tab pill
inline const juce::Colour kDotGrey          { 0xff646668 }; // inactive tab dot
inline const juce::Colour kDotOrange        { 0xffF7A41D }; // master tab / loaded dot
inline const juce::Colour kPowerDot         { 0xffF7A41D }; // header power circle
inline const juce::Colour kPowerDotStroke   { 0xff3E3E3E };

inline const juce::Colour kText             { 0xff1A1A1A }; // titles, labels, values
inline const juce::Colour kTextSecondary    { 0xff5E5E5E }; // channel button text
inline const juce::Colour kRulerText        { 0xff808080 }; // ruler labels

inline const juce::Colour kDisplayBg        { 0xff242924 }; // waveform display fill
inline const juce::Colour kDisplayStroke    { 0xff4D4D4D };
inline const juce::Colour kCentreLine       { 0xff585858 };
inline const juce::Colour kTickMajor        { 0xff626262 };
inline const juce::Colour kTickMinor        { 0xff545454 };
inline const juce::Colour kWaveStroke       { 0xffF8A61C }; // orange waveform trace
inline const juce::Colour kFlagFill         { 0xff9E9E9E }; // sample start/end flags
inline const juce::Colour kFlagStroke       { 0xff363636 };
inline const juce::Colour kLoopFlagFill     { 0xffF7A41D }; // loop point flags

inline const juce::Colour kBtnActiveFill    { 0xffBDBDBD }; // .btn-active
inline const juce::Colour kBtnActiveStroke  { 0xff555555 };
inline const juce::Colour kBtnMutedFill     { 0xff9D9D9D }; // .btn-muted
inline const juce::Colour kBtnMutedStroke   { 0xff585858 };
inline const juce::Colour kBtnChannelFill   { 0xffB4B4B4 }; // .btn-channel
inline const juce::Colour kBtnChannelStroke { 0xff5E5E5E };
inline const juce::Colour kTriangle         { 0xff8A8A8A }; // .tri-indicator
inline const juce::Colour kRootCyan         { 0xff52DFFF }; // root-note left segment

inline const juce::Colour kKnobFill         { 0xffBDBDBD }; // pogo dial
inline const juce::Colour kKnobStroke       { 0xff4A4A4A };
inline const juce::Colour kKnobArc          { 0xff5E5E5E };
inline const juce::Colour kKnobTick         { 0xffF7A41D };
inline const juce::Colour kKnobPointer      { 0xff1A1A1A };

inline const juce::Colour kSliderTrack      { 0xff1E1E1E }; // right toolbar fader
inline const juce::Colour kSliderHandleFill { 0xff9D9D9D };
inline const juce::Colour kSliderHandleStroke{ 0xff424242 };

inline const juce::Colour kIconCircleFill   { 0xffB2B2B2 }; // circular header icons
inline const juce::Colour kIconCircleStroke { 0xff363636 };
inline const juce::Colour kIconGlyph        { 0xff222222 };

inline const juce::Colour kDisabledText     { 0xff808080 }; // master-tab greying

//==============================================================================
// Fonts (SVG sizes; Segoe UI on Windows falls out of the default sans serif)
//==============================================================================
inline juce::Font titleFont()      { return { juce::Font::getDefaultSansSerifFontName(), 14.5f, juce::Font::bold }; }
inline juce::Font tabFont()        { return { juce::Font::getDefaultSansSerifFontName(), 13.0f,  juce::Font::plain }; }
inline juce::Font labelFont()      { return { juce::Font::getDefaultSansSerifFontName(), 12.0f,  juce::Font::plain }; }
inline juce::Font labelFontSm()    { return { juce::Font::getDefaultSansSerifFontName(), 11.5f,  juce::Font::plain }; }
inline juce::Font valueFont()      { return { juce::Font::getDefaultSansSerifFontName(), 12.0f,  juce::Font::plain }; }
inline juce::Font valueFontSm()    { return { juce::Font::getDefaultSansSerifFontName(), 11.5f,  juce::Font::plain }; }

//==============================================================================
// Geometry (design units on the 1100 x 302 canvas)
//==============================================================================
namespace header
{
    inline constexpr float kStripX = 4.0f,  kStripY = 4.0f;
    inline constexpr float kStripW = 1092.0f, kStripH = 34.0f;
    inline constexpr float kStripRadius = 5.0f;

    inline constexpr float kPowerX = 20.0f, kPowerY = 19.0f, kPowerR = 9.5f;
    inline constexpr float kTitleX = 38.0f, kTitleBaseline = 24.0f;

    inline constexpr float kTabY = 8.0f, kTabH = 21.0f, kTabW = 80.0f, kTabRadius = 4.5f;
    inline constexpr float kMasterTabW = 48.0f;
    inline constexpr float kTabTextBaseline = 23.0f;
    inline constexpr float kDotDx = 11.0f, kDotCy = 18.5f, kDotR = 3.3f;
    inline constexpr float kNotchTopY = 7.0f;   // seamless active-tab body bump

    // Pad 1 pill starts at x=558 in the SVG, but the active Pad 1 notch is at
    // 472 (its own slot); tabs are laid out from 472 with an 86 px pitch.
    inline constexpr float kFirstTabX = 472.0f;
    inline constexpr float kTabPitch   = 86.0f;
    inline constexpr float kMasterTabX = 988.0f;

    inline constexpr float kIcon1X = 1054.0f, kIcon2X = 1081.0f; // circle centres
    inline constexpr float kIconY  = 19.0f, kIconR = 8.5f;
} // namespace header

namespace display
{
    inline constexpr float kX = 15.0f, kY = 40.0f;
    inline constexpr float kW = 1042.0f;
    inline constexpr float kNormalH   = 164.0f;  // 40 .. 204
    inline constexpr float kMaximizedH = 249.0f; // 40 .. 289 (bottom controls hidden)

    inline constexpr float kRulerMajorTop = 20.0f; // offset above display bottom
    inline constexpr float kRulerLabelBaseline = 12.0f;
    inline constexpr float kRulerMinorTop = 7.0f;
    inline constexpr float kRulerLabelDx = 4.0f;

    inline constexpr float kFlagTop = 14.0f, kFlagMid = 22.0f, kFlagBottom = 30.0f;
    inline constexpr float kFlagW = 14.0f;

    inline constexpr float kToolbarX = 1065.0f;          // B/M/L/R buttons
    inline constexpr float kToolbarBtnW = 22.0f, kToolbarBtnH = 20.0f;
    inline constexpr float kSliderTrackX = 1066.0f;      // fader track centre line
    inline constexpr float kSliderTop = 48.0f, kSliderBottom = 112.0f;
    inline constexpr float kSliderHandleW = 16.0f, kSliderHandleH = 18.0f;

    /** Vertical offset of channel button i (B, M, L, R) from the display top. */
    inline constexpr float kChannelBtnOffset (int i) noexcept { return 74.0f + 23.0f * (float) i; }
} // namespace display

//==============================================================================
// Value formatting helpers
//==============================================================================

/** Note name for a semitone offset from C3 (design default "C3"). */
inline juce::String noteName (float semitonesFromC3)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int semis = juce::jlimit (-36, 36, juce::roundToInt (semitonesFromC3));
    const int octave = 3 + (semis >= 0 ? semis / 12 : (semis - 11) / 12);
    const int index = ((semis % 12) + 12) % 12;
    return juce::String (names[index]) + juce::String (octave);
}

/** Milliseconds like the SVG: "0.0 ms", "250 ms", "1.20 s". */
inline juce::String formatMs (float ms)
{
    if (ms >= 1000.0f)
        return juce::String (ms * 0.001f, 2) + " s";
    if (ms >= 100.0f)
        return juce::String (juce::roundToInt (ms)) + " ms";
    return juce::String (ms, 1) + " ms";
}

/** Gain (0..2 linear) shown as dB: "-6.0 dB" .. "+6.0 dB", "-inf dB". */
inline juce::String formatGainDb (float gain)
{
    if (gain < 1.0e-4f)
        return "-inf dB";
    const float db = juce::Decibels::gainToDecibels (gain, -120.0f);
    return juce::String (db, 1) + " dB";
}

/** Pan (-1..1) shown as "C", "L 50" or "R 35". */
inline juce::String formatPan (float pan)
{
    const int amount = juce::roundToInt (std::abs (pan) * 100.0f);
    if (amount == 0)
        return "C";
    return (pan < 0.0f ? "L " : "R ") + juce::String (amount);
}

/** Percent with one decimal ("0.0 %") or without ("100 %"). */
inline juce::String formatPercent (float v01, bool withDecimal)
{
    const float pct = v01 * 100.0f;
    return withDecimal ? juce::String (pct, 1) + " %"
                       : juce::String (juce::roundToInt (pct)) + " %";
}

/** Integer sample index with thousands grouping ("66 113" style avoided; plain). */
inline juce::String formatSampleIndex (double index) { return juce::String (juce::roundToInt (juce::jmax (0.0, index))); }

//==============================================================================
// Small drawing helpers shared by the pad components
//==============================================================================

/** Left-pointing value triangle (.tri-indicator) hugging a field's right edge. */
inline void drawValueTriangle (juce::Graphics& g, juce::Rectangle<float> field, float scale = 1.0f)
{
    const float tipX   = field.getRight() - 9.0f * scale;
    const float baseX  = field.getRight() - 2.0f * scale;
    const float cy     = field.getCentreY();
    const float halfH  = 4.5f * scale;

    juce::Path tri;
    tri.addTriangle (baseX, cy - halfH, tipX, cy, baseX, cy + halfH);
    g.setColour (kTriangle);
    g.fillPath (tri);
}

/** Small dark downward triangle used by the curve buttons. */
inline void drawCurveTriangle (juce::Graphics& g, juce::Rectangle<float> field, float scale = 1.0f)
{
    const float x = field.getRight() - 14.0f * scale, w = 8.0f * scale, h = 7.0f * scale;
    const float top = field.getY() + 6.0f * scale;
    juce::Path tri;
    tri.addTriangle (x, top, x + w, top, x + w * 0.5f, top + h);
    g.setColour (kText);
    g.fillPath (tri);
}

/** The four curve glyphs from the design: Log, Exp, Lin, S-Crv. */
enum class CurveShape { Log = 0, Exp, Lin, SCurve };

inline juce::String curveShapeName (CurveShape shape)
{
    switch (shape)
    {
        case CurveShape::Log:    return "Log";
        case CurveShape::Exp:    return "Exp";
        case CurveShape::Lin:    return "Lin";
        case CurveShape::SCurve: return "S-Crv";
        default:                 return {};
    }
}

inline void drawCurveGlyph (juce::Graphics& g, juce::Rectangle<float> field, CurveShape shape, float scale = 1.0f)
{
    const float x0 = field.getX() + 5.5f * scale;
    const float yTop = field.getY() + 5.0f * scale;
    const float yBot = field.getY() + 14.0f * scale;

    g.setColour (kText);
    const auto stroke = juce::PathStrokeType (1.4f * scale, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded);

    juce::Path p;
    switch (shape)
    {
        case CurveShape::Log: // M 758 284 C 759 276, 763 275, 769 275
            p.startNewSubPath (x0, yBot);
            p.cubicTo (x0 + 1.0f * scale, yBot - 8.0f * scale,
                       x0 + 5.0f * scale, yTop, x0 + 11.0f * scale, yTop);
            break;
        case CurveShape::Exp: // M 844 275 C 846 282, 850 284, 855 284
            p.startNewSubPath (x0, yTop);
            p.cubicTo (x0 + 2.0f * scale, yBot - 3.0f * scale,
                       x0 + 6.0f * scale, yBot, x0 + 11.0f * scale, yBot);
            break;
        case CurveShape::Lin: // line 930 276 -> 941 283
            p.startNewSubPath (x0, yTop + 1.0f * scale);
            p.lineTo (x0 + 11.0f * scale, yBot - 1.0f * scale);
            break;
        case CurveShape::SCurve: // M 1015 275 C 1020 275, 1021 284, 1026 284
        default:
            p.startNewSubPath (x0, yTop);
            p.cubicTo (x0 + 5.0f * scale, yTop,
                       x0 + 6.0f * scale, yBot, x0 + 11.0f * scale, yBot);
            break;
    }
    g.strokePath (p, stroke);
}

/** Circular hot-swap icon (circle + two rotation arrows) used beside Sample. */
inline void drawHotSwapIcon (juce::Graphics& g, juce::Point<float> centre, float scale = 1.0f)
{
    const float iconR = 8.5f * scale;
    g.setColour (kIconCircleFill);
    g.fillEllipse (juce::Rectangle<float> (iconR * 2.0f, iconR * 2.0f).withCentre (centre));
    g.setColour (kIconCircleStroke);
    g.drawEllipse (juce::Rectangle<float> (iconR * 2.0f, iconR * 2.0f).withCentre (centre), 1.3f * scale);

    const juce::Point<float> c0 = centre;
    const float s = scale;
    g.setColour (kIconGlyph);
    const auto stroke = juce::PathStrokeType (1.4f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // M -4.2 -1.2 A 4.5 4.5 0 0 1 3.3 -3.2 + arrowhead
    juce::Path top;
    top.startNewSubPath (c0.x - 4.2f * s, c0.y - 1.2f * s);
    top.cubicTo (c0.x - 4.2f * s, c0.y - 3.5f * s,
                 c0.x - 1.0f * s, c0.y - 4.6f * s,
                 c0.x + 3.3f * s, c0.y - 3.2f * s);
    g.strokePath (top, stroke);
    juce::Path head1;
    head1.addTriangle (c0.x + 2.2f * s, c0.y - 4.7f * s,
                       c0.x + 5.1f * s, c0.y - 2.2f * s,
                       c0.x + 1.8f * s, c0.y - 1.5f * s);
    g.fillPath (head1);

    // M 4.2 1.2 A 4.5 4.5 0 0 1 -3.3 3.2 + arrowhead
    juce::Path bottom;
    bottom.startNewSubPath (c0.x + 4.2f * s, c0.y + 1.2f * s);
    bottom.cubicTo (c0.x + 4.2f * s, c0.y + 3.5f * s,
                    c0.x + 1.0f * s, c0.y + 4.6f * s,
                    c0.x - 3.3f * s, c0.y + 3.2f * s);
    g.strokePath (bottom, stroke);
    juce::Path head2;
    head2.addTriangle (c0.x - 2.2f * s, c0.y + 4.7f * s,
                       c0.x - 5.1f * s, c0.y + 2.2f * s,
                       c0.x - 1.8f * s, c0.y + 1.5f * s);
    g.fillPath (head2);
}
} // namespace padui
