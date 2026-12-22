#include <juce_audio_utils/juce_audio_utils.h>
#include "Ducker.h"

using APVTS = juce::AudioProcessorValueTreeState;

class KickDuckProcessor : public juce::AudioProcessor
{
public:
    KickDuckProcessor()
        : AudioProcessor (BusesProperties()
              .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
              .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
              .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)),
          params (*this, nullptr, "params", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        auto p = [] (const char* id, const char* name, float lo, float hi, float def, const char* unit)
        {
            juce::NormalisableRange<float> r (lo, hi, 0.1f);
            if (lo > 0) r.setSkewForCentre (std::sqrt (lo * hi));
            return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def,
                       juce::AudioParameterFloatAttributes().withLabel (unit));
        };
        return { p ("amount", "Amount", 0, 100, 80, "%"),
                 p ("attack", "Attack", 0.1f, 50, 2, "ms"),
                 p ("release", "Release", 20, 1000, 150, "ms") };
    }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        auto ok = [] (const juce::AudioChannelSet& s) { return s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo(); };
        const auto out = l.getMainOutputChannelSet();
        const auto sc  = l.getChannelSet (true, 1);
        return ok (out) && l.getMainInputChannelSet() == out && (sc.isDisabled() || ok (sc));
    }

    void prepareToPlay (double sr, int) override { ducker.prepare (sr); binSize = std::max (1, int (sr * 0.005)); count = 0; bin = {}; }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        auto main = getBusBuffer (buffer, true, 0);
        auto sc   = getBusBuffer (buffer, true, 1);

        const float amount  = params.getRawParameterValue ("amount")->load() / 100.0f;
        const float attack  = params.getRawParameterValue ("attack")->load();
        const float release = params.getRawParameterValue ("release")->load();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float kick = 0;
            for (int ch = 0; ch < sc.getNumChannels(); ++ch)
                kick = std::max (kick, std::abs (sc.getSample (ch, i)));

            const float g = ducker.process (kick, amount, attack, release);
            float bass = 0;
            for (int ch = 0; ch < main.getNumChannels(); ++ch)
            {
                auto* d = main.getWritePointer (ch);
                d[i] *= g;
                bass = std::max (bass, std::abs (d[i]));
            }

            // Ekran icin 5 ms'lik dilimler (ses thread'i kilitlenmeden).
            bin.kick = std::max (bin.kick, kick);
            bin.bass = std::max (bin.bass, bass);
            bin.gain = std::min (bin.gain, g);
            if (++count >= binSize)
            {
                const auto w = fifo.write (1);
                if (w.blockSize1 > 0) bins[(size_t) w.startIndex1] = bin;
                bin = {};
                count = 0;
            }
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Kick Duck"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size)) params.replaceState (juce::ValueTree::fromXml (*xml));
    }

    APVTS params;
    struct Bin { float kick = 0, bass = 0, gain = 1; };
    juce::AbstractFifo fifo { 512 };
    std::array<Bin, 512> bins;

private:
    Ducker ducker;
    Bin bin;
    int binSize = 240, count = 0;
};

const juce::Colour blue (0xff2e9bff), purple (0xff9b5cff), panel (0xff0b0d14), text (0xffd9dce6);

struct KnobLook : juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider& s) override
    {
        const auto area   = juce::Rectangle<int> (x, y, w, h).toFloat();
        const auto c      = area.getCentre();
        const float r     = std::min (area.getWidth(), area.getHeight()) * 0.5f - 8.0f;
        const float angle = start + pos * (end - start);
        const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);

        auto arc = [&] (float to)
        {
            juce::Path p;
            p.addCentredArc (c.x, c.y, r, r, 0, start, to, true);
            return p;
        };
        const juce::PathStrokeType stroke (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (juce::Colour (0xff262a37));
        g.strokePath (arc (end), stroke);
        g.setColour (colour.withAlpha (0.25f));
        g.strokePath (arc (angle), juce::PathStrokeType (13.0f));
        g.setColour (colour);
        g.strokePath (arc (angle), stroke);

        const float k = r - 12.0f;
        g.setGradientFill ({ juce::Colour (0xff4a4f5e), c.x, c.y - k, juce::Colour (0xff1b1e27), c.x, c.y + k, false });
        g.fillEllipse (c.x - k, c.y - k, 2 * k, 2 * k);
        g.setColour (text);
        g.drawLine ({ c.getPointOnCircumference (k * 0.45f, angle), c.getPointOnCircumference (k * 0.88f, angle) }, 3.0f);
    }
};

class KickDuckEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KickDuckEditor (KickDuckProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        const char* ids[]      = { "amount", "attack", "release" };
        const char* names[]    = { "AMOUNT", "ATTACK", "RELEASE" };
        const char* suffixes[] = { "%", " ms", " ms" };
        for (int i = 0; i < 3; ++i)
        {
            auto& k = knobs[i];
            k.setLookAndFeel (&look);
            k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 120, 30);
            k.setColour (juce::Slider::rotarySliderFillColourId, i == 2 ? purple : blue);
            k.setColour (juce::Slider::textBoxTextColourId, text);
            k.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            addAndMakeVisible (k);
            labels[i].setText (names[i], juce::dontSendNotification);
            labels[i].setJustificationType (juce::Justification::centred);
            labels[i].setFont (juce::FontOptions (15.0f, juce::Font::bold));
            labels[i].setColour (juce::Label::textColourId, text);
            addAndMakeVisible (labels[i]);
            attach[i] = std::make_unique<APVTS::SliderAttachment> (proc.params, ids[i], k);
            const juce::String suffix (suffixes[i]);
            k.textFromValueFunction = [suffix] (double v)
            {
                return (v < 10 && suffix != "%" ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + suffix;
            };
            k.updateText();
        }
        setSize (760, 440);
        pull();
        startTimerHz (30);
    }

    ~KickDuckEditor() override { for (auto& k : knobs) k.setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff171a23));
        g.setColour (text);
        g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
        g.drawText ("Kick Duck", 0, 14, getWidth(), 34, juce::Justification::centred);

        const juce::Rectangle<float> scope (190, 66, 300, 230), grStrip (24, 330, 712, 90);
        g.setColour (panel);
        g.fillRoundedRectangle (scope, 12);
        g.fillRoundedRectangle (grStrip, 12);

        g.setFont (juce::FontOptions (13.0f));
        g.setColour (blue);
        g.drawText ("KICK", 258, 74, 70, 16, juce::Justification::centred);
        g.setColour (purple);
        g.drawText ("808", 352, 74, 70, 16, juce::Justification::centred);

        // Kick orta cizginin ustune, kisilmis 808 altina cizilir.
        const float mid = scope.getCentreY() + 6;
        auto wave = [&] (bool isKick, juce::Colour colour)
        {
            juce::Path p;
            p.startNewSubPath (scope.getX() + 8, mid);
            for (int i = 0; i < size; ++i)
            {
                const auto& b = history[(size_t) ((head + i) % size)];
                const float v = std::min (1.0f, isKick ? b.kick : b.bass);
                p.lineTo (scope.getX() + 8 + (scope.getWidth() - 16) * i / (size - 1),
                          mid + (isKick ? -v : v) * 92.0f);
            }
            p.lineTo (scope.getRight() - 8, mid);
            g.setColour (colour.withAlpha (0.35f));
            g.fillPath (p);
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (1.5f));
        };
        wave (true, blue);
        wave (false, purple);

        // Kazanc egrisi: asagi inen kisim kisma miktari (0 ... -24 dB).
        juce::Path gr;
        float deepest = 0;
        for (int i = 0; i < size; ++i)
        {
            const float db = juce::Decibels::gainToDecibels (history[(size_t) ((head + i) % size)].gain, -60.0f);
            const float x = grStrip.getX() + 12 + (grStrip.getWidth() - 24) * i / (size - 1);
            const float y = grStrip.getY() + 16 + juce::jlimit (0.0f, 1.0f, -db / 24.0f) * 62.0f;
            if (i == 0) gr.startNewSubPath (x, y); else gr.lineTo (x, y);
            if (i >= size - 60) deepest = std::min (deepest, db);
        }
        g.setColour (blue);
        g.strokePath (gr, juce::PathStrokeType (2.0f));

        g.setColour (panel);
        g.fillRoundedRectangle (280, 300, 120, 46, 20);
        g.setColour (blue);
        g.drawRoundedRectangle (280, 300, 120, 46, 20, 1);
        g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
        g.drawText (juce::String (deepest, 1) + " dB", 280, 303, 120, 22, juce::Justification::centred);
        g.setColour (text);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("Gain Reduction", 280, 325, 120, 14, juce::Justification::centred);
    }

    void resized() override
    {
        labels[0].setBounds (20, 80, 150, 20);
        knobs[0] .setBounds (20, 104, 150, 180);
        for (int i = 1; i < 3; ++i)
        {
            const int x = 510 + (i - 1) * 120;
            labels[i].setBounds (x, 100, 115, 20);
            knobs[i] .setBounds (x, 124, 115, 145);
        }
    }

private:
    void pull()
    {
        const auto r = proc.fifo.read (proc.fifo.getNumReady());
        r.forEach ([this] (int i) { history[(size_t) head] = proc.bins[(size_t) i]; head = (head + 1) % size; });
    }

    void timerCallback() override { pull(); repaint(); }

    static constexpr int size = 400; // yaklasik 2 saniye
    KickDuckProcessor& proc;
    KnobLook look;
    juce::Slider knobs[3];
    juce::Label labels[3];
    std::unique_ptr<APVTS::SliderAttachment> attach[3];
    std::array<KickDuckProcessor::Bin, size> history;
    int head = 0;
};

juce::AudioProcessorEditor* KickDuckProcessor::createEditor() { return new KickDuckEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KickDuckProcessor(); }
