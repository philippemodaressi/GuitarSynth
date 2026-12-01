#include "PluginEditor.h"

namespace
{
    const juce::Colour bg      { 0xff15171c };
    const juce::Colour panel   { 0xff1f232b };
    const juce::Colour accent  { 0xff4fd1c5 };
    const juce::Colour accent2 { 0xfff6ad55 };
    const juce::Colour textCol { 0xffe2e8f0 };
    const juce::Colour dimText { 0xff8a94a6 };
}

GuitarSynthLook::GuitarSynthLook()
{
    setColour (juce::Slider::textBoxTextColourId, textCol);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, textCol);
    setColour (juce::ToggleButton::textColourId, textCol);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::TextButton::buttonColourId, panel);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, textCol);
    setColour (juce::TextButton::textColourOnId, bg);
}

void GuitarSynthLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                        float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float lineW = 4.0f;

    juce::Path track;
    track.addCentredArc (c.x, c.y, radius - lineW, radius - lineW, 0.0f, startAngle, endAngle, true);
    g.setColour (panel.brighter (0.25f));
    g.strokePath (track, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path val;
    val.addCentredArc (c.x, c.y, radius - lineW, radius - lineW, 0.0f, startAngle, angle, true);
    g.setColour (accent);
    g.strokePath (val, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (panel.brighter (0.1f));
    g.fillEllipse (c.x - radius * 0.62f, c.y - radius * 0.62f, radius * 1.24f, radius * 1.24f);
    const juce::Point<float> tip (c.x + std::sin (angle) * radius * 0.55f, c.y - std::cos (angle) * radius * 0.55f);
    g.setColour (textCol);
    g.drawLine ({ c, tip }, 2.5f);
}

GuitarSynthEditor::GuitarSynthEditor (GuitarSynthProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);

    for (int e = 0; e < gs::NumEngines; ++e)
    {
        auto* b = soundButtons.add (new juce::TextButton (gs::engineName (e)));
        b->setClickingTogglesState (false);
        b->onClick = [this, e] { selectSound (e); };
        addAndMakeVisible (b);
    }

    struct Def { const char* id; juce::String name; };
    const Def defs[] = {
        { "sens", juce::String::fromUTF8 ("Tröskel") }, { "octave", "Oktav" }, { "glide", "Glide" }, { "bright", "Ljushet" },
        { "release", "Release" }, { "dynamics", "Dynamik" }, { "dry", "Ren gitarr" },
        { "level", "Syntvolym" }, { "reverb", "Reverb" }
    };
    for (const auto& d : defs)
    {
        auto* k = knobs.add (new Knob());
        k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        k->label.setText (d.name, juce::dontSendNotification);
        k->label.setJustificationType (juce::Justification::centred);
        k->label.setColour (juce::Label::textColourId, dimText);
        k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, d.id, k->slider);
        addAndMakeVisible (k->slider);
        addAndMakeVisible (k->label);
    }

    bendAtt    = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bendFollow", bendButton);
    sustainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "sustain", sustainButton);
    addAndMakeVisible (bendButton);
    addAndMakeVisible (sustainButton);

    setSize (820, 520);
    startTimerHz (30);
}

GuitarSynthEditor::~GuitarSynthEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void GuitarSynthEditor::selectSound (int index)
{
    if (auto* param = proc.apvts.getParameter ("sound"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
        param->endChangeGesture();
    }
}

void GuitarSynthEditor::timerCallback()
{
    const int sound = (int) proc.apvts.getRawParameterValue ("sound")->load();
    if (sound != shownSound)
    {
        shownSound = sound;
        for (int i = 0; i < soundButtons.size(); ++i) soundButtons[i]->setToggleState (i == sound, juce::dontSendNotification);
    }

    const int note = proc.uiNote.load();
    const float hz = proc.uiHz.load();
    noteText = note >= 0 ? juce::MidiMessage::getMidiNoteName (note, true, true, 4) : juce::String ("-");
    hzText = hz > 0.0f ? juce::String (hz, 1) + " Hz" : juce::String();
    level = proc.uiLevel.load();
    repaint (0, 0, getWidth(), 120);
}

void GuitarSynthEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    // titel
    g.setColour (textCol);
    g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
    g.drawText ("GUITAR SYNTH", 24, 18, 300, 32, juce::Justification::centredLeft);
    g.setColour (dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText ("Spela en ton i taget - gitarren styr syntar och pianon", 24, 50, 420, 18, juce::Justification::centredLeft);

    // notdisplay
    auto disp = juce::Rectangle<float> (540.0f, 16.0f, 256.0f, 88.0f);
    g.setColour (panel);
    g.fillRoundedRectangle (disp, 10.0f);
    g.setColour (accent2);
    g.setFont (juce::Font (juce::FontOptions (40.0f, juce::Font::bold)));
    g.drawText (noteText, disp.withTrimmedBottom (30.0f).toNearestInt().withTrimmedLeft (16), juce::Justification::centredLeft);
    g.setColour (dimText);
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.drawText (hzText, disp.withTrimmedBottom (30.0f).toNearestInt().withTrimmedRight (16), juce::Justification::centredRight);

    // nivåmätare med tröskelmarkering
    const auto meter = juce::Rectangle<float> (disp.getX() + 16.0f, disp.getBottom() - 24.0f, disp.getWidth() - 32.0f, 8.0f);
    g.setColour (bg);
    g.fillRoundedRectangle (meter, 4.0f);
    auto toX = [&] (float db) { return meter.getX() + meter.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 80.0f) / 80.0f); };
    const float thr = proc.apvts.getRawParameterValue ("sens")->load();
    g.setColour (level > thr ? accent : dimText);
    g.fillRoundedRectangle (meter.withRight (toX (level)), 4.0f);
    g.setColour (accent2);
    g.fillRect (toX (thr) - 1.0f, meter.getY() - 3.0f, 2.0f, meter.getHeight() + 6.0f);

    // sektionsrubriker
    g.setColour (dimText);
    g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    g.drawText ("SYNTAR", 24, 124, 200, 16, juce::Justification::centredLeft);
    g.drawText ("KLAVIATUR", 24, 194, 200, 16, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("INSTÄLLNINGAR"), 24, 270, 200, 16, juce::Justification::centredLeft);
}

void GuitarSynthEditor::resized()
{
    // ljudknappar: 6 syntar på första raden, 4 klaviaturljud på andra
    const int bw = 122, bh = 36, gap = 8;
    for (int i = 0; i < soundButtons.size(); ++i)
    {
        const bool keys = gs::isKeyboardEngine (i);
        const int row = keys ? 1 : 0;
        const int col = keys ? i - gs::EPiano : i;
        soundButtons[i]->setBounds (24 + col * (bw + gap), 144 + row * 70, bw, bh);
    }

    const int kw = 84, kh = 110, ky = 296;
    for (int i = 0; i < knobs.size(); ++i)
    {
        auto* k = knobs[i];
        const int x = 18 + i * (kw + 3);
        k->label.setBounds (x, ky, kw, 18);
        k->slider.setBounds (x, ky + 18, kw, kh - 18);
    }

    bendButton.setBounds (24, 440, 160, 28);
    sustainButton.setBounds (200, 440, 180, 28);
}
