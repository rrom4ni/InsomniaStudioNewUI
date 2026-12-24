#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "FxSpec.h"
#include "InsFontData.h"

// =============================================================================
//  Look of Insomnia Studio: a dark "rack" with brushed-metal panels, screws,
//  glowing knobs and LEDs.  Everything is drawn from the palette below, and the
//  palette can be switched at any time (see Scheme / setScheme).
// =============================================================================
namespace ins::theme
{
// The interface is drawn on a fixed canvas and scaled to the window size.
constexpr int kDesignW = 1600, kDesignH = 900;

// ---- colour schemes ---------------------------------------------------------------
struct Scheme
{
    const char* name;
    juce::uint32 bg0, bg1;            // window background (darkest / top)
    juce::uint32 metalHi, metalLo;    // brushed-metal panels (top / bottom)
    juce::uint32 screen;              // dark glass of displays and value boxes
    juce::uint32 accent, accent2, accentDeep, hot;   // glow colours
    juce::uint32 text, dim;
};

constexpr int kNumPresetSchemes = 7;
constexpr int kCustomScheme = kNumPresetSchemes;      // "Custom colour..." (derived from one picked colour)

inline const Scheme* schemeTable()
{
    static const Scheme t[kNumPresetSchemes] =
    {
        // name        bg0         bg1         metalHi     metalLo     screen      accent      accent2     deep        hot         text        dim
        { "Midnight", 0xff03050b, 0xff0a1226, 0xff1d2d52, 0xff0b1428, 0xff050913, 0xff9fd8ff, 0xff5ea8ec, 0xff1d4d8f, 0xffe9f7ff, 0xffe6eefa, 0xff7c8fb0 },
        { "Ember",    0xff0a0807, 0xff171311, 0xff35312d, 0xff1a1715, 0xff0d0a09, 0xffff8a4a, 0xffe05a22, 0xff7b3012, 0xffffd0a0, 0xfff0e8e2, 0xff9a8d82 },
        { "Violet",   0xff09060f, 0xff140f22, 0xff2e2350, 0xff181030, 0xff0a0712, 0xffb690ff, 0xff8a5cf5, 0xff5a34b4, 0xffff9ae0, 0xffece6fa, 0xff8e84aa },
        { "Emerald",  0xff040907, 0xff0a1510, 0xff1d3a2c, 0xff0d1b14, 0xff050c08, 0xff6effb8, 0xff2fc27e, 0xff14663f, 0xffd6ffe9, 0xffe4f6ec, 0xff7a9a89 },
        { "Crimson",  0xff0a0405, 0xff170a0c, 0xff3b1a1f, 0xff1c0b0e, 0xff0c0506, 0xffff6f7d, 0xffd9304a, 0xff7d1327, 0xffffc6cc, 0xfff6e6e8, 0xffa07a80 },
        { "Gold",     0xff090703, 0xff15110a, 0xff38301a, 0xff1b160b, 0xff0c0904, 0xffffd36a, 0xffe0a424, 0xff7a5810, 0xfffff1c6, 0xfff6efdc, 0xffa09478 },
        { "Steel",    0xff060708, 0xff111316, 0xff353a42, 0xff1a1d21, 0xff090a0c, 0xffe3eaf4, 0xff93a3b9, 0xff475364, 0xffffffff, 0xffeef1f5, 0xff8a929e },
    };
    return t;
}

// ---- the current palette (starts as "Midnight": black, midnight blue, baby blue) ------
inline juce::Colour bg0 { 0xff03050b }, bg1 { 0xff0a1226 };
inline juce::Colour metalHi { 0xff1d2d52 }, metalLo { 0xff0b1428 }, screen { 0xff050913 };
inline juce::Colour panel { 0xff0b1428 }, panel2 { 0xff142140 }, panelHi { 0xff28406e }, line { 0xff3b5688 };
inline juce::Colour accent { 0xff9fd8ff }, accent2 { 0xff5ea8ec }, accentDeep { 0xff1d4d8f }, hot { 0xffe9f7ff };
inline juce::Colour text { 0xffe6eefa }, dim { 0xff7c8fb0 };
inline juce::Colour good { 0xff7affc6 };

inline int currentScheme = 0;
inline juce::Colour customAccent { 0xff9fd8ff };

inline Scheme makeCustomScheme (juce::Colour a)
{
    const float h = a.getHue(), s = a.getSaturation(), v = a.getBrightness();
    const float tint = s < 0.12f ? 0.f : 1.f;                         // grey / white accents keep neutral metal
    auto hsv = [h] (float sat, float val) { return juce::Colour::fromHSV (h, sat, val, 1.f).getARGB(); };
    return { "Custom",
             hsv (0.45f * tint, 0.030f), hsv (0.42f * tint, 0.065f), hsv (0.38f * tint, 0.30f), hsv (0.45f * tint, 0.12f), hsv (0.50f * tint, 0.045f),
             a.getARGB(), hsv (s, juce::jlimit (0.25f, 1.f, v * 0.78f)), hsv (juce::jmax (0.35f, s * 0.8f), 0.42f),
             juce::Colour::fromHSV (h, 0.16f * tint, 1.f, 1.f).getARGB(), juce::Colour::fromHSV (h, 0.07f * tint, 0.95f, 1.f).getARGB(),
             hsv (0.25f * tint, 0.62f) };
}

inline void setPalette (const Scheme& s)
{
    bg0 = juce::Colour (s.bg0);          bg1 = juce::Colour (s.bg1);
    metalHi = juce::Colour (s.metalHi);  metalLo = juce::Colour (s.metalLo);  screen = juce::Colour (s.screen);
    accent = juce::Colour (s.accent);    accent2 = juce::Colour (s.accent2);
    accentDeep = juce::Colour (s.accentDeep);  hot = juce::Colour (s.hot);
    text = juce::Colour (s.text);        dim = juce::Colour (s.dim);

    panel   = metalLo;
    panel2  = metalHi.interpolatedWith (metalLo, 0.55f);
    panelHi = metalHi.brighter (0.30f);
    line    = metalHi.brighter (0.55f);
}

inline void applyScheme (int index)
{
    index = juce::jlimit (0, kCustomScheme, index);
    currentScheme = index;
    if (index == kCustomScheme) setPalette (makeCustomScheme (customAccent));
    else                        setPalette (schemeTable()[index]);
}

inline juce::String schemeName (int index)
{
    return index == kCustomScheme ? juce::String ("Custom") : juce::String (schemeTable()[juce::jlimit (0, kNumPresetSchemes - 1, index)].name);
}

// Anyone who draws with the palette can listen for changes.
struct Listener
{
    virtual ~Listener() = default;
    virtual void schemeChanged() = 0;
};
inline juce::ListenerList<Listener>& listeners() { static juce::ListenerList<Listener> l; return l; }

// The choice is stored per user (not per project or preset), so it is the same in every plug-in window.
inline juce::File settingsFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Insomnia Studio").getChildFile ("interface.txt");
}

