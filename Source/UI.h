#pragma once
#include "Common.h"

//==============================================================================
namespace Col
{
    inline const Colour bg      { 0xff111319 };
    inline const Colour bg2     { 0xff161922 };
    inline const Colour panel   { 0xff1b1e28 };
    inline const Colour panel2  { 0xff242836 };
    inline const Colour line    { 0xff2e3444 };
    inline const Colour text    { 0xffece8dc };
    inline const Colour dim     { 0xff8b91a3 };
    inline const Colour gold    { 0xfff0d27c };
    inline const Colour goldLo  { 0xff6e5d30 };
}

//==============================================================================
enum class Tool { Move, Tune, Mod, Drift, Vibrato, Formant, Gain, Fade, Stretch, Trim, Cut, Pencil, Erase, ZoomIn, ZoomOut };

struct ToolInfo { Tool tool; const char* name; char key; };

inline const ToolInfo& toolInfo (Tool t)
{
    static const ToolInfo infos[] = {
        { Tool::Move,    "Desplazamiento",        'V' },
        { Tool::Tune,    "Afinación",             'A' },
        { Tool::Mod,     "Modulación de afinación", 'M' },
        { Tool::Drift,   "Fluctuación de afinación", 'F' },
        { Tool::Vibrato, "Vibrato",               'B' },
        { Tool::Formant, "Formantes",             'O' },
        { Tool::Gain,    "Amplitud (volumen)",    'G' },
        { Tool::Fade,    "Fundido",               'D' },
        { Tool::Stretch, "Alargar / acortar",     'T' },
        { Tool::Trim,    "Cortar final",          'R' },
        { Tool::Cut,     "Cortar / separar nota", 'C' },
        { Tool::Pencil,  "Lápiz",                 'L' },
        { Tool::Erase,   "Borrar (silenciar)",    'E' },
        { Tool::ZoomIn,  "Ampliar",               'Z' },
        { Tool::ZoomOut, "Reducir",               'X' } };
    return infos[(int) t];
}

struct Category { const char* name; std::vector<Tool> tools; };

inline const std::vector<Category>& categories()
{
    static const std::vector<Category> c = {
        { "Amplitud",  { Tool::Gain, Tool::Fade } },
        { "Cortar",    { Tool::Cut } },
        { "Vibrato",   { Tool::Vibrato } },
        { "Afinación", { Tool::Move, Tool::Tune, Tool::Mod, Tool::Drift } },
        { "Formantes", { Tool::Formant } },
        { "Tiempo",    { Tool::Stretch, Tool::Trim } },
        { "Lápiz",     { Tool::Pencil } },
        { "Borrar",    { Tool::Erase } },
        { "Ampliar",   { Tool::ZoomIn, Tool::ZoomOut } } };
    return c;
}

inline int categoryOf (Tool t)
{
    const auto& c = categories();
    for (int i = 0; i < (int) c.size(); ++i)
        for (auto x : c[(size_t) i].tools) if (x == t) return i;
    return 0;
}

