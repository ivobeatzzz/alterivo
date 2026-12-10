#include "PluginProcessor.h"
#include "ui/PluginEditor.h"

namespace voxivo
{
VoxIvoProcessor::VoxIvoProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "voxIVO", createLayout())
{
    startTimerHz (15);
}

void VoxIvoProcessor::startDetect()
{
    engine.relearnKey();
    detecting = true;
}

void VoxIvoProcessor::setParamValue (const char* pid, float value)
{
    if (auto* p = apvts.getParameter (pid))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

// DETECT ha encontrado la tonalidad: se escribe en KEY y MAJ/MIN (el DAW lo guarda y se puede deshacer) y se apaga
void VoxIvoProcessor::timerCallback()
{
    if (detecting.load() && engine.hasLearnedKey())
    {
        const auto k = engine.learnedKey();
        setParamValue (id::keyRoot, (float) k.root);
        setParamValue (id::keyScale, k.minor ? 1.0f : 0.0f);
        detecting = false;
    }
}

bool VoxIvoProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return ! (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::mono());
}

void VoxIvoProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams (apvts, detecting.load()));
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latency());
    bypassLen = engine.latency();
    bypassRing.assign ((size_t) bypassLen * 2, 0.0f);
    bypassPos = 0;
}

void VoxIvoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    midi.clear();
    const int n = buffer.getNumSamples();
    const int nIn = std::min (getTotalNumInputChannels(), buffer.getNumChannels());
    const int nOut = std::min (getTotalNumOutputChannels(), buffer.getNumChannels());
    for (int c = nIn; c < nOut; ++c) buffer.clear (c, 0, n);
    if (n == 0 || nOut == 0) return;
    engine.setParams (readParams (apvts, detecting.load()));
    const float* in[2] = { buffer.getReadPointer (0), buffer.getReadPointer (nIn > 1 ? 1 : 0) };
    float* out[2] = { buffer.getWritePointer (0), buffer.getWritePointer (nOut > 1 ? 1 : 0) };
    engine.process (in, std::max (1, nIn), out, nOut > 1 ? 2 : 1, n);
}

// Bypass del DAW: la voz pasa retrasada exactamente la latencia (al quitar el bypass nada se desplaza)
void VoxIvoProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    midi.clear();
    const int n = buffer.getNumSamples();
    const int nCh = std::min (2, buffer.getNumChannels());
    if (bypassLen <= 0 || nCh == 0) return;
    for (int i = 0; i < n; ++i)
    {
        float* slot = bypassRing.data() + (size_t) bypassPos * 2;
        for (int c = 0; c < nCh; ++c)
        {
            const float x = buffer.getSample (c, i);
            buffer.setSample (c, i, slot[c]);
            slot[c] = x;
        }
        if (++bypassPos >= bypassLen) bypassPos = 0;
    }
}

void VoxIvoProcessor::setCurrentProgram (int index) { loadPreset (index); }
const juce::String VoxIvoProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return juce::isPositiveAndBelow (index, (int) p.size()) ? juce::String::fromUTF8 (p[(size_t) index].name) : juce::String();
}

void VoxIvoProcessor::loadPreset (int index)
{
    const auto& p = factoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) p.size())) return;
    applyPreset (apvts, p[(size_t) index]);
    currentPreset = index;
    presetName = juce::String::fromUTF8 (p[(size_t) index].name);
}

void VoxIvoProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    xml->setAttribute ("uiScale", (double) uiScale.load());
    xml->setAttribute ("preset", presetName);
    xml->setAttribute ("presetIndex", currentPreset);
    xml->setAttribute ("detecting", detecting.load() ? 1 : 0);
    xml->setAttribute ("version", JucePlugin_VersionString);
    copyXmlToBinary (*xml, dest);
}

void VoxIvoProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    uiScale = (float) xml->getDoubleAttribute ("uiScale", 1.0);
    presetName = xml->getStringAttribute ("preset", "Init");
    currentPreset = xml->getIntAttribute ("presetIndex", 0);
    // Proyectos guardados con la 1.0.0 (AUTO/MANUAL): si AUTO ya había aprendido la tonalidad, pasa a KEY y MAJ/MIN
    juce::String oldMode;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM")) if (e->getStringAttribute ("id") == "keyMode") oldMode = e->getStringAttribute ("value");
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    if (xml->hasAttribute ("learnedRoot") && oldMode.getFloatValue() < 0.5f)
    {
        if (auto* p = apvts.getParameter (id::keyRoot)) p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (0, 11, xml->getIntAttribute ("learnedRoot"))));
        if (auto* p = apvts.getParameter (id::keyScale)) p->setValueNotifyingHost (p->convertTo0to1 (xml->getIntAttribute ("learnedMinor") == 1 ? 1.0f : 0.0f));
    }
    detecting = xml->getIntAttribute ("detecting", 0) == 1;
    if (detecting.load()) engine.relearnKey();
}

juce::AudioProcessorEditor* VoxIvoProcessor::createEditor() { return new VoxIvoEditor (*this); }
} // namespace voxivo

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new voxivo::VoxIvoProcessor(); }
