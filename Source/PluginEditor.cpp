#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
constexpr int W = 1196, H = 836;                 // tamanho "nativo" do HUD (1:1 com os sprites)
constexpr float kPi = juce::MathConstants<float>::pi;

using juce::Colour;
using juce::Rectangle;

// ------------------------------------------------------------------ sprites
struct Assets
{
    juce::Image banner, headerRight, grassStrip, groundLong, framePanel, frameNotes,
        knobBlue, knobPurple, capBlue, capPurple, checkOff, checkOn, sliderThumb, sliderTrack,
        zoomIcon, btnMinus, btnPlus, btnInfo, btnRed, btnBlue, btnOrange, btnPurple,
        iconPiano, iconSave, iconTrash, iconPlay, cloud, starBig, starA, starB, flowerP,
        bushSmall, bushBig, fence, qblock, pipe, hills, clover;

    static juce::Image load (const char* base)
    {
        int size = 0;
        const juce::String res = juce::String (base) + "_png";
        const char* data = BinaryData::getNamedResource (res.toRawUTF8(), size);
        return data != nullptr ? juce::ImageFileFormat::loadFrom (data, (size_t) size) : juce::Image();
    }

    Assets()
    {
        banner = load ("banner");           headerRight = load ("header_right");
        grassStrip = load ("grass_strip");  groundLong = load ("ground_long");
        framePanel = load ("frame_panel");  frameNotes = load ("frame_notes");
        knobBlue = load ("knob_blue");      knobPurple = load ("knob_purple");
        capBlue = load ("knob_cap_blue");   capPurple = load ("knob_cap_purple");
        checkOff = load ("check_off");      checkOn = load ("check_on");
        sliderThumb = load ("slider_thumb"); sliderTrack = load ("slider_track");
        zoomIcon = load ("zoom_icon");      btnMinus = load ("btn_minus");   btnPlus = load ("btn_plus");
        btnInfo = load ("btn_info");        btnRed = load ("btn_red");       btnBlue = load ("btn_blue");
        btnOrange = load ("btn_orange");    btnPurple = load ("btn_purple");
        iconPiano = load ("icon_piano");    iconSave = load ("icon_save");
        iconTrash = load ("icon_trash");    iconPlay = load ("icon_play");
        cloud = load ("cloud");             starBig = load ("star_big");
        starA = load ("star_a");            starB = load ("star_b");         flowerP = load ("flower_p");
        bushSmall = load ("bush_small");    bushBig = load ("bush_big");     fence = load ("fence");
        qblock = load ("qblock");           pipe = load ("pipe");            hills = load ("hills");
        clover = load ("clover");
    }
};

void outlinedText (juce::Graphics& g, const juce::String& t, Rectangle<float> r, juce::Justification j,
                   float size, Colour fill = juce::Colours::white, Colour outline = Colour (0xff0b1633))
{
    g.setFont (juce::FontOptions (size, juce::Font::bold));
    g.setColour (outline);
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            if (dx != 0 || dy != 0) g.drawText (t, r.translated ((float) dx, (float) dy), j, false);
    g.setColour (fill);
    g.drawText (t, r, j, false);
}

// 3 fatias: bordas fixas e miolo esticado
void draw3 (juce::Graphics& g, const juce::Image& im, Rectangle<int> r, int cap = 26)
{
    if (! im.isValid()) return;
    const int iw = im.getWidth(), ih = im.getHeight();
    g.drawImage (im, r.getX(), r.getY(), cap, r.getHeight(), 0, 0, cap, ih);
    g.drawImage (im, r.getX() + cap, r.getY(), r.getWidth() - 2 * cap, r.getHeight(), cap, 0, iw - 2 * cap, ih);
    g.drawImage (im, r.getRight() - cap, r.getY(), cap, r.getHeight(), iw - cap, 0, cap, ih);
}

void drawImageAtCentre (juce::Graphics& g, const juce::Image& im, float cx, float cy, float scale = 1.f, float rot = 0.f)
{
    if (! im.isValid()) return;
    auto t = juce::AffineTransform::translation (-im.getWidth() * 0.5f, -im.getHeight() * 0.5f)
                 .scaled (scale).rotated (rot).translated (cx, cy);
    g.drawImageTransformed (im, t);
}

bool isBlackKey (int p) { const int pc = p % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

// ------------------------------------------------------------------ cabeçalho animado
class HeaderView : public juce::Component
{
public:
    explicit HeaderView (const Assets& a) : A (a) { setOpaque (true); }
    void tick (float time) { t = time; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        g.setGradientFill (juce::ColourGradient (Colour (0xff2b84d6), 0, 0, Colour (0xff9bd6f6), 0, h, false));
        g.fillAll();

        for (int i = 0; i < 4; ++i)   // nuvens
        {
            const float sc = 0.75f + 0.25f * (float) (i % 2);
            const float x = std::fmod (t * (9.f + 5.f * i) + i * 330.f, w + 260.f) - 220.f;
            g.setOpacity (0.9f);
            g.drawImageTransformed (A.cloud, juce::AffineTransform::scale (sc).translated (x, 4.f + (float) ((i * 23) % 38)));
        }
        g.setOpacity (1.f);

        g.drawImageAt (A.headerRight, W - A.headerRight.getWidth() - 4, 8);
        for (int x = 790; x < W; x += std::max (1, A.grassStrip.getWidth() - 2))
            g.drawImageAt (A.grassStrip, x, 72);

        // estrelas balançando
        const float sx[3] = { 826.f, 905.f, 1010.f };
        const float sy[3] = { 30.f, 40.f, 26.f };
        const juce::Image* st[3] = { &A.starBig, &A.starA, &A.starB };
        for (int i = 0; i < 3; ++i)
            drawImageAtCentre (g, *st[i], sx[i], sy[i] + std::sin (t * 2.2f + (float) i * 1.7f) * 5.f,
                               1.f + 0.12f * std::sin (t * 3.f + (float) i), std::sin (t * 1.6f + (float) i) * 0.12f);

        // bloco "?" que quica
        const float ph = std::fmod (t, 3.4f);
        const float bounce = ph < 0.4f ? std::sin (ph / 0.4f * kPi) * 12.f : 0.f;
        drawImageAtCentre (g, A.qblock, 770.f, 38.f - bounce);

        g.drawImageAt (A.banner, 6, 0);

        // brilho passando pelo logo
        {
            const float p = std::fmod (t, 4.8f) / 1.2f;
            if (A.banner.isValid() && p < 1.f)
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (A.banner, juce::AffineTransform::translation (6.f, 0.f));
                const float x = -60.f + p * ((float) A.banner.getWidth() + 120.f);
                juce::Path band;
                band.addQuadrilateral (x, 0, x + 46, 0, x + 12, h, x - 34, h);
                g.setColour (juce::Colours::white.withAlpha (0.35f));
                g.fillPath (band);
            }
        }
    }

private:
    const Assets& A;
    float t = 0.f;
};