//==============================================================================
// Iconos dibujados con vectores
inline void drawToolIcon (Graphics& g, Tool t, Rectangle<float> r, Colour c)
{
    r = r.reduced (r.getWidth() * 0.14f);
    auto X = [&] (float u) { return r.getX() + u * r.getWidth(); };
    auto Y = [&] (float v) { return r.getY() + v * r.getHeight(); };
    const PathStrokeType st (jmax (1.5f, r.getWidth() * 0.075f), PathStrokeType::curved, PathStrokeType::rounded);
    g.setColour (c);

    auto wave = [&] (float cycles, float amp, float x0, float x1, float yc)
    {
        Path w;
        for (int i = 0; i <= 48; ++i)
        {
            const float u = (float) i / 48.f;
            const float px = X (x0 + (x1 - x0) * u), py = Y (yc - amp * std::sin (u * cycles * MathConstants<float>::twoPi));
            if (i == 0) w.startNewSubPath (px, py); else w.lineTo (px, py);
        }
        g.strokePath (w, st);
    };
    auto line = [&] (float x0, float y0, float x1, float y1) { g.drawLine (X (x0), Y (y0), X (x1), Y (y1), st.getStrokeThickness()); };

    switch (t)
    {
        case Tool::Move:
        {
            line (.5f, .1f, .5f, .9f); line (.1f, .5f, .9f, .5f);
            Path a;
            a.addTriangle (X (.5f), Y (0.f), X (.36f), Y (.2f), X (.64f), Y (.2f));
            a.addTriangle (X (.5f), Y (1.f), X (.36f), Y (.8f), X (.64f), Y (.8f));
            a.addTriangle (X (0.f), Y (.5f), X (.2f), Y (.36f), X (.2f), Y (.64f));
            a.addTriangle (X (1.f), Y (.5f), X (.8f), Y (.36f), X (.8f), Y (.64f));
            g.fillPath (a);
            break;
        }
        case Tool::Tune:
        {
            line (.5f, .2f, .5f, .8f);
            Path a;
            a.addTriangle (X (.5f), Y (0.f), X (.3f), Y (.28f), X (.7f), Y (.28f));
            a.addTriangle (X (.5f), Y (1.f), X (.3f), Y (.72f), X (.7f), Y (.72f));
            g.fillPath (a);
            line (.05f, .5f, .22f, .5f); line (.78f, .5f, .95f, .5f);
            break;
        }
        case Tool::Mod:     wave (1.5f, .22f, .05f, .95f, .5f); line (.05f, .88f, .95f, .88f); break;
        case Tool::Drift:
        {
            Path w;
            w.startNewSubPath (X (.05f), Y (.62f));
            w.cubicTo (X (.3f), Y (.2f), X (.5f), Y (.9f), X (.95f), Y (.35f));
            g.strokePath (w, st);
            break;
        }
        case Tool::Vibrato: wave (3.f, .26f, .02f, .98f, .5f); break;
        case Tool::Formant:
        {
            Path w;
            w.startNewSubPath (X (.02f), Y (.9f));
            w.cubicTo (X (.2f), Y (.1f), X (.35f), Y (.1f), X (.5f), Y (.6f));
            w.cubicTo (X (.62f), Y (.95f), X (.75f), Y (.1f), X (.98f), Y (.9f));
            g.strokePath (w, st);
            break;
        }
        case Tool::Gain:
        {
            for (int i = 0; i < 4; ++i)
            {
                const float h = .25f + .2f * (float) i;
                g.fillRoundedRectangle (X (.06f + .24f * (float) i), Y (1.f - h), r.getWidth() * .16f, r.getHeight() * h, 1.2f);
            }
            break;
        }
        case Tool::Fade:
        {
            Path a;
            a.addTriangle (X (.05f), Y (.9f), X (.95f), Y (.9f), X (.95f), Y (.1f));
            g.fillPath (a);
            break;
        }
        case Tool::Stretch:
        {
            line (.18f, .5f, .82f, .5f); line (.06f, .15f, .06f, .85f); line (.94f, .15f, .94f, .85f);
            Path a;
            a.addTriangle (X (.12f), Y (.5f), X (.3f), Y (.32f), X (.3f), Y (.68f));
            a.addTriangle (X (.88f), Y (.5f), X (.7f), Y (.32f), X (.7f), Y (.68f));
            g.fillPath (a);
            break;
        }
        case Tool::Trim:
        {
            line (.8f, .1f, .8f, .9f); line (.1f, .5f, .6f, .5f);
            Path a;
            a.addTriangle (X (.68f), Y (.5f), X (.46f), Y (.3f), X (.46f), Y (.7f));
            g.fillPath (a);
            break;
        }
        case Tool::Cut:
        {
            line (.25f, .15f, .75f, .85f); line (.75f, .15f, .25f, .85f);
            g.drawEllipse (X (.1f), Y (.68f), r.getWidth() * .26f, r.getHeight() * .26f, st.getStrokeThickness());
            g.drawEllipse (X (.64f), Y (.68f), r.getWidth() * .26f, r.getHeight() * .26f, st.getStrokeThickness());
            break;
        }
        case Tool::Pencil:
        {
            Path a;
            a.startNewSubPath (X (.15f), Y (.85f)); a.lineTo (X (.22f), Y (.6f)); a.lineTo (X (.68f), Y (.14f));
            a.lineTo (X (.86f), Y (.32f)); a.lineTo (X (.4f), Y (.78f)); a.closeSubPath();
            g.fillPath (a);
            break;
        }
        case Tool::Erase:
        {
            Path a;
            a.addRoundedRectangle (X (.1f), Y (.38f), r.getWidth() * .8f, r.getHeight() * .36f, 2.f);
            a.applyTransform (AffineTransform::rotation (-0.6f, r.getCentreX(), r.getCentreY()));
            g.strokePath (a, st);
            line (.1f, .92f, .9f, .92f);
            break;
        }
        case Tool::ZoomIn:
        case Tool::ZoomOut:
        {
            g.drawEllipse (X (.08f), Y (.08f), r.getWidth() * .6f, r.getHeight() * .6f, st.getStrokeThickness());
            line (.58f, .58f, .92f, .92f);
            line (.2f, .38f, .56f, .38f);
            if (t == Tool::ZoomIn) line (.38f, .2f, .38f, .56f);
            break;
        }
    }
}

