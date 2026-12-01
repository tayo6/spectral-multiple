#include "PadHeaderComponent.h"

using namespace padui;

namespace pad
{

/** Rectangle of a pad/master tab pill in design units (y = header::kTabY). */
juce::Rectangle<float> tabRect (int padIndex)
{
    if (padIndex >= 6)
        return { header::kMasterTabX, header::kTabY, header::kMasterTabW, header::kTabH };
    const float x = header::kFirstTabX + header::kTabPitch * (float) padIndex;
    return { x, header::kTabY, header::kTabW, header::kTabH };
}
} // namespace pad

//==============================================================================
PadHeaderComponent::PadHeaderComponent (WaveLensProcessor& processor)
    : proc (processor)
{
    pView = proc.apvts.getRawParameterValue (ids::view);

    powerBtn.onClick = [this]
    {
        proc.setPluginEnabled (powerBtn.getToggleState());
        repaint();
    };
    powerBtn.setToggleState (proc.isPluginEnabled(), juce::dontSendNotification);
    addAndMakeVisible (powerBtn);

    for (int i = 0; i < 6; ++i)
    {
        padBtns[i].onClick = [this, i]
        {
            setSelectedPad (i);
            if (onPadSelected)
                onPadSelected (i);
        };
        addAndMakeVisible (padBtns[i]);
    }

    masterBtn.onClick = [this]
    {
        setSelectedPad (6);
        if (onPadSelected)
            onPadSelected (6);
    };
    addAndMakeVisible (masterBtn);

    maximizeBtn.onClick = [this]
    {
        if (onWaveMaximizeToggled)
            onWaveMaximizeToggled (maximizeBtn.getToggleState());
    };
    addAndMakeVisible (maximizeBtn);

    spectrumBtn.onClick = [this]
    {
        // The FFT toggle mirrors the automatable "Display" parameter
        // (0 = Waveform, 1 = Spectrum) so the view survives session reloads.
        if (auto* param = proc.apvts.getParameter (ids::view))
            param->setValueNotifyingHost (spectrumBtn.getToggleState() ? 1.0f : 0.0f);

        if (onSpectrumToggled)
            onSpectrumToggled (spectrumBtn.getToggleState());
    };
    addAndMakeVisible (spectrumBtn);

    updateSpectrumFromParameter();
}

bool PadHeaderComponent::isSpectrumMode() const noexcept
{
    return pView != nullptr && pView->load() > 0.5f;
}

void PadHeaderComponent::syncFromProcessor()
{
    powerBtn.setToggleState (proc.isPluginEnabled(), juce::dontSendNotification);
    updateSpectrumFromParameter();
}

void PadHeaderComponent::setSelectedPad (int padIndex)
{
    selectedPad = juce::jlimit (0, 6, padIndex);
    repaint();
}

void PadHeaderComponent::setSpectrumMode (bool spectrumMode, juce::NotificationType notification)
{
    spectrumBtn.setToggleState (spectrumMode, notification);
    if (notification != juce::dontSendNotification)
    {
        if (onSpectrumToggled)
            onSpectrumToggled (spectrumMode);
    }
    repaint();
}

void PadHeaderComponent::updateSpectrumFromParameter()
{
    const bool spectrum = isSpectrumMode();
    spectrumBtn.setToggleState (spectrum, juce::dontSendNotification);
}