// ------------------------------------------------------------------ céu do painel (+ rótulos fixos)
class PanelSky : public juce::Component
{
public:
    explicit PanelSky (const Assets& a) : A (a) { setOpaque (true); }
    void tick (float time) { t = time; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        juce::ColourGradient gr (Colour (0xff2a78cc), 0, 0, Colour (0xffa5defa), 0, h, false);
        gr.addColour (0.45, Colour (0xff5aaee9));
        g.setGradientFill (gr);
        g.fillAll();

        for (int i = 0; i < 3; ++i)
        {
            const float sc = 0.55f + 0.2f * (float) i;
            const float x = std::fmod (t * (5.f + 3.f * i) + i * 140.f, w + 220.f) - 190.f;
            g.setOpacity (0.8f);
            g.drawImageTransformed (A.cloud, juce::AffineTransform::scale (sc).translated (x, 215.f + 120.f * (float) i));
        }
        g.setOpacity (1.f);

        const float sx[3] = { 14.f, 158.f, 292.f }, sy[3] = { 121.f, 124.f, 125.f };
        for (int i = 0; i < 3; ++i)
            drawImageAtCentre (g, A.starBig, sx[i], sy[i] + std::sin (t * 2.4f + (float) i * 2.f) * 4.f,
                               0.75f + 0.1f * std::sin (t * 3.4f + (float) i), std::sin (t * 1.8f + (float) i) * 0.15f);

        // rótulos (coordenadas locais = coordenadas do HUD - (870,110))
        outlinedText (g, "GAIN", { 79.f - 50.f, 14.f, 100.f, 22.f }, juce::Justification::centred, 17.f);
        outlinedText (g, "RANGE (limiar)", { 229.f - 70.f, 14.f, 140.f, 22.f }, juce::Justification::centred, 17.f);
        outlinedText (g, juce::String::fromUTF8 ("NOTA MÍNIMA"), { 57.f, 182.f, 200.f, 16.f }, juce::Justification::centredLeft, 13.f);
        outlinedText (g, "POLIFONIA (vozes)", { 57.f, 230.f, 220.f, 16.f }, juce::Justification::centredLeft, 13.f);
        outlinedText (g, juce::String::fromUTF8 ("PRECISÃO (certeza mínima)"), { 57.f, 278.f, 240.f, 16.f }, juce::Justification::centredLeft, 13.f);
        outlinedText (g, "ZOOM", { 12.f, 392.f, 60.f, 22.f }, juce::Justification::centredLeft, 15.f);
        g.drawImageAt (A.zoomIcon, 66, 391);

        // ícone nota musical
        {
            const float x = 14.f, y = 184.f;
            juce::Path p;
            p.addEllipse (x, y + 18, 13, 10); p.addEllipse (x + 17, y + 14, 13, 10);
            p.addRectangle (x + 10, y + 2, 3.5f, 20.f); p.addRectangle (x + 27, y - 2, 3.5f, 20.f);
            p.addQuadrilateral (x + 10, y + 2, x + 30.5f, y - 2, x + 30.5f, y + 4, x + 10, y + 8);
            g.setColour (Colour (0xff0b1633)); g.strokePath (p, juce::PathStrokeType (3.f));
            g.setColour (Colour (0xff4fc3ff)); g.fillPath (p);
        }
        // ícone pessoas
        {
            const float cx = 28.f, cy = 246.f;
            juce::Path p;
            p.addEllipse (cx - 18, cy - 8, 12, 12); p.addEllipse (cx + 6, cy - 8, 12, 12); p.addEllipse (cx - 7, cy - 13, 14, 14);
            p.addRoundedRectangle (cx - 22, cy + 5, 16, 10, 4); p.addRoundedRectangle (cx + 6, cy + 5, 16, 10, 4);
            p.addRoundedRectangle (cx - 11, cy + 2, 22, 13, 5);
            g.setColour (Colour (0xff3a2300)); g.strokePath (p, juce::PathStrokeType (3.f));
            g.setColour (Colour (0xffffc233)); g.fillPath (p);
        }
        // ícone alvo (precisão)
        {
            const float cx = 28.f, cy = 296.f;
            g.setColour (Colour (0xff0b1633)); g.fillEllipse (cx - 16, cy - 16, 32, 32);
            g.setColour (Colour (0xfff2f7ff)); g.fillEllipse (cx - 14, cy - 14, 28, 28);
            g.setColour (Colour (0xffe23b3b)); g.fillEllipse (cx - 10, cy - 10, 20, 20);
            g.setColour (Colour (0xfff2f7ff)); g.fillEllipse (cx - 6, cy - 6, 12, 12);
            g.setColour (Colour (0xffe23b3b)); g.fillEllipse (cx - 3, cy - 3, 6, 6);
        }
    }

private:
    const Assets& A;
    float t = 0.f;
};

// ------------------------------------------------------------------ knob (tampa desenhada, giro suave)
class KnobComp : public juce::Component, private juce::Timer
{
public:
    KnobComp (juce::RangedAudioParameter& p, const juce::Image& base, juce::Point<float> centre, float capRadius,
              Colour capLight, Colour capDark, const juce::String& suffixText, std::function<void()> onChange)
        : param (p), baseImg (base), c (centre), radius (capRadius), light (capLight), dark (capDark),
          suffix (suffixText), changed (std::move (onChange)),
          att (p, [this] (float v) { paramChanged (v); })
    {
        setSize (base.getWidth(), base.getHeight() + 30);
        att.sendInitialUpdate();
        shown = target;
    }

    void paint (juce::Graphics& g) override
    {
        g.drawImageAt (baseImg, 0, 0);
        const float ang = (-135.f + shown * 270.f) * kPi / 180.f;
        const float end = 135.f * kPi / 180.f;

        // trecho do anel ainda não "preenchido" fica escuro
        if (ang < end - 0.01f)
        {
            juce::Path dim;
            dim.addCentredArc (c.x, c.y, 42.5f, 42.5f, 0.f, ang, end, true);
            g.setColour (Colour (0xe40a1230));
            g.strokePath (dim, juce::PathStrokeType (9.5f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }
        // "LED" na ponta do trecho preenchido
        {
            const float lx = c.x + std::sin (ang) * 42.5f, ly = c.y - std::cos (ang) * 42.5f;
            g.setColour (juce::Colours::white.withAlpha (dragging ? 0.55f : 0.30f));
            g.fillEllipse (lx - 5.5f, ly - 5.5f, 11.f, 11.f);
            g.setColour (juce::Colours::white);
            g.fillEllipse (lx - 2.8f, ly - 2.8f, 5.6f, 5.6f);
        }

        // tampa (domo): corpo, borda, ponteiro que gira e brilho FIXO (a luz não gira junto)
        g.setColour (Colour (0xff04101f)); g.fillEllipse (c.x - radius - 1.5f, c.y - radius - 1.5f, 2 * radius + 3.f, 2 * radius + 3.f);
        juce::ColourGradient body (light, c.x - radius * 0.35f, c.y - radius * 0.45f, dark, c.x + radius * 0.7f, c.y + radius * 0.8f, true);
        g.setGradientFill (body);
        g.fillEllipse (c.x - radius, c.y - radius, 2 * radius, 2 * radius);
        g.setColour (juce::Colours::white.withAlpha (hover || dragging ? 0.22f : 0.12f));
        g.drawEllipse (c.x - radius + 5.f, c.y - radius + 5.f, 2 * radius - 10.f, 2 * radius - 10.f, 1.5f);

        const float px0 = c.x + std::sin (ang) * radius * 0.30f, py0 = c.y - std::cos (ang) * radius * 0.30f;
        const float px1 = c.x + std::sin (ang) * radius * 0.86f, py1 = c.y - std::cos (ang) * radius * 0.86f;
        g.setColour (Colour (0xff04101f).withAlpha (0.8f));
        g.drawLine (px0, py0, px1, py1, 6.f);
        g.setColour (juce::Colours::white);
        g.drawLine (px0, py0, px1, py1, 3.6f);

        g.setColour (juce::Colours::white.withAlpha (0.20f));
        g.fillEllipse (c.x - radius * 0.62f, c.y - radius * 0.80f, radius * 0.70f, radius * 0.34f);

        auto pill = Rectangle<float> (6.f, (float) baseImg.getHeight() + 4.f, (float) getWidth() - 12.f, 22.f);
        g.setColour (Colour (0xff0d1836)); g.fillRoundedRectangle (pill, 6.f);
        g.setColour (dragging ? Colour (0xfff5a623) : Colour (0xff2c4b8f)); g.drawRoundedRectangle (pill, 6.f, 1.5f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.f, juce::Font::bold));
        g.drawText (juce::String (value, 1) + suffix, pill, juce::Justification::centred);
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = true; att.beginGesture(); startNorm = target;
        e.source.enableUnboundedMouseMovement (true);          // arrasta sem "bater" na borda da tela
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float k = e.mods.isShiftDown() ? 900.f : 220.f;  // Shift = ajuste fino
        const float n = juce::jlimit (0.f, 1.f, startNorm - (float) e.getDistanceFromDragStartY() / k);
        att.setValueAsPartOfGesture (param.convertFrom0to1 (n));
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        e.source.enableUnboundedMouseMovement (false);
        dragging = false; att.endGesture(); repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        att.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.f, 1.f, target + w.deltaY * 0.12f)));
    }