//==============================================================================
struct SwitchButton : public Button
{
    SwitchButton() : Button ("switch") { setClickingTogglesState (true); }
    void paintButton (Graphics& g, bool hover, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.f);
        const bool on = getToggleState();
        g.setColour (on ? Col::gold.withAlpha (0.35f) : Col::panel2);
        g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
        g.setColour (on ? Col::gold : Col::line);
        g.drawRoundedRectangle (b, b.getHeight() * 0.5f, 1.2f);
        const float d = b.getHeight() - 6.f;
        const float x = on ? b.getRight() - d - 3.f : b.getX() + 3.f;
        g.setColour (on ? Col::gold : (hover ? Col::text : Col::dim));
        g.fillEllipse (x, b.getY() + 3.f, d, d);
    }
};

//==============================================================================
struct AfLook : public LookAndFeel_V4
{
    AfLook()
    {
        setColour (ResizableWindow::backgroundColourId, Col::bg);
        setColour (ComboBox::backgroundColourId, Col::panel2);
        setColour (ComboBox::textColourId, Col::text);
        setColour (ComboBox::outlineColourId, Col::line);
        setColour (ComboBox::arrowColourId, Col::gold);
        setColour (PopupMenu::backgroundColourId, Col::panel);
        setColour (PopupMenu::textColourId, Col::text);
        setColour (PopupMenu::highlightedBackgroundColourId, Col::goldLo);
        setColour (PopupMenu::highlightedTextColourId, Col::text);
        setColour (TextButton::buttonColourId, Col::panel2);
        setColour (TextButton::buttonOnColourId, Col::goldLo);
        setColour (TextButton::textColourOffId, Col::text);
        setColour (TextButton::textColourOnId, Col::text);
        setColour (ToggleButton::textColourId, Col::text);
        setColour (ToggleButton::tickColourId, Col::gold);
        setColour (Label::textColourId, Col::dim);
        setColour (ScrollBar::thumbColourId, Col::line.brighter (0.25f));
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.f);
        const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);

        const Colour vc = Col::goldLo.interpolatedWith (Col::gold, pos);
        Path track;  track.addCentredArc (c.x, c.y, r - 2.f, r - 2.f, 0.f, a0, a1, true);
        g.setColour (Col::line);
        g.strokePath (track, PathStrokeType (3.f, PathStrokeType::curved, PathStrokeType::rounded));

        Path val;    val.addCentredArc (c.x, c.y, r - 2.f, r - 2.f, 0.f, a0, ang, true);
        g.setColour (vc.withAlpha (0.35f + 0.65f * pos));
        g.strokePath (val, PathStrokeType (3.6f, PathStrokeType::curved, PathStrokeType::rounded));

        const float br = r - 7.f;
        g.setGradientFill (ColourGradient (Colour (0xff30364a), c.x, c.y - br, Colour (0xff171a23), c.x, c.y + br, false));
        g.fillEllipse (c.x - br, c.y - br, br * 2.f, br * 2.f);
        g.setColour (vc.withAlpha (0.25f + 0.5f * pos));
        g.drawEllipse (c.x - br, c.y - br, br * 2.f, br * 2.f, 1.f);

        const Point<float> dir (std::sin (ang), -std::cos (ang));
        g.setColour (vc.withAlpha (0.55f + 0.45f * pos));
        g.drawLine (c.x + dir.x * br * 0.3f, c.y + dir.y * br * 0.3f, c.x + dir.x * (br - 2.f), c.y + dir.y * (br - 2.f), 2.4f);

        const String t = s.getTextFromValue (s.getValue());
        if (t.isNotEmpty() && br > 14.f)
        {
            g.setColour (Col::text.withAlpha (0.8f));
            g.setFont (jmin (11.f, br * 0.55f));
            g.drawText (t, Rectangle<float> (c.x - br, c.y + br * 0.12f, br * 2.f, br * 0.8f), Justification::centred);
        }
    }
};

inline void styleKnob (Slider& s)
{
    s.setSliderStyle (Slider::RotaryVerticalDrag);
    s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    s.setMouseDragSensitivity (160);
    s.setDoubleClickReturnValue (true, s.getValue());
}

// Símbolos estéreo / mono
inline void drawStereoGlyph (Graphics& g, Rectangle<float> r, bool wide, Colour c)
{
    g.setColour (c);
    const float d = r.getHeight();
    if (wide)
    {
        g.drawEllipse (r.getX(), r.getY(), d, d, 1.3f);
        g.drawEllipse (r.getRight() - d, r.getY(), d, d, 1.3f);
    }
    else
    {
        g.drawEllipse (r.getCentreX() - d * 0.5f, r.getY(), d, d, 1.3f);
        g.fillEllipse (r.getCentreX() - d * 0.25f, r.getY() + d * 0.25f, d * 0.5f, d * 0.5f);
    }
}
