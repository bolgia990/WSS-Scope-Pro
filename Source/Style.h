#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <BinaryData.h>
#include "LogoFont.h"

namespace wss
{
namespace col
{
    inline const juce::Colour bg         { 0xff000000 };
    inline const juce::Colour panel      { 0xff0d0f13 };
    inline const juce::Colour border     { 0xff2a2d35 };
    inline const juce::Colour grid       { 0xff171a20 };
    inline const juce::Colour gridStrong { 0xff2c3039 };
    inline const juce::Colour text       { 0xffa3a9b6 };
    inline const juce::Colour textDim    { 0xff7d8493 };
    inline const juce::Colour white      { 0xfff3f5f9 };
    inline const juce::Colour blue       { 0xff4da3ff };
    inline const juce::Colour green      { 0xff52dba6 };
    inline const juce::Colour red        { 0xffff6f61 };
    inline const juce::Colour amber      { 0xffe9a94b };
}

inline juce::Font makeFont (float height, bool bold = false, float kerning = 0.0f)
{
    // whole-pixel heights, never below 10 px: keeps the text crisp and readable
    const float px = juce::jmax (10.0f, std::round (height));
    juce::FontOptions o ("Segoe UI", px, bold ? juce::Font::bold : juce::Font::plain);
    return juce::Font (o).withExtraKerningFactor (kerning * 0.6f);
}

// text scale grows with the window (1.0 at the smallest sizes)
inline float uiScaleFor (int w, int h)
{
    return juce::jmax (1.0f, juce::jmin ((float) w / 1280.0f, (float) h / 661.0f) * 1.1f);
}

class ScaledView : public juce::Component
{
public:
    void setUiScale (float s)
    {
        if (! juce::approximatelyEqual (s, us)) { us = s; repaint(); }
    }

protected:
    float us = 1.0f;
    juce::Font mf (float h, bool bold = false, float kern = 0.0f) const { return makeFont (h * us * 1.3f, bold, kern); }
};

inline void drawLabel (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r,
                       juce::Justification j, const juce::Font& f, juce::Colour c)
{
    g.setFont (f);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (col::panel);
    g.fillRect (r);
    g.setColour (col::border);
    g.drawRect (r, 1.0f);
}

inline juce::String fmtDb (float v, int decimals = 1)
{
    if (v <= -99.0f) return "-inf";
    return juce::String (v, decimals);
}


//==============================================================================
// Lettering of the White Space Studio logo (bitmap atlas, several sizes)
class LogoFont
{
public:
    static constexpr float gapRatio = 95.0f / 456.0f, spaceRatio = 200.0f / 456.0f;

    static float textWidth (const juce::String& s, float h)
    {
        return walk (s, h, [] (const logofont::Glyph&, float) {});
    }

    static void draw (juce::Graphics& g, const juce::String& s, float x, float y, float h, juce::Colour c, float pixelScale = 1.0f)
    {
        const int a = pickAtlas (h * pixelScale);
        const auto img = loadAtlas (a);
        if (img.isNull()) return;
        const float k = (float) a / 456.0f, f = h / (float) a;
        g.setColour (c);
        walk (s, h, [&] (const logofont::Glyph& gl, float gx)
        {
            const int sx = (int) std::floor (gl.x * k) - 1;
            const int sw = (int) std::ceil (gl.w * k) + 2;
            const auto sub = img.getClippedImage ({ sx, 0, sw, a });
            g.drawImage (sub, juce::Rectangle<float> (x + gx - f, y, (float) sw * f, h),
                         juce::RectanglePlacement::stretchToFit, true);
        });
    }

private:
    template <typename F>
    static float walk (const juce::String& s, float h, F&& fn)
    {
        float x = 0.0f;
        bool pendingGap = false;
        for (auto ch : s)
        {
            if (ch == ' ') { x += spaceRatio * h; pendingGap = false; continue; }
            const logofont::Glyph* gl = nullptr;
            for (const auto& cand : logofont::glyphs)
                if (cand.c == (char) ch) { gl = &cand; break; }
            if (gl == nullptr) continue;
            if (pendingGap) x += gapRatio * h;
            fn (*gl, x);
            x += gl->w * h / 456.0f;
            pendingGap = true;
        }
        return x;
    }

    static int pickAtlas (float h)
    {
        for (int a : logofont::atlasHeights)
            if ((float) a >= h) return a;
        return logofont::atlasHeights[(sizeof (logofont::atlasHeights) / sizeof (int)) - 1];
    }