private:
    void paramChanged (float v)
    {
        value = v; target = param.convertTo0to1 (v);
        if (dragging) shown = target;                           // enquanto arrasta: sem atraso
        else if (std::abs (shown - target) > 0.001f) { lastTick = juce::Time::getMillisecondCounterHiRes(); startTimerHz (60); }
        repaint();
        if (changed) changed();
    }
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jlimit (0.001, 0.05, (now - lastTick) / 1000.0);
        lastTick = now;
        shown += (target - shown) * (1.f - std::exp (-dt * 20.f));     // suavização independente da taxa de quadros
        if (std::abs (shown - target) < 0.0015f) { shown = target; stopTimer(); }
        repaint();
    }

    juce::RangedAudioParameter& param;
    juce::Image baseImg;
    juce::Point<float> c;
    float radius;
    Colour light, dark;
    juce::String suffix;
    std::function<void()> changed;
    float value = 0.f, target = 0.f, shown = 0.f, startNorm = 0.f;
    double lastTick = 0.0;
    bool hover = false, dragging = false;
    juce::ParameterAttachment att;
};

// ------------------------------------------------------------------ slider horizontal
class SliderComp : public juce::Component
{
public:
    SliderComp (juce::RangedAudioParameter& p, const Assets& a, Colour fillTop, Colour fillBottom,
                const juce::String& suffixText, std::function<void()> onChange)
        : param (p), A (a), top (fillTop), bottom (fillBottom), suffix (suffixText), changed (std::move (onChange)),
          att (p, [this] (float v) { value = v; norm = param.convertTo0to1 (v); repaint(); if (changed) changed(); })
    {
        att.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        const float pillW = 68.f;
        const float tx0 = 4.f, tx1 = (float) getWidth() - pillW - 10.f, cy = (float) getHeight() * 0.5f;
        const float th = 12.f;
        Rectangle<float> track (tx0, cy - th * 0.5f, tx1 - tx0, th);
        g.drawImage (A.sliderTrack, track.toNearestInt().toFloat(), juce::RectanglePlacement::stretchToFit);

        const float thumbX = tx0 + 12.f + norm * (tx1 - tx0 - 24.f);
        Rectangle<float> fill (tx0 + 1.f, track.getY() + 1.f, thumbX - tx0, th - 2.f);
        g.setGradientFill (juce::ColourGradient (top, 0, fill.getY(), bottom, 0, fill.getBottom(), false));
        g.fillRoundedRectangle (fill, 5.f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.fillRect (fill.getX() + 4.f, fill.getY() + 1.f, fill.getWidth() - 6.f, 2.f);

        const float sc = (dragging ? 0.82f : (hover ? 0.78f : 0.72f));
        drawImageAtCentre (g, A.sliderThumb, thumbX, cy, sc);

        auto pill = Rectangle<float> ((float) getWidth() - pillW, cy - 12.f, pillW, 24.f);
        g.setColour (Colour (0xff0d1836)); g.fillRoundedRectangle (pill, 6.f);
        g.setColour (Colour (0xff2c4b8f)); g.drawRoundedRectangle (pill, 6.f, 1.5f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.f, juce::Font::bold));
        g.drawText (juce::String ((int) std::lround (value)) + suffix, pill, juce::Justification::centred);
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { dragging = true; att.beginGesture(); setFromX (e.position.x); }
    void mouseDrag (const juce::MouseEvent& e) override { setFromX (e.position.x); }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; att.endGesture(); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
    }

private:
    void setFromX (float x)
    {
        const float tx0 = 4.f, tx1 = (float) getWidth() - 68.f - 10.f;
        const float n = juce::jlimit (0.f, 1.f, (x - tx0 - 12.f) / (tx1 - tx0 - 24.f));
        att.setValueAsPartOfGesture (param.convertFrom0to1 (n));
    }

    juce::RangedAudioParameter& param;
    const Assets& A;
    Colour top, bottom;
    juce::String suffix;
    std::function<void()> changed;
    float value = 0.f, norm = 0.f;
    bool hover = false, dragging = false;
    juce::ParameterAttachment att;
};