inline void saveSettings()
{
    const auto f = settingsFile();
    f.getParentDirectory().createDirectory();
    f.replaceWithText ("scheme=" + schemeName (currentScheme) + "\ncustom=" + customAccent.toDisplayString (true) + "\n");
}

inline void loadSettings()
{
    static bool done = false;
    if (done) return;
    done = true;

    int idx = 0;
    const auto f = settingsFile();
    if (f.existsAsFile())
    {
        for (auto line_ : juce::StringArray::fromLines (f.loadFileAsString()))
        {
            const auto key = line_.upToFirstOccurrenceOf ("=", false, false).trim();
            const auto val = line_.fromFirstOccurrenceOf ("=", false, false).trim();
            if (key == "custom" && val.length() == 8) customAccent = juce::Colour::fromString (val);
            if (key == "scheme")
                for (int i = 0; i <= kCustomScheme; ++i)
                    if (schemeName (i).equalsIgnoreCase (val)) idx = i;
        }
    }
    applyScheme (idx);
}

inline void setScheme (int index)
{
    applyScheme (index);
    saveSettings();
    listeners().call (&Listener::schemeChanged);
}

inline void setCustomAccent (juce::Colour c)
{
    customAccent = c.withAlpha (1.f);
    setScheme (kCustomScheme);
}

