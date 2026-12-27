#include "DSP.h"
using APVTS = juce::AudioProcessorValueTreeState;
static const juce::StringArray types {"Hall Premium","Room Studio","Plate Vocal","Church","Studio","Arena"};

static APVTS::ParameterLayout layout()
{
    APVTS::ParameterLayout l;
    for (int i = 0; i < 13; ++i)
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids[i], 1 },
               juce::String (names[i]).replace ("\n", " "), 0.0f, 1.0f, i == 12 ? 1.0f : 0.0f));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "salida", 1 }, "Salida", -24.0f, 6.0f, 0.0f));
    for (auto* s : swIds)
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { s, 1 }, s, false));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tipo", 1 }, "Tipo", types, 0));
    return l;
}

struct Proc : juce::AudioProcessor
{
    APVTS apvts { *this, nullptr, "AM", layout() };
    Chain chain;
    std::atomic<float> rms { 0 }, peak { 0 }, width { 0 }, scope[2048] {};
    std::atomic<int> pos { 0 };

    Proc() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                              .withOutput ("Out", juce::AudioChannelSet::stereo())) {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    { return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
          && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void prepareToPlay (double r, int b) override { chain.prepare (r, b); setLatencySamples (0); }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples();
        if (n == 0) return;
        float p[14]; bool sw[5];
        for (int i = 0; i < 14; ++i) p[i] = apvts.getRawParameterValue (ids[i])->load();
        for (int i = 0; i < 5; ++i) sw[i] = apvts.getRawParameterValue (swIds[i])->load() > 0.5f;
        chain.process (b, p, sw, (int) apvts.getRawParameterValue ("tipo")->load());

        float mid = 0, side = 0;
        int w = pos.load();
        for (int i = 0; i < n; ++i)
        {
            float l = b.getSample (0, i), r = b.getSample (1, i);
            mid += (l + r) * (l + r); side += (l - r) * (l - r);
            scope[w].store (0.5f * (l + r)); w = (w + 1) % 2048;
        }
        pos = w;
        rms = b.getRMSLevel (0, 0, n); peak = b.getMagnitude (0, n);
        width = mid > 1.0e-9f ? std::sqrt (side / mid) : 0.0f;
    }
    const juce::String getName() const override { return "ADRIANMUSIC Mix Master Assistant"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& m) override
    { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, m); }
    void setStateInformation (const void* d, int s) override
    { if (auto x = getXmlFromBinary (d, s)) apvts.replaceState (juce::ValueTree::fromXml (*x)); }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
};

#include "Editor.h"
juce::AudioProcessorEditor* Proc::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Proc(); }