// ------------------------------------------------------------------ seletor de modo (Auto / Melodia / Baixo / Acordes)
class ModeSelector : public juce::Component
{
public:
    ModeSelector (juce::RangedAudioParameter& p, std::function<void()> onChange)
        : param (p), changed (std::move (onChange)),
          att (p, [this] (float v) { index = (int) std::lround (v); repaint(); if (changed) changed(); })
    {
        att.sendInitialUpdate();
    }
    void paint (juce::Graphics& g) override
    {
        const char* names[4] = { "AUTO", "MELODIA", "BAIXO", "ACORDES" };
        const float w = (float) getWidth() / 4.f, h = (float) getHeight();
        for (int i = 0; i < 4; ++i)
        {
            Rectangle<float> r (i * w + 1.5f, 1.5f, w - 3.f, h - 3.f);
            const bool sel = i == index;
            if (sel)
            {
                g.setGradientFill (juce::ColourGradient (Colour (0xffffc440), 0, r.getY(), Colour (0xfff08a10), 0, r.getBottom(), false));
                g.fillRoundedRectangle (r, 7.f);
                g.setColour (Colour (0xff7a3d00)); g.drawRoundedRectangle (r, 7.f, 1.5f);
            }
            else
            {
                g.setColour (i == hoverIdx ? Colour (0xff1c3470) : Colour (0xff0d1836)); g.fillRoundedRectangle (r, 7.f);
                g.setColour (Colour (0xff2c4b8f)); g.drawRoundedRectangle (r, 7.f, 1.5f);
            }
            outlinedText (g, names[i], r, juce::Justification::centred, 12.f,
                          sel ? juce::Colours::white : Colour (0xffcfe3ff), sel ? Colour (0xff6b3500) : Colour (0xff050c1e));
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { setHover (indexAt (e.position.x)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (contains (e.getPosition())) att.setValueAsCompleteGesture ((float) indexAt (e.position.x));
    }
private:
    int indexAt (float x) const { return juce::jlimit (0, 3, (int) (x / ((float) getWidth() / 4.f))); }
    void setHover (int i) { if (i != hoverIdx) { hoverIdx = i; repaint(); } }
    juce::RangedAudioParameter& param;
    std::function<void()> changed;
    int index = 0, hoverIdx = -1;
    juce::ParameterAttachment att;
};

// ------------------------------------------------------------------ checkbox
class CheckComp : public juce::Component
{
public:
    CheckComp (juce::RangedAudioParameter& p, const Assets& a, const juce::String& text)
        : param (p), A (a), label (text), att (p, [this] (float v) { on = v > 0.5f; repaint(); })
    {
        att.sendInitialUpdate();
    }
    void paint (juce::Graphics& g) override
    {
        const auto& im = on ? A.checkOn : A.checkOff;
        drawImageAtCentre (g, im, 18.f, (float) getHeight() * 0.5f, hover ? 0.66f : 0.60f);
        outlinedText (g, label, { 40.f, 0.f, (float) getWidth() - 40.f, (float) getHeight() }, juce::Justification::centredLeft, 14.f);
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (contains (e.getPosition())) att.setValueAsCompleteGesture (on ? 0.f : 1.f);
    }
private:
    juce::RangedAudioParameter& param;
    const Assets& A;
    juce::String label;
    bool on = false, hover = false;
    juce::ParameterAttachment att;
};

// ------------------------------------------------------------------ botão (sprite 3 fatias)
// As variações (normal / hover / pressionado / desabilitado) são geradas a partir do próprio sprite,
// então o brilho segue exatamente a forma chanfrada do botão.
juce::Image tintImage (const juce::Image& src, float factor, float alphaMul, int add = 0)
{
    juce::Image out = src.createCopy();
    juce::Image::BitmapData bd (out, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < bd.height; ++y)
        for (int x = 0; x < bd.width; ++x)
        {
            auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y));
            if (p->getAlpha() == 0) continue;
            p->unpremultiply();
            const int r = juce::jmin (255, (int) (p->getRed() * factor) + add);
            const int g = juce::jmin (255, (int) (p->getGreen() * factor) + add);
            const int b = juce::jmin (255, (int) (p->getBlue() * factor) + add);
            p->setARGB ((juce::uint8) (p->getAlpha() * alphaMul), (juce::uint8) r, (juce::uint8) g, (juce::uint8) b);
            p->premultiply();
        }
    return out;
}

class ButtonComp : public juce::Component
{
public:
    ButtonComp (const juce::Image& base, int capWidth) : sprite (base), cap (capWidth) {}

    std::function<void()> onClick, onDisabledClick;
    std::function<void (juce::Graphics&, Rectangle<float>)> drawIcon;
    juce::String text;
    float fontSize = 18.f;
    float glow = 0.f;            // 0..1: brilho pulsante (ex.: gravando)
    bool iconOnly = false;       // sem 3 fatias: estica a imagem inteira

    void setEnabledLook (bool e) { if (e != enabledLook) { enabledLook = e; repaint(); } }
    bool isEnabledLook() const { return enabledLook; }

    void resized() override { cacheValid = false; }

    void paint (juce::Graphics& g) override
    {
        buildCache();
        const bool en = enabledLook;
        const juce::Image& im = ! en ? disabledImg : (down ? downImg : (hover ? hoverImg : normalImg));
        const int off = (down && en) ? 2 : 0;
        g.drawImageAt (im, 0, off);
        if (glow > 0.f && en)
        {
            g.setOpacity (0.6f * glow);
            g.drawImageAt (hoverImg, 0, off);
            g.setOpacity (1.f);
        }

        Rectangle<float> inner (0.f, (float) off, (float) getWidth(), (float) getHeight() - 3.f);
        float textLeft = inner.getX();
        if (drawIcon)
        {
            const float s = std::min (inner.getHeight() - 14.f, 40.f);
            Rectangle<float> ir (inner.getX() + 16.f, inner.getCentreY() - s * 0.5f, s, s);
            {
                juce::Graphics::ScopedSaveState ss (g);
                if (! en) g.setOpacity (0.55f);
                drawIcon (g, ir);
            }
            textLeft = ir.getRight();
        }
        if (text.isNotEmpty())
            outlinedText (g, text, { textLeft, inner.getY() - 1.f, inner.getRight() - textLeft - 6.f, inner.getHeight() },
                          juce::Justification::centred, fontSize,
                          en ? juce::Colours::white : juce::Colours::white.withAlpha (0.6f),
                          en ? Colour (0xff0b1633) : Colour (0xff0b1633).withAlpha (0.6f));
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; down = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool inside = down && contains (e.getPosition());
        down = false; repaint();
        if (! inside) return;
        if (enabledLook) { if (onClick) onClick(); }
        else if (onDisabledClick) onDisabledClick();
    }

protected:
    void buildCache()
    {
        if (cacheValid || getWidth() < 4 || getHeight() < 6) return;
        const int w = getWidth(), h = getHeight() - 3;
        normalImg = juce::Image (juce::Image::ARGB, w, h, true);
        {
            juce::Graphics tg (normalImg);
            if (iconOnly) tg.drawImage (sprite, 0, 0, w, h, 0, 0, sprite.getWidth(), sprite.getHeight());
            else draw3 (tg, sprite, { 0, 0, w, h }, cap);
        }
        hoverImg = tintImage (normalImg, 1.16f, 1.f, 10);
        downImg = tintImage (normalImg, 0.82f, 1.f);
        disabledImg = tintImage (normalImg, 0.5f, 0.78f);
        cacheValid = true;
    }

    bool hover = false, down = false, enabledLook = true, cacheValid = false;
    juce::Image sprite, normalImg, hoverImg, downImg, disabledImg;
    int cap;
};

class DragButton : public ButtonComp
{
public:
    DragButton (const juce::Image& base, MelodyGrabberProcessor& p) : ButtonComp (base, 26), proc (p) {}
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! enabledLook || e.getDistanceFromDragStart() < 6 || dragging) return;
        auto f = proc.exportMidi();
        if (! f.existsAsFile()) return;
        dragging = true; down = false; hover = false; repaint();
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                   [this] { dragging = false; down = false; hover = false; repaint(); });
    }
private:
    MelodyGrabberProcessor& proc;
    bool dragging = false;
};

// ------------------------------------------------------------------ área de notas (piano roll ao vivo)
class NoteView : public juce::Component
{
public:
    explicit NoteView (MelodyGrabberProcessor& p) : proc (p) { setOpaque (true); }

    void setNotes (std::vector<mg::NoteEvent> n, float nowT, double dur, double bpmValue)
    {
        // preserva o "nascimento" das notas já conhecidas (mesmo pitch, início parecido) para o fade-in não piscar
        std::vector<std::vector<std::pair<double, float>>> old (128);
        for (auto& v : vis) old[(size_t) v.n.pitch].push_back ({ v.n.startSec, v.born });
        const bool bulk = vis.empty() && n.size() > 12;
        std::vector<Vis> nv;
        nv.reserve (n.size());
        for (auto& x : n)
        {
            float born = bulk ? -100.f : nowT;
            double bd = 0.12;
            for (auto& e : old[(size_t) x.pitch])
            {
                const double d = std::abs (e.first - x.startSec);
                if (d < bd) { bd = d; born = e.second; }
            }
            if (born > nowT - 0.001f) fadeUntil = nowT + 0.3f;
            nv.push_back ({ x, born });
        }
        vis = std::move (nv);
        duration = dur; bpm = bpmValue;
        updateRangeTarget();
        dirty = true;
    }

