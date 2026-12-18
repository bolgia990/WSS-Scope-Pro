#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Views.h"

class ProScopeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ProScopeEditor (ProScopeProcessor&);
    ~ProScopeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void layoutViews();
    void rebuildBackdrop();
    void toggleExpanded();

    ProScopeProcessor& proc;
    wss::ProLookAndFeel laf;

    // analysis (UI thread)
    wss::WaveformHistory waveHist;
    wss::SampleScope scope;
    wss::SpectrumEngine spectrum;

    // views
    wss::WaveformView waveTop { waveHist, scope }, waveMain { waveHist, scope };
    wss::SpectrumView spectrumView { spectrum };
    wss::SpectrogramView spectrogramView { spectrum };
    wss::StereoView stereoView;
    wss::CorrelationView corrView;
    wss::MetersView metersView;

    // controls
    juce::TextButton btnScroll { "SCROLL" }, btnScope { "SCOPE" }, btnWave { "WAVE" }, btnSpectrum { "SPECTRUM" },
                     btnSpectro { "SPECTRO" }, btnLR { "L / R" }, btnFreeze { "FREEZE" }, btnPlusWave { "+ WAVE" };
    juce::Slider timeKnob, zoomKnob;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> timeAtt, zoomAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> lrAtt, showWaveAtt;
    juce::ParameterAttachment viewAtt, wavetypeAtt, autoAtt;

    juce::Image logo;
    juce::Image starsImg, titleImg, logoImg;
    juce::Point<int> titlePos, logoPos;
    bool backdropDirty = true;
    float backdropScale = 1.0f;
    bool frozen = false, expanded = false, discardNext = true;
    int prevW = 0, prevH = 0, lastMode = -1;
    bool lastShowWave = true;
    double lastSR = 0.0, lastTick = 0.0;
    std::vector<float> tmpL, tmpR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProScopeEditor)
};