// ---- fonts: Barlow Condensed, embedded --------------------------------------------------
struct Fonts : public juce::DeletedAtShutdown
{
    Fonts()
    {
        semi   = juce::Typeface::createSystemTypefaceFor (InsFontData::BarlowCondensedSemiBold_ttf, (size_t) InsFontData::BarlowCondensedSemiBold_ttfSize);
        medium = juce::Typeface::createSystemTypefaceFor (InsFontData::BarlowCondensedMedium_ttf, (size_t) InsFontData::BarlowCondensedMedium_ttfSize);
    }
    ~Fonts() override { if (instance == this) instance = nullptr; }

    static Fonts& get() { if (instance == nullptr) instance = new Fonts(); return *instance; }

    juce::Typeface::Ptr semi, medium;
    static inline Fonts* instance = nullptr;
};

constexpr float kFontScale = 1.12f;

inline juce::Font font (float height, bool bold = false)
{
    auto tf = bold ? Fonts::get().semi : Fonts::get().medium;
    if (tf == nullptr)
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    return juce::Font (juce::FontOptions (tf).withHeight (height * kFontScale));
}

// Small spaced-out capitals (labels, captions).
inline juce::Font caps (float height, bool bold = true, float tracking = 0.16f)
{
    return font (height, bold).withExtraKerningFactor (tracking);
}

inline juce::Colour grid() { return accent.withAlpha (0.12f); }

// Per-band colours used by the EQ display.
inline juce::Colour bandColour (int b)
{
    const float t = (float) juce::jlimit (0, 6, b) / 6.f;
    return (b % 2 == 0 ? accent : accent2.brighter (0.25f)).interpolatedWith (hot, 0.35f * t);
}

// ---- brushed metal, screws, LEDs ------------------------------------------------------------
inline const juce::Image& brushedTexture()
{
    static const juce::Image img = []
    {
        constexpr int N = 256;
        juce::Image im (juce::Image::ARGB, N, N, true);
        juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
        juce::Random rng (20241);
        std::vector<float> row ((size_t) N);
        float v = 0.5f;
        for (auto& r : row) { v = 0.55f * v + 0.45f * rng.nextFloat(); r = v; }
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
            {
                const float t = row[(size_t) y] * 0.62f + rng.nextFloat() * 0.38f;
                const float k = t - 0.5f;
                d.setPixelColour (x, y, k > 0.f ? juce::Colours::white.withAlpha (k * 0.20f)
                                                : juce::Colours::black.withAlpha (-k * 0.42f));
            }
        return im;
    }();
    return img;
}

// A raised brushed-metal plate.
inline void paintMetal (juce::Graphics& g, juce::Rectangle<float> r, float corner = 6.f, float texture = 0.60f)
{
    g.setGradientFill (juce::ColourGradient (metalHi, r.getX(), r.getY(), metalLo, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (r, corner);
    g.reduceClipRegion (clip);
    g.setTiledImageFill (brushedTexture(), (int) r.getX(), (int) r.getY(), texture);
    g.fillRect (r);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), r.getX(), r.getY(),
                                             juce::Colours::white.withAlpha (0.f), r.getX(), r.getY() + 22.f, false));
    g.fillRect (r.withHeight (22.f));
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.f), r.getX(), r.getBottom() - 30.f,
                                             juce::Colours::black.withAlpha (0.28f), r.getX(), r.getBottom(), false));
    g.fillRect (r.withTrimmedTop (r.getHeight() - 30.f));
    g.restoreState();

    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r.reduced (1.5f), juce::jmax (0.f, corner - 1.f), 1.f);
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.4f);
}