    int noteCount() const { return (int) vis.size(); }

    void clearView()
    {
        vis.clear();
        loF = tLo = 48.f; hiF = tHi = 84.f; scrollSec = 0.0; needleInit = false; lag = 0.12; duration = 0.0; bpm = 0.0;
        dirty = true;
    }
    void zoomBy (double f) { ppsTarget = juce::jlimit (12.0, 900.0, ppsTarget * f); }

    void tick (float dt, float time)
    {
        t = time;
        const bool rec = proc.isRecording(), prev = proc.isPreviewing();

        // agulha: avança com o relógio e é corrigida suavemente pelo valor real do áudio
        const double raw = rec ? proc.getRecordedSeconds() : (prev ? proc.getPreviewPosition() : -1.0);
        if (raw < 0.0) { needle = -1.0; needleInit = false; }
        else
        {
            if (! needleInit || std::abs (needle - raw) > 0.5) { needle = raw; needleInit = true; }
            else { needle += dt; needle += (raw - needle) * (1.0 - std::exp (-dt * 6.0)); }
        }
        if (rec)
        {
            const double want = std::max (0.0, needle - proc.getAnalyzedSeconds());
            lag += (want - lag) * (1.0 - std::exp (-dt * 4.0));
        }

        // zoom do piano (faixa de notas) suave
        if (rec) updateRangeTarget();
        const float k = 1.f - std::exp (-dt * 7.f);
        const float pl = loF, ph = hiF;
        loF += (tLo - loF) * k; hiF += (tHi - hiF) * k;
        if (std::abs (tLo - loF) < 0.02f) loF = tLo;
        if (std::abs (tHi - hiF) < 0.02f) hiF = tHi;
        const bool rangeMoving = pl != loF || ph != hiF;

        // zoom horizontal suave
        const double pp = pps;
        pps += (ppsTarget - pps) * (1.0 - std::exp (-(double) dt * 10.0));
        if (std::abs (ppsTarget - pps) < 0.05) pps = ppsTarget;
        bool scrollMoving = pp != pps;

        // rolagem contínua acompanhando a agulha
        if (needle >= 0.0)
        {
            const double vis_ = (getWidth() - kKeyW) / pps;
            const double nx = needle - scrollSec;
            const double old = scrollSec;
            if (nx > vis_ * 0.62) scrollSec = needle - vis_ * 0.62;
            else if (nx < 0.0) scrollSec += (std::max (0.0, needle - vis_ * 0.1) - scrollSec) * (1.0 - std::exp (-(double) dt * 8.0));
            scrollMoving = scrollMoving || old != scrollSec;
        }

        if (needle >= 0.0 || proc.isAnalyzing() || rangeMoving || scrollMoving || time < fadeUntil || dirty)
        {
            dirty = false;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const int w = getWidth(), h = getHeight();
        const float rowsF = hiF - loF + 1.f;
        const float rowH = (float) h / rowsF;
        auto yOf = [&] (int p) { return (hiF - (float) p) * rowH; };
        const double x0 = kKeyW - scrollSec;
        const double ppsNow = pps;
        const int pLo = std::max (mg::kLowNote, (int) std::floor (loF) - 1), pHi = std::min (mg::kHighNote, (int) std::ceil (hiF) + 1);

        g.fillAll (Colour (0xff171a26));
        for (int p = pLo; p <= pHi; ++p)
        {
            const float y = yOf (p);
            g.setColour (isBlackKey (p) ? Colour (0xff141622) : Colour (0xff1d2030));
            g.fillRect ((float) kKeyW, y, (float) (w - kKeyW), rowH);
            if (p % 12 == 0) { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect ((float) kKeyW, y + rowH - 1.f, (float) (w - kKeyW), 1.f); }
        }

        // grade de tempo
        const double xs = x0 - 0.0;
        g.setFont (11.f);
        const int s0 = std::max (0, (int) std::floor (scrollSec)), s1 = (int) std::ceil (scrollSec + (w - kKeyW) / ppsNow) + 1;
        for (int sec = s0; sec <= s1; ++sec)
        {
            const float x = (float) (xs + sec * ppsNow);
            if (x < kKeyW || x > w) continue;
            g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRect (x, 0.f, 1.f, (float) h);
            g.setColour (juce::Colours::white.withAlpha (0.35f)); g.drawText (juce::String (sec) + "s", (int) x + 3, h - 16, 40, 12, juce::Justification::left);
        }
        if (bpm > 0.0)
        {
            const double beat = 60.0 / bpm;
            for (int i = std::max (0, (int) (scrollSec / beat) - 1); i * beat <= scrollSec + (w - kKeyW) / ppsNow + beat; ++i)
            {
                const float x = (float) (xs + i * beat * ppsNow);
                if (x < kKeyW || x > w) continue;
                g.setColour (Colour (0xfff5a623).withAlpha (i % 4 == 0 ? 0.28f : 0.10f));
                g.fillRect (x, 14.f, 1.f, (float) h - 14.f);
            }
        }

        // notas
        const bool rec = proc.isRecording();
        const double analyzed = proc.getAnalyzedSeconds();
        const double frontier = rec ? std::max (0.0, needle - lag) : -1.0;
        std::vector<char> active ((size_t) (mg::kHighNote + 2), 0);
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (kKeyW, 0, w - kKeyW, h);
            for (auto& v : vis)
            {
                const auto& n = v.n;
                double end = n.startSec + n.lengthSec;
                if (rec && end >= analyzed - 0.04) end = std::max (end, frontier);          // ponta da nota cresce junto com a agulha
                const float x = (float) (xs + n.startSec * ppsNow);
                const float nw = std::max (4.f, (float) ((end - n.startSec) * ppsNow));
                if (x + nw < kKeyW || x > w) continue;

                const float age = t - v.born;
                const float f = juce::jlimit (0.f, 1.f, age / 0.22f);
                const float ease = f * f * (3.f - 2.f * f);
                const float hh = std::max (3.f, rowH - 2.f);
                const float hs = hh * (0.55f + 0.45f * ease);
                Rectangle<float> r (x, yOf (n.pitch) + 1.f + (hh - hs) * 0.5f, nw, hs);

                const bool on = needle >= 0.0 && needle >= n.startSec && needle <= end + 0.04;
                if (on) active[(size_t) n.pitch] = 1;
                const float vel = 0.7f + 0.3f * (float) n.velocity / 127.f;
                if (on)
                {
                    g.setColour (Colour (0xffb8fff0).withAlpha (0.16f + 0.14f * (0.5f + 0.5f * std::sin (t * 14.f))));
                    g.fillRect (r.expanded (2.f));
                }
                const float ca = (0.45f + 0.55f * n.confidence) * (0.3f + 0.7f * ease);
                g.setColour (Colour (0xff2fcfb6).withMultipliedBrightness (vel).withAlpha (ca));
                g.fillRect (r);
                g.setColour (Colour (0xff7ff5e1).withMultipliedBrightness (vel).withAlpha (ca));
                g.fillRect (r.withHeight (std::max (1.f, r.getHeight() * 0.42f)));
                g.setColour (Colour (0xff0a4d46).withAlpha (ca)); g.drawRect (r, 1.f);
                if (rec && end >= frontier - 0.02 && end <= frontier + 0.02 + 1.0 / ppsNow)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.9f));
                    g.fillRect (r.getRight() - 2.f, r.getY(), 2.f, r.getHeight());
                }
            }

            // agulha
            if (needle >= 0.0)
            {
                const float x = (float) (xs + needle * ppsNow);
                const Colour c = rec ? Colour (0xffff4b4b) : Colour (0xffffffff);
                g.setColour (c.withAlpha (0.22f)); g.fillRect (x - 3.f, 0.f, 7.f, (float) h);
                g.setColour (c); g.fillRect (x - 1.f, 0.f, 2.f, (float) h);
                juce::Path head; head.addTriangle (x - 7.f, 0.f, x + 7.f, 0.f, x, 12.f);
                g.fillPath (head);
            }
        }

        // teclado
        for (int p = pLo; p <= pHi; ++p)
        {
            const bool black = isBlackKey (p);
            const float y = yOf (p);
            const bool on = active[(size_t) p] != 0;
            const Colour white = on ? Colour (0xff5eead4) : Colour (0xfff2f2f2);
            const Colour dark = on ? Colour (0xff3fd0bb) : Colour (0xff15171f);
            g.setColour (black ? white : white); g.fillRect (0.f, y, (float) kKeyW, rowH);
            if (black) { g.setColour (dark); g.fillRect (0.f, y + 1.f, kKeyW * 0.64f, std::max (1.f, rowH - 2.f)); }
            g.setColour (Colour (0xff000000).withAlpha (0.45f));
            g.fillRect (0.f, y, (float) kKeyW, 1.f);
            if (p % 12 == 0)
            {
                g.setColour (Colour (0xff10131c));
                g.setFont (juce::FontOptions (juce::jlimit (9.f, 13.f, rowH + 3.f), juce::Font::bold));
                g.drawText ("C" + juce::String (p / 12), kKeyW - 28, (int) y, 26, (int) rowH + 1, juce::Justification::centredRight);
            }
        }

        drawOverlays (g, w);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wd) override
    {
        if (e.mods.isCtrlDown() || e.mods.isCommandDown()) { zoomBy (wd.deltaY > 0 ? 1.15 : 1.0 / 1.15); return; }
        const float d = std::abs (wd.deltaX) > 0.f ? wd.deltaX : wd.deltaY;
        scrollSec = std::max (0.0, scrollSec - d * 400.0 / pps);
        dirty = true;
    }
    void mouseDown (const juce::MouseEvent&) override { dragStart = scrollSec; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (proc.isRecording()) return;
        scrollSec = std::max (0.0, dragStart - e.getDistanceFromDragStartX() / pps);
        dirty = true;
    }

