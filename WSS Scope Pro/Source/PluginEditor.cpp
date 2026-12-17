#include "PluginEditor.h"
#include <BinaryData.h>

using namespace juce;

namespace
{
constexpr float refW = 1280.0f, refH = 661.0f;

float param (ProScopeProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
}

ProScopeEditor::ProScopeEditor (ProScopeProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      viewAtt (*p.apvts.getParameter ("view"), [this] (float v)
      {
          const int i = roundToInt (v);
          btnWave.setToggleState (i == 0, dontSendNotification);
          btnSpectrum.setToggleState (i == 1, dontSendNotification);
          btnSpectro.setToggleState (i == 2, dontSendNotification);
      }),
      wavetypeAtt (*p.apvts.getParameter ("wavetype"), [this] (float v)
      {
          const int i = roundToInt (v);
          btnScroll.setToggleState (i == 0, dontSendNotification);
          btnScope.setToggleState (i == 1, dontSendNotification);
      }),
      autoAtt (*p.apvts.getParameter ("autoscale"), [this] (float v) { stereoView.setAutoScale (v > 0.5f); })
{
    setLookAndFeel (&laf);
    logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);

    tmpL.assign ((size_t) ProScopeProcessor::fifoSize, 0.0f);
    tmpR.assign ((size_t) ProScopeProcessor::fifoSize, 0.0f);

    for (auto* v : std::initializer_list<Component*> { &waveTop, &waveMain, &spectrumView, &spectrogramView,
                                                      &stereoView, &corrView, &metersView })
        addAndMakeVisible (v);

    for (auto* b : { &btnScroll, &btnScope, &btnWave, &btnSpectrum, &btnSpectro, &btnLR, &btnFreeze, &btnPlusWave })
    {
        addAndMakeVisible (b);
        b->setClickingTogglesState (false);
    }
    btnLR.setClickingTogglesState (true);
    btnFreeze.setClickingTogglesState (true);
    btnPlusWave.setClickingTogglesState (true);

    btnScroll.onClick = [this] { wavetypeAtt.setValueAsCompleteGesture (0.0f); };
    btnScope.onClick = [this] { wavetypeAtt.setValueAsCompleteGesture (1.0f); };
    btnWave.onClick = [this] { viewAtt.setValueAsCompleteGesture (0.0f); };
    btnSpectrum.onClick = [this] { viewAtt.setValueAsCompleteGesture (1.0f); };
    btnSpectro.onClick = [this] { viewAtt.setValueAsCompleteGesture (2.0f); };
    btnFreeze.onClick = [this] { frozen = btnFreeze.getToggleState(); };
    lrAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "lr", btnLR);
    showWaveAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "showwave", btnPlusWave);

    for (auto* k : { &timeKnob, &zoomKnob })
    {
        addAndMakeVisible (k);
        k->setSliderStyle (Slider::RotaryVerticalDrag);
        k->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k->setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        k->setScrollWheelEnabled (true);
        k->onValueChange = [this] { repaint(); };
    }
    timeAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "time", timeKnob);
    zoomAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "zoom", zoomKnob);
    timeKnob.setDoubleClickReturnValue (true, 10.0);
    zoomKnob.setDoubleClickReturnValue (true, 0.0);

    stereoView.onToggleAuto = [this] { autoAtt.setValueAsCompleteGesture (param (proc, "autoscale") > 0.5f ? 0.0f : 1.0f); };
    metersView.onReset = [this] { proc.resetMeters(); };

    viewAtt.sendInitialUpdate();
    wavetypeAtt.sendInitialUpdate();
    autoAtt.sendInitialUpdate();

    setResizable (true, true);
    setResizeLimits (760, 400, 4096, 2304);
    const int w = (int) proc.apvts.state.getProperty ("uiW", 1100);
    const int h = (int) proc.apvts.state.getProperty ("uiH", 568);
    setSize (jlimit (760, 4096, w), jlimit (400, 2304, h));

    proc.displayActive = true;
    lastTick = Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

ProScopeEditor::~ProScopeEditor()
{
    stopTimer();
    proc.displayActive = false;
    setLookAndFeel (nullptr);
}

