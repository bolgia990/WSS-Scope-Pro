#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static AudioParameterFloatAttributes floatAttr (const String& label)
{
    return AudioParameterFloatAttributes().withLabel (label).withAutomatable (false);
}

AudioProcessorValueTreeState::ParameterLayout ProScopeProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    NormalisableRange<float> timeRange (0.002f, 60.0f, 0.001f);
    timeRange.setSkewForCentre (10.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "time", 1 }, "Time", timeRange, 10.0f, floatAttr ("s")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "zoom", 1 }, "Zoom", NormalisableRange<float> (-12.0f, 36.0f, 0.1f), 0.0f, floatAttr ("dB")));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "view", 1 }, "View",
                                                        StringArray { "Wave", "Spectrum", "Spectro" }, 0,
                                                        AudioParameterChoiceAttributes().withAutomatable (false)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "wavetype", 1 }, "Wave Mode",
                                                        StringArray { "Scroll", "Scope" }, 0,
                                                        AudioParameterChoiceAttributes().withAutomatable (false)));

    const auto boolAttr = AudioParameterBoolAttributes().withAutomatable (false);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "showwave", 1 }, "Show Wave", true, boolAttr));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lr", 1 }, "L/R", false, boolAttr));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "autoscale", 1 }, "Auto Scale", true, boolAttr));
    return layout;
}

ProScopeProcessor::ProScopeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    fifoBuffer.clear();
}

bool ProScopeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == AudioChannelSet::stereo() || in == AudioChannelSet::mono();
}

void ProScopeProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    loudness.prepare (sampleRate);
    tpL.prepare();
    tpR.prepare();
    rmsCoef = std::exp (-1.0 / (0.3 * sampleRate));
    corrCoef = std::exp (-1.0 / (0.4 * sampleRate));
    msL = msR = cLL = cRR = cLR = cMM = cSS = 0.0;
    resetRequested = true;
}

void ProScopeProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();
    if (nch < 1 || n < 1) return;

    const float* l = buffer.getReadPointer (0);
    const float* r = buffer.getReadPointer (nch > 1 ? 1 : 0);

    if (resetRequested.exchange (false))
    {
        loudness.reset();
        tpL.reset(); tpR.reset();
        meters.peakMaxL = meters.peakMaxR = meters.truePeakMax = 0.0f;
    }

    float pkL = 0.0f, pkR = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const double a = l[i], b = r[i];
        pkL = jmax (pkL, std::abs (l[i]));
        pkR = jmax (pkR, std::abs (r[i]));

        msL = msL * rmsCoef + a * a * (1.0 - rmsCoef);
        msR = msR * rmsCoef + b * b * (1.0 - rmsCoef);

        const double m = 0.5 * (a + b), s = 0.5 * (a - b);
        cLL = cLL * corrCoef + a * a * (1.0 - corrCoef);
        cRR = cRR * corrCoef + b * b * (1.0 - corrCoef);
        cLR = cLR * corrCoef + a * b * (1.0 - corrCoef);
        cMM = cMM * corrCoef + m * m * (1.0 - corrCoef);
        cSS = cSS * corrCoef + s * s * (1.0 - corrCoef);
    }

    const float tpl = tpL.process (l, n);
    const float tpr = tpR.process (r, n);

    atomicMax (meters.blockPeakL, pkL);
    atomicMax (meters.blockPeakR, pkR);
    atomicMax (meters.peakMaxL, pkL);
    atomicMax (meters.peakMaxR, pkR);
    atomicMax (meters.truePeakMax, jmax (tpl, tpr));

    meters.rmsL = (float) std::sqrt (msL);
    meters.rmsR = (float) std::sqrt (msR);

    if (cLL + cRR > 1.0e-12)
    {
        const double den = std::sqrt (cLL * cRR);
        meters.correlation = den > 1.0e-14 ? (float) jlimit (-1.0, 1.0, cLR / den) : 0.0f;
        meters.width = (float) std::sqrt (cSS / jmax (1.0e-14, cMM + cSS));
        const double rl = std::sqrt (cLL), rr = std::sqrt (cRR);
        meters.balance = (float) ((rr - rl) / jmax (1.0e-9, rr + rl));
    }

    loudness.process (l, r, n);

    if (displayActive.load())
    {
        int s1, z1, s2, z2;
        fifo.prepareToWrite (n, s1, z1, s2, z2);
        auto* fl = fifoBuffer.getWritePointer (0);
        auto* fr = fifoBuffer.getWritePointer (1);
        if (z1 > 0) { FloatVectorOperations::copy (fl + s1, l, z1); FloatVectorOperations::copy (fr + s1, r, z1); }
        if (z2 > 0) { FloatVectorOperations::copy (fl + s2, l + z1, z2); FloatVectorOperations::copy (fr + s2, r + z1, z2); }
        fifo.finishedWrite (z1 + z2);
    }
    // audio passes through untouched
}

AudioProcessorEditor* ProScopeProcessor::createEditor()
{
    return new ProScopeEditor (*this);
}

void ProScopeProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ProScopeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ProScopeProcessor();
}