private:
    struct Vis { mg::NoteEvent n; float born; };
    static constexpr int kKeyW = 56;

    void updateRangeTarget()
    {
        if (vis.empty()) { if (! proc.isRecording()) { tLo = 48.f; tHi = 84.f; } return; }
        const bool rec = proc.isRecording();
        int lo = 1000, hi = -1;
        for (auto& v : vis) { lo = std::min (lo, v.n.pitch); hi = std::max (hi, v.n.pitch); }
        const int margin = rec ? 5 : 3;
        float wl = (float) std::max (mg::kLowNote, lo - margin), wh = (float) std::min (mg::kHighNote, hi + margin);
        if (wh - wl < 30.f) { const float mid = (wl + wh) * 0.5f; wl = mid - 15.f; wh = mid + 15.f; }
        wl = std::max ((float) mg::kLowNote, wl); wh = std::min ((float) mg::kHighNote, wh);
        if (rec) { tLo = std::min (tLo, wl); tHi = std::max (tHi, wh); }      // gravando: só expande (sem "pular")
        else     { tLo = wl; tHi = wh; }                                       // pronto: enquadra as notas
    }

    void drawOverlays (juce::Graphics& g, int w)
    {
        if (proc.isRecording())
        {
            const bool blink = std::fmod (t, 1.0f) < 0.6f;
            if (blink) { g.setColour (Colour (0xffff3030)); g.fillEllipse ((float) kKeyW + 14.f, 16.f, 14.f, 14.f); }
            outlinedText (g, "REC  " + juce::String (proc.getRecordedSeconds(), 1) + " s",
                          { (float) kKeyW + 34.f, 10.f, 170.f, 26.f }, juce::Justification::centredLeft, 18.f);
        }
        else if (proc.isAnalyzing())
            outlinedText (g, "Analisando...", { (float) kKeyW + 14.f, 10.f, 220.f, 26.f }, juce::Justification::centredLeft, 18.f, Colour (0xfff5a623));
        else if (vis.empty())
            outlinedText (g, juce::String::fromUTF8 ("Toque a música no FL Studio, clique em GRAVAR e as notas aparecem aqui ao vivo."),
                          { (float) kKeyW + 30.f, 40.f, (float) w - kKeyW - 60.f, 30.f }, juce::Justification::centred, 16.f, Colour (0xffcfe3ff));

        // medidor de nível (entrada)
        const float db = proc.isRecording() || vis.empty() ? proc.getInputPeakDb() : proc.getRecordPeakDb();
        const float mx = (float) w - 272.f, my = 12.f;
        outlinedText (g, juce::String::fromUTF8 ("NÍVEL"), { mx - 56.f, my - 4.f, 52.f, 18.f }, juce::Justification::centredRight, 12.f);
        for (int i = 0; i < 20; ++i)
        {
            const float segDb = -48.f + (float) i * 2.4f;
            Colour c = segDb < -12.f ? Colour (0xff38d66b) : (segDb < -3.f ? Colour (0xfff2c230) : Colour (0xffff3b3b));
            g.setColour (db >= segDb ? c : c.withAlpha (0.16f));
            g.fillRect (mx + (float) i * 9.f, my, 7.f, 11.f);
        }
        const bool clip = proc.hasClipped() || db > -1.f;
        juce::String hint; Colour hc = Colour (0xff7dffa0);
        if (proc.isRecording() || ! vis.empty())
        {
            if (clip)            { hint = "ESTOURANDO! abaixe o volume"; hc = Colour (0xffff5a5a); }
            else if (db < -30.f) { hint = "Sinal baixo: aumente o GAIN"; hc = Colour (0xfff2c230); }
            else if (db > -6.f)  { hint = juce::String::fromUTF8 ("Nível alto"); hc = Colour (0xfff2c230); }
            else                 { hint = juce::String::fromUTF8 ("Nível ok"); }
        }
        outlinedText (g, juce::String (db, 1) + " dB", { mx + 184.f, my - 4.f, 70.f, 18.f }, juce::Justification::centredLeft, 12.f);
        if (hint.isNotEmpty() && (! clip || std::fmod (t, 0.8f) < 0.5f))
            outlinedText (g, hint, { (float) w - 300.f, my + 15.f, 290.f, 18.f }, juce::Justification::centredRight, 13.f, hc);
    }

    MelodyGrabberProcessor& proc;
    std::vector<Vis> vis;
    double duration = 0.0, bpm = 0.0, pps = 90.0, ppsTarget = 90.0, scrollSec = 0.0, dragStart = 0.0, needle = -1.0, lag = 0.12;
    bool needleInit = false, dirty = true;
    float loF = 48.f, hiF = 84.f, tLo = 48.f, tHi = 84.f, t = 0.f, fadeUntil = 0.f;
};

