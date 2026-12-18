#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "Loudness.h"

class ProScopeProcessor : public juce::AudioProcessor
{
public:
    ProScopeProcessor();
    ~ProScopeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "WSS ProScope"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // ---- data shared with the editor -------------------------------------------------
    static constexpr int fifoSize = 1 << 17;
    juce::AbstractFifo fifo { fifoSize };
    juce::AudioBuffer<float> fifoBuffer { 2, fifoSize };
    std::atomic<bool> displayActive { false };
    std::atomic<double> currentSampleRate { 48000.0 };

    struct Meters
    {
        // linear values, maximum since the editor last read them (exchange with 0)
        std::atomic<float> blockPeakL { 0 }, blockPeakR { 0 };
        // linear values, maximum since reset
        std::atomic<float> peakMaxL { 0 }, peakMaxR { 0 }, truePeakMax { 0 };
        std::atomic<float> rmsL { 0 }, rmsR { 0 };           // linear
        std::atomic<float> correlation { 0 }, width { 0 }, balance { 0 }; // width 0..1, balance -1..1
    } meters;

    wss::LoudnessMeter loudness;

    void resetMeters() { resetRequested = true; }

private:
    static void atomicMax (std::atomic<float>& a, float v) noexcept
    {
        float cur = a.load();
        while (v > cur && ! a.compare_exchange_weak (cur, v)) {}
    }

    wss::TruePeakDetector tpL, tpR;
    std::atomic<bool> resetRequested { false };

    double rmsCoef = 0.999, corrCoef = 0.999;
    double msL = 0, msR = 0, cLL = 0, cRR = 0, cLR = 0, cMM = 0, cSS = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProScopeProcessor)
};