// Dark recessed glass (displays, value boxes, lists).
inline void paintWell (juce::Graphics& g, juce::Rectangle<float> r, float corner = 5.f)
{
    g.setGradientFill (juce::ColourGradient (screen.brighter (0.05f), r.getX(), r.getY(), screen.darker (0.35f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (r, corner);
    g.reduceClipRegion (clip);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), r.getX(), r.getY(),
                                             juce::Colours::black.withAlpha (0.f), r.getX(), r.getY() + 14.f, false));
    g.fillRect (r.withHeight (14.f));
    g.restoreState();

    g.setColour (juce::Colours::black.withAlpha (0.9f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.3f);
    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.drawRoundedRectangle (r.expanded (0.8f), corner + 0.8f, 1.f);
}

inline void drawScrew (juce::Graphics& g, juce::Point<float> c, float rad = 6.5f)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - rad - 1.2f, c.y - rad - 0.2f, (rad + 1.2f) * 2.f, (rad + 1.2f) * 2.f);
    g.setGradientFill (juce::ColourGradient (metalHi.brighter (0.55f).withAlpha (0.95f), c.x - rad * 0.5f, c.y - rad * 0.6f,
                                             bg0.withAlpha (0.98f), c.x + rad * 0.7f, c.y + rad * 0.9f, true));
    g.fillEllipse (c.x - rad, c.y - rad, rad * 2.f, rad * 2.f);

    // cross slot at a position-dependent angle so no two screws look alike
    const float ang = (float) (((int) (c.x * 7.f + c.y * 13.f)) % 90) * juce::MathConstants<float>::pi / 180.f;
    juce::Path slot;
    slot.addRectangle (-rad * 0.68f, -0.9f, rad * 1.36f, 1.8f);
    slot.addRectangle (-0.9f, -rad * 0.68f, 1.8f, rad * 1.36f);
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.fillPath (slot, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawEllipse (c.x - rad + 0.5f, c.y - rad + 0.5f, rad * 2.f - 1.f, rad * 2.f - 1.f, 1.f);
}

inline void drawScrews (juce::Graphics& g, juce::Rectangle<float> r, float inset = 14.f, float rad = 6.f)
{
    for (float x : { r.getX() + inset, r.getRight() - inset })
        for (float y : { r.getY() + inset, r.getBottom() - inset })
            drawScrew (g, { x, y }, rad);
}

// Round glowing lamp (power buttons). `c` is the centre, `rad` the radius of the lens.
inline void drawLed (juce::Graphics& g, juce::Point<float> c, float rad, bool on, bool hover = false, juce::Colour colour = {})
{
    const auto col = colour.isTransparent() ? accent : colour;
    if (on)
    {
        for (int i = 3; i >= 1; --i)                                    // glow
        {
            g.setColour (col.withAlpha (0.07f * (float) (4 - i) + (hover ? 0.05f : 0.f)));
            const float e = rad * (0.55f * (float) i + 0.3f);
            g.fillEllipse (c.x - rad - e, c.y - rad - e, (rad + e) * 2.f, (rad + e) * 2.f);
        }
    }
    g.setColour (juce::Colours::black.withAlpha (0.9f));                // bezel
    g.fillEllipse (c.x - rad - 2.5f, c.y - rad - 2.5f, (rad + 2.5f) * 2.f, (rad + 2.5f) * 2.f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawEllipse (c.x - rad - 2.5f, c.y - rad - 2.5f, (rad + 2.5f) * 2.f, (rad + 2.5f) * 2.f, 1.f);

    if (on)
        g.setGradientFill (juce::ColourGradient (hot, c.x - rad * 0.3f, c.y - rad * 0.4f, col.darker (0.15f), c.x + rad * 0.6f, c.y + rad * 0.8f, true));
    else
        g.setGradientFill (juce::ColourGradient (metalHi.brighter (hover ? 0.7f : 0.3f), c.x - rad * 0.3f, c.y - rad * 0.4f, bg0, c.x + rad * 0.6f, c.y + rad * 0.8f, true));
    g.fillEllipse (c.x - rad, c.y - rad, rad * 2.f, rad * 2.f);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.55f : 0.10f));
    g.fillEllipse (c.x - rad * 0.55f, c.y - rad * 0.75f, rad * 0.7f, rad * 0.4f);   // glint
}