// ------------------------------------------------------------------ caixa de informação
class InfoBox : public juce::Component
{
public:
    explicit InfoBox (const Assets& a) : A (a) {}
    void set (const juce::String& a, const juce::String& b)
    {
        if (a != l1 || b != l2) { l1 = a; l2 = b; repaint(); }
    }
    bool isFlashing (float now) const { return now < flashUntil; }
    void flash (const juce::String& a, const juce::String& b, float now) { flashUntil = now + 2.5f; l1 = a; l2 = b; repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.f);
        g.setColour (Colour (0xf0102a44)); g.fillRoundedRectangle (r, 10.f);
        g.setColour (Colour (0xff1d6c8a)); g.drawRoundedRectangle (r, 10.f, 2.f);
        drawImageAtCentre (g, A.btnInfo, 28.f, r.getCentreY(), 0.62f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.f, juce::Font::bold));
        g.drawText (l1, Rectangle<float> (52.f, r.getY() + 6.f, r.getWidth() - 56.f, 20.f), juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (13.f));
        g.setColour (Colour (0xffcfe6ff));
        g.drawText (l2, Rectangle<float> (52.f, r.getY() + 27.f, r.getWidth() - 56.f, 20.f), juce::Justification::centredLeft);
    }
private:
    const Assets& A;
    juce::String l1, l2;
    float flashUntil = 0.f;
};
} // namespace

// ------------------------------------------------------------------ raiz do HUD
class HudRoot : public juce::Component, private juce::Timer
{
public:
    explicit HudRoot (MelodyGrabberProcessor& p)
        : proc (p), header (assets), sky (assets), noteView (p), info (assets),
          knobGain (*p.apvts.getParameter ("gain"), assets.knobBlue, { 55.f, 53.f }, 36.f, Colour (0xff2a73c4), Colour (0xff06224a), " dB", [this] { paramsDirty = true; }),
          knobRange (*p.apvts.getParameter ("range"), assets.knobPurple, { 55.f, 50.f }, 35.f, Colour (0xff8a45d6), Colour (0xff24094d), " dB", [this] { paramsDirty = true; }),
          sliderMin (*p.apvts.getParameter ("minlen"), assets, Colour (0xff53c3ff), Colour (0xff1c78d8), " ms", [this] { paramsDirty = true; }),
          sliderPoly (*p.apvts.getParameter ("poly"), assets, Colour (0xffffc440), Colour (0xfff08a10), "", [this] { paramsDirty = true; }),
          sliderPrec (*p.apvts.getParameter ("precision"), assets, Colour (0xff7df06f), Colour (0xff2fae44), " %", [this] { precisionDirty = true; }),
          modeSel (*p.apvts.getParameter ("mode"), [this] { paramsDirty = true; precisionDirty = true; }),
          checkHost (*p.apvts.getParameter ("hostbpm"), assets, "Usar BPM do host no MIDI"),
          btnRecord (assets.btnRed, 26), btnClear (assets.btnBlue, 26), btnPlay (assets.btnBlue, 26),
          btnDrag (assets.btnOrange, p), btnSave (assets.btnPurple, 26),
          btnZoomOut (assets.btnMinus, 0), btnZoomIn (assets.btnPlus, 0)
    {
        setSize (W, H);
        addAndMakeVisible (header);  header.setBounds (0, 0, W, 98);
        addAndMakeVisible (noteView); noteView.setBounds (34, 110, 794, 659);
        addAndMakeVisible (sky);     sky.setBounds (870, 110, 300, 670);

        addAndMakeVisible (knobGain);  knobGain.setTopLeftPosition (894, 150);
        addAndMakeVisible (knobRange); knobRange.setTopLeftPosition (1044, 153);
        addAndMakeVisible (sliderMin);  sliderMin.setBounds (924, 308, 244, 30);
        addAndMakeVisible (sliderPoly); sliderPoly.setBounds (924, 356, 244, 30);
        addAndMakeVisible (sliderPrec); sliderPrec.setBounds (924, 404, 244, 30);
        addAndMakeVisible (modeSel);    modeSel.setBounds (882, 440, 284, 28);
        addAndMakeVisible (checkHost);  checkHost.setBounds (888, 472, 280, 28);

        for (auto* b : { &btnZoomOut, &btnZoomIn }) { b->iconOnly = true; addAndMakeVisible (*b); }
        btnZoomOut.setBounds (984, 502, 46, 28); btnZoomIn.setBounds (1038, 502, 46, 28);
        btnZoomOut.onClick = [this] { noteView.zoomBy (1.0 / 1.4); };
        btnZoomIn.onClick  = [this] { noteView.zoomBy (1.4); };

        for (auto* b : { (ButtonComp*) &btnRecord, &btnClear, &btnPlay, (ButtonComp*) &btnDrag, &btnSave })
            addAndMakeVisible (*b);
        btnRecord.setBounds (882, 534, 284, 48);
        btnClear.setBounds (882, 586, 148, 42);
        btnPlay.setBounds (1036, 586, 130, 42);
        btnDrag.setBounds (882, 632, 284, 42);
        btnSave.setBounds (882, 678, 284, 40);
        addAndMakeVisible (info);    info.setBounds (882, 722, 284, 54);

        btnRecord.text = "GRAVAR"; btnRecord.fontSize = 26.f;
        btnRecord.drawIcon = [this] (juce::Graphics& g, Rectangle<float> r)
        {
            const bool rec = proc.isRecording();
            if (rec)
            {
                g.setColour (Colour (0xff3a0606)); g.fillRoundedRectangle (r.reduced (4.f), 4.f);
                g.setColour (juce::Colours::white); g.fillRoundedRectangle (r.reduced (9.f), 2.f);
            }
            else
            {
                g.setColour (Colour (0xff4a0a0a)); g.fillEllipse (r);
                g.setColour (Colour (0xffff3434)); g.fillEllipse (r.reduced (5.f));
                g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillEllipse (r.getX() + r.getWidth() * 0.3f, r.getY() + r.getHeight() * 0.22f, 7.f, 5.f);
            }
        };
        btnRecord.onClick = [this]
        {
            if (proc.isRecording()) proc.stopRecording();
            else if (! proc.isAnalyzing()) { noteView.clearView(); proc.startRecording(); }
        };

        btnClear.text = "Limpar"; btnClear.fontSize = 17.f;
        btnClear.drawIcon = [] (juce::Graphics& g, Rectangle<float> r)
        {
            const auto body = Rectangle<float> (r.getX() + r.getWidth() * 0.22f, r.getY() + r.getHeight() * 0.36f, r.getWidth() * 0.56f, r.getHeight() * 0.56f);
            const auto lid  = Rectangle<float> (r.getX() + r.getWidth() * 0.14f, r.getY() + r.getHeight() * 0.22f, r.getWidth() * 0.72f, r.getHeight() * 0.10f);
            const auto grip = Rectangle<float> (r.getX() + r.getWidth() * 0.38f, r.getY() + r.getHeight() * 0.10f, r.getWidth() * 0.24f, r.getHeight() * 0.12f);
            g.setColour (Colour (0xff0b1633)); g.fillRoundedRectangle (body.expanded (1.5f), 3.f); g.fillRoundedRectangle (lid.expanded (1.5f), 2.f); g.fillRoundedRectangle (grip.expanded (1.5f), 2.f);
            g.setColour (Colour (0xfff2f7ff)); g.fillRoundedRectangle (body, 2.5f); g.fillRoundedRectangle (lid, 1.5f); g.fillRoundedRectangle (grip, 1.5f);
            g.setColour (Colour (0xff4a6fb5));
            for (int i = 1; i <= 3; ++i) g.fillRect (body.getX() + body.getWidth() * (float) i / 4.f - 1.f, body.getY() + 4.f, 2.f, body.getHeight() - 8.f);
        };
        btnClear.onClick = [this] { proc.resetAll(); noteView.clearView(); };

        btnPlay.text = "Ouvir"; btnPlay.fontSize = 17.f;
        btnPlay.drawIcon = [this] (juce::Graphics& g, Rectangle<float> r)
        {
            if (proc.isPreviewing())
            {
                g.setColour (Colour (0xffbfeaff));
                g.fillRoundedRectangle (r.getX() + 6.f, r.getY() + 5.f, 7.f, r.getHeight() - 10.f, 2.f);
                g.fillRoundedRectangle (r.getRight() - 13.f, r.getY() + 5.f, 7.f, r.getHeight() - 10.f, 2.f);
            }
            else g.drawImage (assets.iconPlay, r.reduced (3.f), juce::RectanglePlacement::centred);
        };
        btnPlay.onClick = [this] { proc.setPreview (! proc.isPreviewing()); };
        btnPlay.onDisabledClick = [this] { notReady(); };
        btnDrag.onDisabledClick = [this] { notReady(); };
        btnSave.onDisabledClick = [this] { notReady(); };
        btnDrag.onClick = [this]
        {
            info.flash (juce::String::fromUTF8 ("Arraste este botão"), juce::String::fromUTF8 ("até o Piano Roll do FL Studio."), t);
        };

        btnDrag.text = "Arrastar MIDI"; btnDrag.fontSize = 17.f;
        btnDrag.drawIcon = [this] (juce::Graphics& g, Rectangle<float> r) { g.drawImage (assets.iconPiano, r, juce::RectanglePlacement::centred); };

        btnSave.text = "Salvar .mid..."; btnSave.fontSize = 17.f;
        btnSave.drawIcon = [this] (juce::Graphics& g, Rectangle<float> r) { g.drawImage (assets.iconSave, r, juce::RectanglePlacement::centred); };
        btnSave.onClick = [this] { saveMidiAs(); };

        startTimerHz (60);
    }

