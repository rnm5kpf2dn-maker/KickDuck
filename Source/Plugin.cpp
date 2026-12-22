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

    void prepareToPlay (double sr, int) override { ducker.prepare (sr); }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        auto main = getBusBuffer (buffer, true, 0);
        auto sc   = getBusBuffer (buffer, true, 1);

        const float amount  = params.getRawParameterValue ("amount")->load() / 100.0f;
        const float attack  = params.getRawParameterValue ("attack")->load();
        const float release = params.getRawParameterValue ("release")->load();
        float lowest = 1.0f;

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float kick = 0;
            for (int ch = 0; ch < sc.getNumChannels(); ++ch)
                kick = std::max (kick, std::abs (sc.getSample (ch, i)));

            const float g = ducker.process (kick, amount, attack, release);
            lowest = std::min (lowest, g);
            for (int ch = 0; ch < main.getNumChannels(); ++ch)
                main.getWritePointer (ch)[i] *= g;
        }
        reduction.store (1.0f - lowest);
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
    std::atomic<float> reduction { 0 };

private:
    Ducker ducker;
};

class KickDuckEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KickDuckEditor (KickDuckProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        const char* ids[]   = { "amount", "attack", "release" };
        const char* names[] = { "AMOUNT (%)", "ATTACK (ms)", "RELEASE (ms)" };
        for (int i = 0; i < 3; ++i)
        {
            knobs[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            knobs[i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
            addAndMakeVisible (knobs[i]);
            labels[i].setText (names[i], juce::dontSendNotification);
            labels[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (labels[i]);
            attach[i] = std::make_unique<APVTS::SliderAttachment> (proc.params, ids[i], knobs[i]);
        }
        setSize (420, 230);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff16161a));
        g.setColour (juce::Colours::white);
        g.setFont (22.0f);
        g.drawText ("KICK DUCK", 0, 10, getWidth(), 28, juce::Justification::centred);
        // Kisma gostergesi: kick geldikce dolar.
        g.setColour (juce::Colours::darkgrey);
        g.fillRect (30, 200, 360, 10);
        g.setColour (juce::Colours::orange);
        g.fillRect (30, 200, int (360 * shown), 10);
    }

    void resized() override
    {
        for (int i = 0; i < 3; ++i)
        {
            labels[i].setBounds (15 + i * 130, 48, 130, 20);
            knobs[i].setBounds (15 + i * 130, 70, 130, 115);
        }
    }

private:
    void timerCallback() override { shown = proc.reduction.load(); repaint (0, 195, getWidth(), 20); }

    KickDuckProcessor& proc;
    juce::Slider knobs[3];
    juce::Label labels[3];
    std::unique_ptr<APVTS::SliderAttachment> attach[3];
    float shown = 0;
};

juce::AudioProcessorEditor* KickDuckProcessor::createEditor() { return new KickDuckEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KickDuckProcessor(); }