//==============================================================================
void PadHeaderComponent::paint (juce::Graphics& g)
{
    const float scale = (float) getWidth() / kDesignWidth;
    if (scale <= 0.001f)
        return;

    // Header strip (#BCBFC2, rounded 5).
    g.setColour (kHeaderStrip);
    g.fillRoundedRectangle (header::kStripX * scale, header::kStripY * scale,
                            header::kStripW * scale, header::kStripH * scale,
                            header::kStripRadius * scale);

    // Seamless active-tab notch: body colour bump rising out of the strip.
    const auto activeRect = pad::tabRect (selectedPad);
    {
        const float x  = activeRect.getX() * scale;
        const float w  = activeRect.getWidth() * scale;
        const float y1 = 38.0f * scale;                 // overlaps the body seam
        const float y0 = header::kNotchTopY * scale;
        const float r  = header::kStripRadius * scale;

        juce::Path notch;
        notch.startNewSubPath (x, y1);
        notch.lineTo (x, y0 + r);
        notch.quadraticTo (x, y0, x + r, y0);
        notch.lineTo (x + w - r, y0);
        notch.quadraticTo (x + w, y0, x + w, y0 + r);
        notch.lineTo (x + w, y1);
        notch.closeSubPath();
        g.setColour (kBody);
        g.fillPath (notch);
    }

    // Power dot (orange when enabled, grey when bypassed).
    {
        const juce::Point<float> centre (header::kPowerX * scale, header::kPowerY * scale);
        const float r = header::kPowerR * scale;
        g.setColour (powerBtn.getToggleState() ? kPowerDot : kBtnMutedFill);
        g.fillEllipse (centre.x - r, centre.y - r, 2.0f * r, 2.0f * r);
        g.setColour (kPowerDotStroke);
        g.drawEllipse (centre.x - r, centre.y - r, 2.0f * r, 2.0f * r, 1.3f * scale);
    }

    // Device title (the design brief labels the mock device "Kick-909";
    // the shipped plug-in keeps its product name here).
    g.setColour (kText);
    g.setFont (titleFont().withPointHeight (14.5f * scale));
    g.drawSingleLineText ("WaveLens", juce::roundToInt (header::kTitleX * scale),
                          juce::roundToInt (header::kTitleBaseline * scale));

    // Tabs.
    g.setFont (tabFont().withPointHeight (13.0f * scale));
    for (int i = 0; i <= 6; ++i)
    {
        const auto rect = pad::tabRect (i);
        const bool isActive = (i == selectedPad);
        const bool isMaster = (i == 6);
        const float x = rect.getX() * scale, y = rect.getY() * scale;
        const float w = rect.getWidth() * scale, h = rect.getHeight() * scale;

        if (! isActive)
        {
            g.setColour (kTabPill);
            g.fillRoundedRectangle (x, y, w, h, header::kTabRadius * scale);

            // Pad dots: orange when a sample is loaded, grey when empty.
            // The master pad always keeps its orange dot.
            const bool loaded = isMaster || (proc.getWaveformPreview (i).loaded);
            const float dotCx = (isMaster ? header::kMasterTabX : rect.getX()) + header::kDotDx;
            g.setColour (loaded ? kDotOrange : kDotGrey);
            g.fillEllipse (dotCx * scale - 3.3f * scale,
                           header::kDotCy * scale - 3.3f * scale,
                           6.6f * scale, 6.6f * scale);
        }

        const juce::String text = isMaster ? "M" : ("Pad " + juce::String (i + 1));
        g.setColour (kText);
        g.drawSingleLineText (text, juce::roundToInt (rect.getCentreX() * scale),
                              juce::roundToInt (header::kTabTextBaseline * scale),
                              juce::Justification::horizontallyCentred);
    }

    // Right switch buttons: 1) maximise waves, 2) waves <-> audio frequency.
    struct IconDraw
    {
        float cx, cy;
        bool active;
    };
    const IconDraw icons[] {
        { header::kIcon1X, header::kIconY, maximizeBtn.getToggleState() },
        { header::kIcon2X, header::kIconY, spectrumBtn.getToggleState() }
    };

    for (int i = 0; i < 2; ++i)
    {
        const auto& icon = icons[i];
        const float cx = icon.cx * scale, cy = icon.cy * scale;
        const float r = header::kIconR * scale;

        g.setColour (kIconCircleFill);
        g.fillEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r);
        g.setColour (icon.active ? kDotOrange : kIconCircleStroke);
        g.drawEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r, 1.3f * scale);

        g.setColour (kIconGlyph);
        const float s = scale;
        const auto stroke = juce::PathStrokeType (1.4f * s, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded);

        if (i == 0)
        {
            // Expand / contract: a diagonal arrow pair. When the display is
            // maximised the arrows point inward (click to minimise).
            const float outward = icon.active ? -1.0f : 1.0f;
            const float ax = 3.9f * s * outward; // arrowhead offset from centre
            const float ay = 3.9f * s * outward;

            juce::Path line;
            line.startNewSubPath (cx - 1.1f * s * outward, cy - 1.1f * s * outward);
            line.lineTo (cx - ax, cy - ay);
            g.strokePath (line, stroke);

            juce::Path head1;
            head1.addTriangle (cx - ax - 2.6f * s * outward, cy - ay,
                               cx - ax, cy - ay - 2.6f * s * outward,
                               cx - ax, cy - ay);
            g.fillPath (head1);

            juce::Path line2;
            line2.startNewSubPath (cx + 1.1f * s * outward, cy + 1.1f * s * outward);
            line2.lineTo (cx + ax, cy + ay);
            g.strokePath (line2, stroke);

            juce::Path head2;
            head2.addTriangle (cx + ax + 2.6f * s * outward, cy + ay,
                               cx + ax, cy + ay + 2.6f * s * outward,
                               cx + ax, cy + ay);
            g.fillPath (head2);
        }
        else
        {
            // Wave mode: mini sine trace / Spectrum mode: frequency bars.
            if (! icon.active)
            {
                juce::Path wave;
                wave.startNewSubPath (cx - 4.6f * s, cy);
                wave.cubicTo (cx - 3.0f * s, cy - 3.4f * s, cx - 1.4f * s, cy - 3.4f * s, cx - 0.0f * s, cy - 0.0f * s);
                wave.cubicTo (cx + 1.4f * s, cy + 3.4f * s, cx + 3.0f * s, cy + 3.4f * s, cx + 4.6f * s, cy);
                g.strokePath (wave, stroke);
            }
            else
            {
                const float barW = 1.6f * s;
                const float heights[] = { 3.0f, 6.0f, 9.0f, 5.0f };
                const float gap = 1.2f * s;
                const float totalW = 4.0f * barW + 3.0f * gap;
                float x = cx - totalW * 0.5f;
                for (float h : heights)
                {
                    g.fillRect (x, cy - h * 0.5f * s, barW, h * s);
                    x += barW + gap;
                }
            }
        }
    }
}

void PadHeaderComponent::resized()
{
    const float scale = (float) getWidth() / kDesignWidth;
    if (scale <= 0.001f)
        return;

    auto scaled = [scale] (juce::Rectangle<float> r)
    {
        r = r * scale;
        return r.toNearestInt();
    };

    powerBtn.setBounds (scaled ({ header::kPowerX - header::kPowerR, header::kPowerY - header::kPowerR,
                                  header::kPowerR * 2.0f, header::kPowerR * 2.0f }));

    for (int i = 0; i < 6; ++i)
        padBtns[i].setBounds (scaled (pad::tabRect (i)));
    masterBtn.setBounds (scaled (pad::tabRect (6)));

    for (HeaderZone* btn : { &maximizeBtn, &spectrumBtn })
        btn->setBounds (scaled ({ (btn == &maximizeBtn ? header::kIcon1X : header::kIcon2X) - header::kIconR,
                                  header::kIconY - header::kIconR, header::kIconR * 2.0f, header::kIconR * 2.0f }));
}