// Soft glowing line (curves on the displays).
inline void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w = 2.f)
{
    g.setColour (c.withAlpha (0.10f));
    g.strokePath (p, juce::PathStrokeType (w + 9.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.withAlpha (0.20f));
    g.strokePath (p, juce::PathStrokeType (w + 4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// Engraved divider line.
inline void drawGroove (juce::Graphics& g, float x1, float y1, float x2, float y2)
{
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.drawLine (x1, y1, x2, y2, 1.f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawLine (x1 + (x1 == x2 ? 1.f : 0.f), y1 + (y1 == y2 ? 1.f : 0.f), x2 + (x1 == x2 ? 1.f : 0.f), y2 + (y1 == y2 ? 1.f : 0.f), 1.f);
}

// Small outline icon for every effect type, fitted into `r`.
inline juce::Path fxIcon (int type, juce::Rectangle<float> r)
{
    juce::Path p;
    const float l = r.getX(), t = r.getY(), w = r.getWidth(), h = r.getHeight();
    const float rgt = l + w, bot = t + h, mx = l + w * 0.5f, my = t + h * 0.5f;

    switch (type)
    {
        case kDynEQ:
            p.startNewSubPath (l, my + h * 0.2f);
            p.cubicTo (l + w * 0.3f, my + h * 0.2f, l + w * 0.3f, t, mx, t);
            p.cubicTo (l + w * 0.7f, t, l + w * 0.7f, my + h * 0.2f, rgt, my + h * 0.2f);
            break;
        case kCompressor:
            p.startNewSubPath (l, t);  p.lineTo (rgt, t);
            p.startNewSubPath (l, bot); p.lineTo (rgt, bot);
            p.startNewSubPath (l + w * 0.1f, t); p.lineTo (rgt - w * 0.1f, bot);
            p.startNewSubPath (rgt - w * 0.1f, t); p.lineTo (l + w * 0.1f, bot);
            break;
        case kDeEsser:
            for (int i = 0; i < 5; ++i)
            {
                const float x = l + w * (0.1f + 0.2f * (float) i);
                const float hh = h * (i == 2 ? 0.2f : (i == 1 || i == 3 ? 0.55f : 0.85f)) * 0.5f;
                p.startNewSubPath (x, my - hh); p.lineTo (x, my + hh);
            }
            break;
        case kReverb:
            for (int i = 1; i <= 3; ++i)
            {
                const float rad = h * 0.3f * (float) i;
                p.addCentredArc (l, my, rad, rad, 0.f, 0.25f * juce::MathConstants<float>::pi,
                                 0.75f * juce::MathConstants<float>::pi, true);
            }
            break;
        case kFlanger:
            for (int k = 0; k < 2; ++k)
            {
                const float off = k == 0 ? -h * 0.14f : h * 0.14f;
                p.startNewSubPath (l, my + off);
                p.cubicTo (l + w * 0.25f, my + off - h * 0.5f, l + w * 0.25f, my + off + h * 0.5f, mx, my + off);
                p.cubicTo (l + w * 0.75f, my + off - h * 0.5f, l + w * 0.75f, my + off + h * 0.5f, rgt, my + off);
            }
            break;
        case kConvolver:
            p.addEllipse (l + w * 0.1f, t + h * 0.1f, w * 0.8f, h * 0.8f);
            p.startNewSubPath (l + w * 0.3f, t + h * 0.3f); p.lineTo (l + w * 0.7f, t + h * 0.7f);
            p.startNewSubPath (l + w * 0.7f, t + h * 0.3f); p.lineTo (l + w * 0.3f, t + h * 0.7f);
            break;
        case kDelay:
            for (int i = 0; i < 4; ++i)
            {
                const float x = l + w * (0.08f + 0.28f * (float) i);
                const float hh = h * 0.5f * std::pow (0.62f, (float) i);
                p.startNewSubPath (x, my - hh); p.lineTo (x, my + hh);
            }
            break;
        case kNoiseGate:                       // a gate: signal passes through an opening in a wall
            p.startNewSubPath (l, my); p.lineTo (l + w * 0.34f, my);
            p.startNewSubPath (l + w * 0.34f, t); p.lineTo (l + w * 0.34f, my - h * 0.14f);
            p.startNewSubPath (l + w * 0.34f, bot); p.lineTo (l + w * 0.34f, my + h * 0.14f);
            p.startNewSubPath (l + w * 0.66f, t); p.lineTo (l + w * 0.66f, my - h * 0.14f);
            p.startNewSubPath (l + w * 0.66f, bot); p.lineTo (l + w * 0.66f, my + h * 0.14f);
            p.startNewSubPath (l + w * 0.66f, my); p.lineTo (rgt, my);
            break;
        case kChorus:                          // three detuned waves
            for (int k = -1; k <= 1; ++k)
            {
                const float off = (float) k * h * 0.2f, ph = (float) k * w * 0.07f;
                p.startNewSubPath (l, my + off);
                p.cubicTo (l + w * 0.2f + ph, my + off - h * 0.42f, l + w * 0.3f + ph, my + off - h * 0.42f, mx + ph, my + off);
                p.cubicTo (l + w * 0.7f + ph, my + off + h * 0.42f, l + w * 0.8f + ph, my + off + h * 0.42f, rgt, my + off);
            }
            break;
        case kLimiter:                         // a ceiling that squashes the peaks
            p.startNewSubPath (l, t + h * 0.18f); p.lineTo (rgt, t + h * 0.18f);
            p.startNewSubPath (l, bot);
            p.lineTo (l + w * 0.2f, my + h * 0.1f); p.lineTo (l + w * 0.3f, t + h * 0.22f); p.lineTo (l + w * 0.4f, t + h * 0.22f);
            p.lineTo (l + w * 0.5f, my + h * 0.2f); p.lineTo (l + w * 0.65f, t + h * 0.22f); p.lineTo (l + w * 0.75f, t + h * 0.22f);
            p.lineTo (rgt, bot);
            break;
        default:
            p.addEllipse (mx - w * 0.15f, my - h * 0.15f, w * 0.3f, h * 0.3f);
            break;
    }
    return p;
}

// Crescent moon + little star. `cut` must be the colour of whatever is behind the logo.
inline void drawMoon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour cut)
{
    g.setGradientFill (juce::ColourGradient (hot, r.getX(), r.getY(), accent2, r.getRight(), r.getBottom(), false));
    g.fillEllipse (r);
    g.setColour (cut);
    g.fillEllipse (r.translated (r.getWidth() * 0.26f, -r.getHeight() * 0.10f).reduced (r.getWidth() * 0.02f));

    const auto c = juce::Point<float> (r.getRight() + r.getWidth() * 0.02f, r.getY() + r.getHeight() * 0.30f);
    juce::Path star;
    star.startNewSubPath (c.x, c.y - 5.f);        star.lineTo (c.x + 1.3f, c.y - 1.3f); star.lineTo (c.x + 5.f, c.y);
    star.lineTo (c.x + 1.3f, c.y + 1.3f);         star.lineTo (c.x, c.y + 5.f);         star.lineTo (c.x - 1.3f, c.y + 1.3f);
    star.lineTo (c.x - 5.f, c.y);                 star.lineTo (c.x - 1.3f, c.y - 1.3f); star.closeSubPath();
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.fillPath (star);
}

} // namespace ins::theme