    static juce::Image loadAtlas (int a)
    {
        using juce::ImageCache;
        switch (a)
        {
            case 20:  return ImageCache::getFromMemory (BinaryData::logofont_20_png,  BinaryData::logofont_20_pngSize);
            case 28:  return ImageCache::getFromMemory (BinaryData::logofont_28_png,  BinaryData::logofont_28_pngSize);
            case 40:  return ImageCache::getFromMemory (BinaryData::logofont_40_png,  BinaryData::logofont_40_pngSize);
            case 56:  return ImageCache::getFromMemory (BinaryData::logofont_56_png,  BinaryData::logofont_56_pngSize);
            case 80:  return ImageCache::getFromMemory (BinaryData::logofont_80_png,  BinaryData::logofont_80_pngSize);
            case 112: return ImageCache::getFromMemory (BinaryData::logofont_112_png, BinaryData::logofont_112_pngSize);
            default:  return ImageCache::getFromMemory (BinaryData::logofont_160_png, BinaryData::logofont_160_pngSize);
        }
    }
};

inline juce::Image blurImage (const juce::Image& src, float radius)
{
    juce::Image dst (juce::Image::ARGB, src.getWidth(), src.getHeight(), true);
    const int size = 2 * (int) std::ceil (radius * 2.0f) + 1;
    juce::ImageConvolutionKernel k ((size_t) size);
    k.createGaussianBlur (radius);
    k.applyToImage (dst, src, dst.getBounds());
    return dst;
}

// Pixel scale of the screen the component is on (1.0, 1.25, 1.5, 2.0 ...): cached images are rendered at this
// resolution so they stay sharp on scaled Windows displays.
inline float forcedDisplayScale = 0.0f; // only used by the offline render tests

inline float displayScaleFor (const juce::Component& c)
{
    if (forcedDisplayScale > 0.0f) return forcedDisplayScale;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (c.getScreenBounds()))
        return juce::jlimit (1.0f, 4.0f, (float) d->scale);
    return 1.0f;
}

// Draws white shapes (via drawMask, in logical units) and returns them, at physical resolution, with a soft glow.
inline juce::Image renderGlowImage (int w, int h, int pad, float wideRadius, float tightRadius, float scale,
                                    const std::function<void (juce::Graphics&)>& drawMask)
{
    const int pw = (int) std::ceil ((float) (w + 2 * pad) * scale), ph = (int) std::ceil ((float) (h + 2 * pad) * scale);
    juce::Image mask (juce::Image::ARGB, pw, ph, true);
    {
        juce::Graphics g (mask);
        g.addTransform (juce::AffineTransform::translation ((float) pad, (float) pad).scaled (scale));
        drawMask (g);
    }
    const auto wide = blurImage (mask, wideRadius * scale);
    const auto tight = blurImage (mask, tightRadius * scale);
    juce::Image out (juce::Image::ARGB, pw, ph, true);
    juce::Graphics g (out);
    g.setOpacity (0.85f); g.drawImageAt (wide, 0, 0);
    g.setOpacity (0.75f); g.drawImageAt (wide, 0, 0);
    g.setOpacity (0.85f); g.drawImageAt (tight, 0, 0);
    g.setOpacity (1.0f);  g.drawImageAt (mask, 0, 0);
    return out;
}

//==============================================================================
class ProLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ProLookAndFeel()
    {
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, juce::Colour (0xff0b0c10));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool hover, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        g.setColour (on ? juce::Colour (0xffeceef2) : juce::Colour (0xff12141a).brighter (hover ? 0.1f : 0.0f));
        g.fillRoundedRectangle (r, 1.5f);
        g.setColour (on ? juce::Colour (0xffeceef2) : (hover ? col::gridStrong.brighter (0.4f) : col::border));
        g.drawRoundedRectangle (r, 1.5f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override
    {
        return makeFont ((float) h * 0.62f, true, 0.08f);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;
        const auto c = b.getCentre();
        const float a = startAngle + pos * (endAngle - startAngle);

        g.setColour (juce::Colour (0xff12141a));
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);

        // faint track
        juce::Path track;
        track.addCentredArc (c.x, c.y, r - 4.0f, r - 4.0f, 0.0f, startAngle, endAngle, true);
        g.setColour (col::gridStrong);
        g.strokePath (track, juce::PathStrokeType (1.0f));

        g.setColour (col::white.withAlpha (0.92f));
        g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.6f);

        const juce::Point<float> p0 (c.x + r * 0.30f * std::sin (a), c.y - r * 0.30f * std::cos (a));
        const juce::Point<float> p1 (c.x + r * 0.78f * std::sin (a), c.y - r * 0.78f * std::cos (a));
        g.drawLine ({ p0, p1 }, 2.0f);
    }
};
} // namespace wss