    ~HudRoot() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (Colour (0xff2b84d6), 0, 0, Colour (0xff1d4f9e), 0, (float) H, false));
        g.fillAll();
        for (int x = 0; x < W; x += std::max (1, assets.groundLong.getWidth() - 2))
            g.drawImageAt (assets.groundLong, x, H - 46);
        g.drawImageAt (assets.frameNotes, 8, 92);
        g.drawImageAt (assets.framePanel, 852, 92);
    }

private:
    void notReady()
    {
        if (proc.isRecording()) info.flash (juce::String::fromUTF8 ("Gravando..."), juce::String::fromUTF8 ("Pare a gravação primeiro."), t);
        else if (proc.isAnalyzing()) info.flash ("Analisando...", "Aguarde um instante.", t);
        else info.flash ("Nada por aqui ainda.", "Grave um trecho primeiro.", t);
    }

    void timerCallback() override
    {
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jlimit (0.001, 0.1, (nowMs - lastMs) / 1000.0);
        lastMs = nowMs;
        t += dt;
        ++frame;

        const bool rec = proc.isRecording();
        noteView.tick (dt, t);                                   // a cada tick (60 Hz): agulha, rolagem e zoom suaves
        if (frame % (rec ? 4 : 2) == 0) header.tick (t);         // enfeites animados: mais leves durante a gravação
        if (frame % (rec ? 8 : 4) == 0) sky.tick (t);
        if (frame % 2 != 0) return;

        if (proc.consumeAutoStop()) proc.stopRecording();
        if (precisionDirty) { precisionDirty = false; proc.refilter(); }       // só reaplica o filtro de confiança (instantâneo)
        if (paramsDirty && proc.isRecording()) paramsDirty = false;           // gravando: a análise ao vivo já aplica os parâmetros
        else if (paramsDirty && ! proc.isAnalyzing()) { paramsDirty = false; proc.requestReextract(); }   // pronto: refaz em segundo plano

        if (proc.getNotesVersion() != notesV)
        {
            notesV = proc.getNotesVersion();
            noteView.setNotes (proc.getNotes(), t, proc.getDurationSeconds(), proc.getDetectedBpm());
        }

        const bool analyzing = proc.isAnalyzing();
        const int count = noteView.noteCount();
        const bool ready = count > 0 && ! rec && ! analyzing;
        btnRecord.setEnabledLook (! analyzing);
        btnPlay.setEnabledLook (ready);
        btnDrag.setEnabledLook (ready);
        btnSave.setEnabledLook (ready);
        btnRecord.text = rec ? "PARAR" : "GRAVAR";
        btnRecord.glow = rec ? 0.5f + 0.5f * std::sin (t * 9.f) : 0.f;
        btnPlay.text = proc.isPreviewing() ? "Parar" : "Ouvir";
        btnRecord.repaint(); btnPlay.repaint();

        if (info.isFlashing (t)) return;
        if (rec)
            info.set ("Gravando... " + juce::String (proc.getRecordedSeconds(), 1) + " s",
                      "Notas: " + juce::String (count) + juce::String::fromUTF8 ("   Nível: ") + juce::String (proc.getInputPeakDb(), 1) + " dB");
        else if (analyzing)
            info.set ("Analisando...", "Finalizando BPM e tom");
        else if (count == 0)
            info.set ("Sem notas.", "Grave um trecho para analisar.");
        else
            info.set ("BPM " + juce::String (proc.getDetectedBpm(), 1) + "   Tom: " + proc.getKeyName(),
                      "Notas: " + juce::String (count) + juce::String::fromUTF8 ("   Duração: ") + juce::String (proc.getDurationSeconds(), 1) + " s"
                          + (std::abs (proc.getTuningCents()) >= 12.0 ? juce::String::fromUTF8 ("   Afin.: ") + juce::String (proc.getTuningCents(), 0) + "c" : juce::String()));
    }

    void saveMidiAs()
    {
        auto f = proc.exportMidi();
        if (! f.existsAsFile()) return;
        chooser = std::make_unique<juce::FileChooser> ("Salvar MIDI",
                      juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (f.getFileName()), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [f] (const juce::FileChooser& fc)
                              { auto dest = fc.getResult(); if (dest != juce::File()) f.copyFileTo (dest); });
    }

    MelodyGrabberProcessor& proc;
    Assets assets;
    HeaderView header;
    PanelSky sky;
    NoteView noteView;
    InfoBox info;
    KnobComp knobGain, knobRange;
    SliderComp sliderMin, sliderPoly, sliderPrec;
    ModeSelector modeSel;
    CheckComp checkHost;
    ButtonComp btnRecord, btnClear, btnPlay;
    DragButton btnDrag;
    ButtonComp btnSave, btnZoomOut, btnZoomIn;
    std::unique_ptr<juce::FileChooser> chooser;
    bool paramsDirty = false, precisionDirty = false;
    int frame = 0, notesV = -1;
    double lastMs = 0.0;
    float t = 0.f;
};

// ------------------------------------------------------------------ editor
MelodyGrabberEditor::MelodyGrabberEditor (MelodyGrabberProcessor& p)
    : AudioProcessorEditor (&p)
{
    root = std::make_unique<HudRoot> (p);
    addAndMakeVisible (*root);
    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 2, H * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / (double) H);
    setSize (W, H);
}

MelodyGrabberEditor::~MelodyGrabberEditor() = default;

void MelodyGrabberEditor::resized()
{
    if (root == nullptr) return;
    const float s = (float) getWidth() / (float) W;
    root->setTransform (juce::AffineTransform::scale (s));
    root->setBounds (0, 0, W, H);
}
