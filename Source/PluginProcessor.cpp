#include "PluginProcessor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout DeVerbProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Amount",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction (pct)));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "rt60", 1 }, "Room Decay (RT60)",
        NormalisableRange<float> (0.2f, 3.0f, 0.01f, 0.6f), 0.8f,
        AudioParameterFloatAttributes().withLabel ("s")));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "early", 1 }, "Early/Late Split",
        NormalisableRange<float> (20.0f, 120.0f, 1.0f), 40.0f,
        AudioParameterFloatAttributes().withLabel ("ms")));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "maxred", 1 }, "Max Reduction",
        NormalisableRange<float> (0.0f, 30.0f, 0.1f), 15.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "smooth", 1 }, "Smoothing",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction (pct)));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (pct)));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "outgain", 1 }, "Output Gain",
        NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "removed", 1 }, "Listen To Removed", false));

    return { p.begin(), p.end() };
}

DeVerbProcessor::DeVerbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pAmount  = apvts.getRawParameterValue ("amount");
    pRt60    = apvts.getRawParameterValue ("rt60");
    pEarly   = apvts.getRawParameterValue ("early");
    pMaxRed  = apvts.getRawParameterValue ("maxred");
    pSmooth  = apvts.getRawParameterValue ("smooth");
    pMix     = apvts.getRawParameterValue ("mix");
    pOutGain = apvts.getRawParameterValue ("outgain");
    pRemoved = apvts.getRawParameterValue ("removed");
}

bool DeVerbProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void DeVerbProcessor::prepareToPlay (double sampleRate, int)
{
    for (auto& c : channels) c.prepare (sampleRate);
    setLatencySamples (dvb::Channel::latencySamples);
}

dvb::Params DeVerbProcessor::readParams() const
{
    dvb::Params p;
    p.amount      = pAmount->load();
    p.rt60        = pRt60->load();
    p.earlyMs     = pEarly->load();
    p.maxReduceDb = pMaxRed->load();
    p.smoothing   = pSmooth->load();
    p.mix         = pMix->load();
    p.outGainDb   = pOutGain->load();
    p.removedOnly = pRemoved->load() > 0.5f;
    return p;
}

void DeVerbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto params = readParams();
    const int numCh = std::min (buffer.getNumChannels(), (int) channels.size());
    const int n = buffer.getNumSamples();

    for (int ch = 0; ch < numCh; ++ch)
    {
        channels[(size_t) ch].setParams (params);
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i) d[i] = channels[(size_t) ch].process (d[i]);
    }
    for (int ch = numCh; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);
}

juce::AudioProcessorEditor* DeVerbProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

void DeVerbProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void DeVerbProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DeVerbProcessor(); }
