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
    setResizeLimits (900, 480, 4096, 2304);
    const int w = (int) proc.apvts.state.getProperty ("uiW", 1200);
    const int h = (int) proc.apvts.state.getProperty ("uiH", 620);
    setSize (jlimit (900, 4096, w), jlimit (480, 2304, h));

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
    const float sx = W / refW, sy = H / refH;
    const float us = wss::uiScaleFor (getWidth(), getHeight()) * 1.3f;
    auto drawPhys = [&] (const Image& img, Point<int> pos)
    {
        g.drawImage (img, Rectangle<float> ((float) pos.x, (float) pos.y, (float) img.getWidth() / backdropScale,
                                            (float) img.getHeight() / backdropScale), RectanglePlacement::stretchToFit);
    };
    if (starsImg.isValid()) drawPhys (starsImg, { 0, 0 }); else g.fillAll (wss::col::bg);
    if (titleImg.isValid()) drawPhys (titleImg, titlePos);
    if (logoImg.isValid())  drawPhys (logoImg, logoPos);

    // knob captions and values
    const float tCx = 540.0f * sx, zCx = 624.0f * sx;
    const auto cap = wss::makeFont (8.0f * us, true, 0.14f);
    const auto val = wss::makeFont (9.5f * us, true);
    wss::drawLabel (g, "TIME", { tCx - 44.0f * sx, 573.0f * sy, 88.0f * sx, 18.0f * sy }, Justification::centred, cap, wss::col::text);
    wss::drawLabel (g, "ZOOM", { zCx - 44.0f * sx, 573.0f * sy, 88.0f * sx, 18.0f * sy }, Justification::centred, cap, wss::col::text);
    wss::drawLabel (g, timeKnob.getValue() < 1.0 ? String (roundToInt (timeKnob.getValue() * 1000.0)) + " ms" : String (timeKnob.getValue(), 1) + " s", { tCx - 50.0f * sx, 634.0f * sy, 100.0f * sx, 20.0f * sy }, Justification::centred, val, wss::col::white);
    const double z = zoomKnob.getValue();
    wss::drawLabel (g, String (z >= 0.0 ? "+" : "") + String (z, 1) + " dB", { zCx - 50.0f * sx, 634.0f * sy, 100.0f * sx, 20.0f * sy },
                    Justification::centred, val, wss::col::white);

}

void ProScopeEditor::resized()
{
    proc.apvts.state.setProperty ("uiW", getWidth(), nullptr);
    proc.apvts.state.setProperty ("uiH", getHeight(), nullptr);
    layoutViews();
    backdropDirty = true;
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

    btnScroll.setBounds (R (12, 580, 84, 22));
    btnScope.setBounds (R (102, 580, 84, 22));
    btnWave.setBounds (R (206, 580, 84, 22));
    btnSpectrum.setBounds (R (296, 580, 96, 22));
    btnSpectro.setBounds (R (398, 580, 96, 22));
    btnLR.setBounds (R (12, 610, 84, 22));
    btnFreeze.setBounds (R (102, 610, 84, 22));
    btnPlusWave.setBounds (R (296, 610, 96, 22));
    btnPlusWave.setEnabled (mode != 0);

    timeKnob.setBounds (R (518, 590, 44, 44));
    zoomKnob.setBounds (R (602, 590, 44, 44));

    const float us = wss::uiScaleFor (getWidth(), getHeight());
    for (auto* v : std::initializer_list<wss::ScaledView*> { &waveTop, &waveMain, &spectrumView, &spectrogramView,
                                                            &stereoView, &corrView, &metersView })
        v->setUiScale (us);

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
        setSize (jmax (900, area.getWidth() - 16), jmax (480, area.getHeight() - 90));
        expanded = true;
    }
    else
    {
        setSize (prevW > 0 ? prevW : 1200, prevH > 0 ? prevH : 620);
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

    if (! approximatelyEqual (wss::displayScaleFor (*this), backdropScale)) backdropDirty = true;
    if (backdropDirty) rebuildBackdrop();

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

//==============================================================================
void ProScopeEditor::rebuildBackdrop()
{
    backdropDirty = false;
    const int W = getWidth(), H = getHeight();
    if (W < 10 || H < 10) return;
    const float sx = (float) W / refW, sy = (float) H / refH, k = wss::uiScaleFor (W, H);
    const float sc = wss::displayScaleFor (*this);
    backdropScale = sc;
    stereoView.setPixelScale (sc);

    // deep-space background: pure black with fixed, scattered stars
    const int PW = (int) std::ceil ((float) W * sc), PH = (int) std::ceil ((float) H * sc);
    starsImg = Image (Image::RGB, PW, PH, true);
    {
        Graphics g (starsImg);
        g.fillAll (Colours::black);
        Random r (20261217);
        const int n = W * H / 650;
        for (int i = 0; i < n; ++i)
        {
            const int x = r.nextInt (PW), y = r.nextInt (PH);
            float b = r.nextFloat();
            b = b * b * 0.85f + 0.10f;
            g.setColour (Colour::fromFloatRGBA (1.0f, 0.97f + 0.03f * r.nextFloat(), 0.94f + 0.06f * r.nextFloat(), b));
            g.fillRect (x, y, 1, 1);
            if (b > 0.72f)
            {
                g.setColour (Colours::white.withAlpha (b * 0.22f));
                g.fillRect (x - 1, y, 3, 1);
                g.fillRect (x, y - 1, 1, 3);
            }
        }
    }

    // title in the studio lettering with a soft glow
    const float th = std::round (20.0f * k);
    const int tpad = (int) std::ceil (th * 0.6f);
    const String title = "WSS PROSCOPE";
    const int tw = (int) std::ceil (wss::LogoFont::textWidth (title, th));
    titleImg = wss::renderGlowImage (tw, (int) th, tpad, th * 0.22f, th * 0.07f, sc, [&] (Graphics& g)
    {
        wss::LogoFont::draw (g, title, 0.0f, 0.0f, th, Colours::white, sc);
    });
    titlePos = { roundToInt (12.0f * sx) - tpad, roundToInt (12.0f * sy) - tpad };

    // logo with glow, bottom right
    if (logo.isValid())
    {
        const int lh = roundToInt (62.0f * sy);
        const int lw = roundToInt ((float) lh * (float) logo.getWidth() / (float) logo.getHeight());
        const auto scaled = logo.rescaled (roundToInt ((float) lw * sc), roundToInt ((float) lh * sc), Graphics::highResamplingQuality);
        const int lpad = (int) std::ceil ((float) lh * 0.3f);
        logoImg = wss::renderGlowImage (lw, lh, lpad, (float) lh * 0.09f, (float) lh * 0.03f, sc, [&] (Graphics& g)
        {
            g.setColour (Colours::white);
            g.drawImage (scaled, Rectangle<float> (0.0f, 0.0f, (float) lw, (float) lh), RectanglePlacement::stretchToFit, true);
        });
        logoPos = { roundToInt (1256.0f * sx) - lw - lpad, roundToInt (586.0f * sy) - lpad };
    }
    repaint();
}
