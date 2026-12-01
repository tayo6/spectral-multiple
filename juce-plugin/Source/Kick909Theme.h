#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Single source of truth for the KICK-909 light-steel colour theme taken from
    the supplied "Kick-909 drum sampler" SVG (1100 x 302).

      - outer frame        #525252 (4 px)
      - header bar         #BCBFC2 (4,4 / 1092 x 34)
      - body               #A4A4A4
      - waveform box       #242424 fill, #4D4D4D border (15,40 / 1042 x 164)
      - waveform trace     #F8A61C (orange), zero line #3F3F3F
      - power / accents    #F7A41D
      - root note value    #52DFFF (cyan)
      - inactive pad pill  #8F9294, active button #BDBDBD
      - value windows      dark #33363A with light values, tri-indicators

    Layout constants mirror the SVG coordinate plane 1:1; the editor scales
    the whole canvas uniformly and centres it when the host window differs.
*/
namespace k909
{
    //==========================================================================
    // Canvas geometry (SVG units)
    //==========================================================================
    inline constexpr float canvasW = 1100.0f;
    inline constexpr float canvasH = 302.0f;

    inline constexpr float frameThickness = 4.0f;
    inline constexpr float headerX = 4.0f,  headerY = 4.0f;
    inline constexpr float headerW = 1092.0f, headerH = 34.0f;
    inline constexpr float bodyY = 38.0f, bodyBottom = 298.0f;

    // Header furniture
    inline constexpr float powerCx = 20.0f, powerCy = 21.0f, powerR = 7.5f;
    inline constexpr float titleX = 34.0f;
    inline constexpr float padFirstX = 140.0f, padY = 10.0f, padW = 58.0f, padH = 20.0f, padGap = 6.0f;
    inline constexpr float masterX = 534.0f;
    inline constexpr float icon1Cx = 1054.0f, icon2Cx = 1081.0f, iconCy = 21.0f, iconR = 10.5f;

    // Waveform box + right toolbar
    inline constexpr float waveX = 15.0f, waveY = 40.0f, waveW = 1042.0f, waveH = 164.0f;
    inline constexpr float rulerH = 14.0f;
    inline constexpr float railX = 1063.0f, railW = 29.0f;
    inline constexpr float zoomTrackY = 48.0f, zoomTrackH = 88.0f;
    inline constexpr float chanBtnY = 142.0f, chanBtnH = 20.0f, chanBtnGap = 4.0f;

    // Bottom parameter rows
    inline constexpr float row1Y = 210.0f, rowH = 40.0f, rowGap = 4.0f;
    inline constexpr float row2Y = 254.0f;

    //==========================================================================
    // Palette
    //==========================================================================
    inline const juce::Colour frame        { 0xff525252 }; // outer frame
    inline const juce::Colour header       { 0xffBCBFC2 }; // header bar
    inline const juce::Colour body         { 0xffA4A4A4 }; // main background
    inline const juce::Colour waveBg       { 0xff242424 }; // waveform box
    inline const juce::Colour waveBorder   { 0xff4D4D4D }; // waveform box frame
    inline const juce::Colour waveTrace    { 0xffF8A61C }; // orange waveform
    inline const juce::Colour accent       { 0xffF7A41D }; // power button / dots
    inline const juce::Colour rootCyan     { 0xff52DFFF }; // Root note value
    inline const juce::Colour pillMuted    { 0xff8F9294 }; // inactive pad pill
    inline const juce::Colour btnActive    { 0xffBDBDBD }; // toggled button fill
    inline const juce::Colour btnMuted     { 0xff6E7276 }; // untoggled button fill
    inline const juce::Colour handleGrey   { 0xff9D9D9D }; // zoom triangle handle
    inline const juce::Colour flagGrey     { 0xff9D9D9D }; // sample start/end flags

    inline const juce::Colour titleInk     { 0xff2B2E31 }; // "Kick-909" title
    inline const juce::Colour labelInk     { 0xff51555A }; // tile labels
    inline const juce::Colour subLabelInk  { 0xff63686E }; // curve sub-labels
    inline const juce::Colour valueBox     { 0xff33363A }; // dark value window
    inline const juce::Colour valueBoxEdge { 0xff45494E };
    inline const juce::Colour valueInk     { 0xfff2f4f6 }; // value text
    inline const juce::Colour valueDim     { 0xffb9bdc2 }; // empty placeholder
    inline const juce::Colour triInk       { 0xff8f949a }; // tri-indicator
    inline const juce::Colour rulerInk     { 0xff9EA2A8 }; // ruler text on dark
    inline const juce::Colour zeroLine     { 0xff3F3F3F };
    inline const juce::Colour gridDark     { 0xff3A3A3A };

    //==========================================================================
    // Fonts
    //==========================================================================
    inline juce::Font titleFont (float scale)  { return juce::Font (15.0f * scale, juce::Font::bold); }
    inline juce::Font padFont (float scale)    { return juce::Font (10.5f * scale, juce::Font::bold); }
    inline juce::Font labelFont (float scale)  { return juce::Font (9.5f * scale, juce::Font::plain); }
    inline juce::Font valueFont (float scale)  { return juce::Font (13.0f * scale, juce::Font::bold); }
    inline juce::Font subFont (float scale)    { return juce::Font (8.5f * scale, juce::Font::plain); }
    inline juce::Font btnFont (float scale)    { return juce::Font (10.5f * scale, juce::Font::bold); }
    inline juce::Font rulerFont (float scale)  { return juce::Font (8.0f * scale, juce::Font::plain); }

    //==========================================================================
    // Shared drawing helpers
    //==========================================================================

    /** Small bottom-right triangle that marks a drag-adjustable value window. */
    inline void drawTriIndicator (juce::Graphics& g, juce::Rectangle<float> box)
    {
        juce::Path tri;
        const float s = juce::jlimit (3.0f, 6.0f, box.getHeight() * 0.22f);
        tri.addTriangle (box.getRight() - s, box.getBottom() - s,
                         box.getRight(), box.getBottom(),
                         box.getRight() - s, box.getBottom());
        g.setColour (triInk);
        g.fillPath (tri);
    }

    /** Dark value window used by every parameter tile. */
    inline void drawValueWindow (juce::Graphics& g, juce::Rectangle<float> box, float scale)
    {
        g.setColour (valueBox);
        g.fillRoundedRectangle (box, 2.5f * scale);
        g.setColour (valueBoxEdge);
        g.drawRoundedRectangle (box, 2.5f * scale, 1.0f * scale);
        drawTriIndicator (g, box);
    }

    /** FL-style note name (C5 = MIDI 60), so MIDI 48 reads C3. */
    inline juce::String midiNoteName (int midiNote)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
        const int n = juce::jlimit (0, 127, midiNote);
        return juce::String (names[n % 12]) + juce::String (n / 12 - 1);
    }

    /** Base MIDI note of the Root control at zero pitch shift. */
    inline constexpr int kRootBaseNote = 48; // C3
}