//==============================================================================
void ProScopeEditor::paint (Graphics& g)
{
    const float W = (float) getWidth(), H = (float) getHeight();
    const float sx = W / refW, sy = H / refH, s = jmin (sx, sy);
    g.fillAll (wss::col::bg);

    // header (title left, section list right)
    wss::drawLabel (g, "WSS PROSCOPE", { 12.0f * sx, 18.0f * sy, 300.0f * sx, 22.0f * sy }, Justification::centredLeft,
                    wss::makeFont (12.5f * s, true, 0.14f), wss::col::white);
    wss::drawLabel (g, "WAVEFORM / SPECTRUM / LOUDNESS / STEREO", { W - 420.0f * sx, 22.0f * sy, 412.0f * sx, 16.0f * sy },
                    Justification::centredRight, wss::makeFont (7.5f * s, false, 0.1f), wss::col::textDim);

    // knob captions and values
    const float tCx = 437.0f * sx, zCx = 509.0f * sx;
    const auto cap = wss::makeFont (8.0f * s, true, 0.14f);
    const auto val = wss::makeFont (9.5f * s, true);
    wss::drawLabel (g, "TIME", { tCx - 40.0f * sx, 579.0f * sy, 80.0f * sx, 14.0f * sy }, Justification::centred, cap, wss::col::text);
    wss::drawLabel (g, "ZOOM", { zCx - 40.0f * sx, 579.0f * sy, 80.0f * sx, 14.0f * sy }, Justification::centred, cap, wss::col::text);
    wss::drawLabel (g, String (timeKnob.getValue(), 1) + " s", { tCx - 40.0f * sx, 636.0f * sy, 80.0f * sx, 16.0f * sy }, Justification::centred, val, wss::col::white);
    const double z = zoomKnob.getValue();
    wss::drawLabel (g, String (z >= 0.0 ? "+" : "") + String (z, 1) + " dB", { zCx - 40.0f * sx, 636.0f * sy, 80.0f * sx, 16.0f * sy },
                    Justification::centred, val, wss::col::white);

    if (logo.isValid())
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (0.92f);
        g.drawImage (logo, Rectangle<float> (1200.0f * sx, 588.0f * sy, 56.0f * sx, 56.0f * sy), RectanglePlacement::xRight | RectanglePlacement::yMid);
    }
}

void ProScopeEditor::resized()
{
    proc.apvts.state.setProperty ("uiW", getWidth(), nullptr);
    proc.apvts.state.setProperty ("uiH", getHeight(), nullptr);
    layoutViews();
}

void ProScopeEditor::layoutViews()
{
    const float sx = (float) getWidth() / refW, sy = (float) getHeight() / refH;
    auto R = [&] (float x, float y, float w, float h)
    {
        return Rectangle<int> (roundToInt (x * sx), roundToInt (y * sy), roundToInt (w * sx), roundToInt (h * sy));
    };

    const int mode = roundToInt (param (proc, "view"));
    const bool strip = param (proc, "showwave") > 0.5f && mode != 0;

    waveTop.setVisible (strip);
    waveMain.setVisible (mode == 0);
    spectrumView.setVisible (mode == 1);
    spectrogramView.setVisible (mode == 2);

    if (strip) waveTop.setBounds (R (11, 45, 862, 195));
    const auto mainRect = strip ? R (11, 247, 862, 323) : R (11, 45, 862, 525);
    waveMain.setBounds (mainRect);
    spectrumView.setBounds (mainRect);
    spectrogramView.setBounds (mainRect);

    stereoView.setBounds (R (886, 45, 382, 189));
    corrView.setBounds (R (886, 242, 382, 58));
    metersView.setBounds (R (886, 308, 382, 262));

    btnScroll.setBounds (R (12, 582, 66, 16));
    btnScope.setBounds (R (87, 582, 64, 16));
    btnWave.setBounds (R (172, 582, 64, 16));
    btnSpectrum.setBounds (R (247, 582, 64, 16));
    btnSpectro.setBounds (R (321, 582, 64, 16));
    btnLR.setBounds (R (12, 612, 66, 16));
    btnFreeze.setBounds (R (87, 612, 64, 16));
    btnPlusWave.setBounds (R (247, 612, 64, 16));
    btnPlusWave.setEnabled (mode != 0);

    timeKnob.setBounds (R (417, 592, 40, 40));
    zoomKnob.setBounds (R (489, 592, 40, 40));

    lastMode = mode;
    lastShowWave = strip;
}

void ProScopeEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (e.y < roundToInt (40.0f * (float) getHeight() / refH))
        toggleExpanded();
}

void ProScopeEditor::toggleExpanded()
{
    if (! expanded)
    {
        prevW = getWidth(); prevH = getHeight();
        const auto* d = Desktop::getInstance().getDisplays().getDisplayForPoint (getScreenBounds().getCentre());
        const auto area = d != nullptr ? d->userArea : Rectangle<int> (0, 0, 1920, 1080);
        setSize (jmax (760, area.getWidth() - 16), jmax (400, area.getHeight() - 90));
        expanded = true;
    }
    else
    {
        setSize (prevW > 0 ? prevW : 1100, prevH > 0 ? prevH : 568);
        expanded = false;
    }
}

//==============================================================================
void ProScopeEditor::timerCallback()
{
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = jlimit (0.001f, 0.1f, (float) ((now - lastTick) * 0.001));
    lastTick = now;

    const double sr = proc.currentSampleRate.load();
    if (! approximatelyEqual (sr, lastSR))
    {
        lastSR = sr;
        waveHist.prepare (sr);
        spectrum.prepare (sr);
        spectrogramView.prepare (sr);
    }

    // ---- pull audio from the audio thread
    int n = 0;
    const int ready = proc.fifo.getNumReady();
    if (ready > 0)
    {
        int s1, z1, s2, z2;
        proc.fifo.prepareToRead (ready, s1, z1, s2, z2);
        const auto* fl = proc.fifoBuffer.getReadPointer (0);
        const auto* fr = proc.fifoBuffer.getReadPointer (1);
        if (z1 > 0) { FloatVectorOperations::copy (tmpL.data(), fl + s1, z1); FloatVectorOperations::copy (tmpR.data(), fr + s1, z1); }
        if (z2 > 0) { FloatVectorOperations::copy (tmpL.data() + z1, fl + s2, z2); FloatVectorOperations::copy (tmpR.data() + z1, fr + s2, z2); }
        proc.fifo.finishedRead (z1 + z2);
        n = z1 + z2;
    }
    if (discardNext) { discardNext = false; n = 0; }

    // ---- parameters
    const float timeSec = param (proc, "time");
    const float zoomDb = param (proc, "zoom");
    const int mode = roundToInt (param (proc, "view"));
    const bool scopeMode = roundToInt (param (proc, "wavetype")) == 1;
    const bool lr = param (proc, "lr") > 0.5f;
    const bool strip = param (proc, "showwave") > 0.5f && mode != 0;
    constexpr float tilt = 4.5f;

    if (mode != lastMode || strip != lastShowWave)
        layoutViews();

    // ---- distribute
    if (n > 0 && ! frozen)
    {
        waveHist.push (tmpL.data(), tmpR.data(), n);
        scope.push (tmpL.data(), tmpR.data(), n);
        spectrum.push (tmpL.data(), tmpR.data(), n);
        spectrum.update (lr);
        stereoView.addSamples (tmpL.data(), tmpR.data(), n);
    }
    if (mode == 2 && ! frozen)
        spectrogramView.advance (tilt, dt, timeSec, lr);

    waveTop.setParams (timeSec, zoomDb, lr, scopeMode, sr);
    waveMain.setParams (timeSec, zoomDb, lr, scopeMode, sr);
    spectrumView.setParams (lr, tilt);

    // ---- meters
    auto& m = proc.meters;
    wss::MetersView::Raw raw;
    raw.blockPeakL = m.blockPeakL.exchange (0.0f);
    raw.blockPeakR = m.blockPeakR.exchange (0.0f);
    raw.peakMaxL = m.peakMaxL.load();
    raw.peakMaxR = m.peakMaxR.load();
    raw.truePeakMax = m.truePeakMax.load();
    raw.rmsL = m.rmsL.load();
    raw.rmsR = m.rmsR.load();
    raw.lufsM = proc.loudness.momentary.load();
    raw.lufsS = proc.loudness.shortTerm.load();
    raw.lufsI = proc.loudness.integrated.load();
    metersView.update (raw, dt);
    corrView.set (m.correlation.load(), m.width.load() * 100.0f, m.balance.load());
}
