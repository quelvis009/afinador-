#pragma once
#include "UI.h"
#include "PluginProcessor.h"

//==============================================================================
// Barra de herramientas superior: botones principales + opciones de la categoría
class ToolBar : public Component, private Timer
{
public:
    std::function<void (Tool)> onTool;
    std::function<void()> onFit;

    ToolBar() { startTimerHz (8); current = Tool::Move; for (auto& l : lastIdx) l = 0; lastIdx[3] = 0; }

    void setCurrent (Tool t)
    {
        current = t;
        const int ci = categoryOf (t);
        const auto& tl = categories()[(size_t) ci].tools;
        for (int i = 0; i < (int) tl.size(); ++i) if (tl[(size_t) i] == t) lastIdx[ci] = i;
        repaint();
    }
    Tool getCurrent() const { return current; }

    static constexpr int rowA = 58, rowB = 38, btnW = 72;

    void paint (Graphics& g) override
    {
        g.fillAll (Col::panel);
        g.setColour (Col::line);
        g.drawHorizontalLine (rowA, 0.f, (float) getWidth());
        g.drawHorizontalLine (getHeight() - 1, 0.f, (float) getWidth());

        g.setColour (Col::gold);
        g.setFont (Font (FontOptions (17.f, Font::bold)));
        g.drawText ("AFINADOR", 14, 8, 130, 22, Justification::centredLeft);
        g.setColour (Col::dim);
        g.setFont (11.f);
        g.drawText (TX ("DE VOCES · 44Musik"), 14, 28, 140, 16, Justification::centredLeft);

        const int showCat = hoverCat >= 0 ? hoverCat : categoryOf (current);
        const auto& cats = categories();
        for (int i = 0; i < (int) cats.size(); ++i)
        {
            auto b = catRect (i).toFloat();
            const Tool shown = cats[(size_t) i].tools[(size_t) lastIdx[i]];
            const bool active = categoryOf (current) == i;
            const bool hov = (i == showCat && hoverCat >= 0);
            if (active || hov)
            {
                g.setColour (active ? Col::gold.withAlpha (0.14f) : Col::panel2);
                g.fillRoundedRectangle (b, 8.f);
                g.setColour (active ? Col::gold.withAlpha (0.7f) : Col::line);
                g.drawRoundedRectangle (b, 8.f, 1.f);
            }
            drawToolIcon (g, shown, Rectangle<float> (b.getCentreX() - 14.f, b.getY() + 5.f, 28.f, 28.f), active ? Col::gold : Col::text);
            g.setColour (active ? Col::gold : Col::dim);
            g.setFont (11.f);
            g.drawText (TX (cats[(size_t) i].name), b.withTrimmedTop (34.f), Justification::centred);
        }

        // franja inferior con las opciones de la categoría
        g.setColour (Col::bg2);
        g.fillRect (0, rowA + 1, getWidth(), rowB - 1);
        for (int i = 0; i < (int) cats[(size_t) showCat].tools.size() + (showCat == 8 ? 1 : 0); ++i)
        {
            auto b = chipRect (i).toFloat();
            const bool isFit = showCat == 8 && i == (int) cats[(size_t) showCat].tools.size();
            const Tool t = isFit ? Tool::ZoomIn : cats[(size_t) showCat].tools[(size_t) jmin (i, (int) cats[(size_t) showCat].tools.size() - 1)];
            const bool sel = ! isFit && t == current;
            g.setColour (sel ? Col::gold.withAlpha (0.18f) : Col::panel2);
            g.fillRoundedRectangle (b, 6.f);
            g.setColour (sel ? Col::gold : Col::line);
            g.drawRoundedRectangle (b, 6.f, 1.f);
            if (! isFit) drawToolIcon (g, t, Rectangle<float> (b.getX() + 6.f, b.getY() + 5.f, 18.f, 18.f), sel ? Col::gold : Col::text);
            g.setColour (sel ? Col::gold : Col::text);
            g.setFont (12.f);
            const String label = isFit ? String (TX ("Ajustar vista")) + "  H" : TX (toolInfo (t).name) + "  " + String::charToString (toolInfo (t).key);
            g.drawText (label, b.withTrimmedLeft (isFit ? 8.f : 28.f), Justification::centredLeft);
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int old = hoverCat;
        for (int i = 0; i < (int) categories().size(); ++i)
            if (catRect (i).contains (e.getPosition())) hoverCat = i;
        if (hoverCat != old) repaint();
    }
    void mouseDown (const MouseEvent& e) override
    {
        const auto& cats = categories();
        for (int i = 0; i < (int) cats.size(); ++i)
            if (catRect (i).contains (e.getPosition()))
            {
                choose (cats[(size_t) i].tools[(size_t) lastIdx[i]]);
                return;
            }
        const int showCat = hoverCat >= 0 ? hoverCat : categoryOf (current);
        const int nt = (int) cats[(size_t) showCat].tools.size();
        for (int i = 0; i < nt + (showCat == 8 ? 1 : 0); ++i)
            if (chipRect (i).contains (e.getPosition()))
            {
                if (i < nt) choose (cats[(size_t) showCat].tools[(size_t) i]);
                else if (onFit) onFit();
                return;
            }
    }

private:
    void choose (Tool t) { setCurrent (t); if (onTool) onTool (t); }
    Rectangle<int> catRect (int i) const { return { 170 + i * (btnW + 4), 4, btnW, rowA - 8 }; }
    Rectangle<int> chipRect (int i) const { return { 170 + i * 196, rowA + 5, 188, rowB - 10 }; }

    void timerCallback() override
    {
        if (hoverCat >= 0 && ! getScreenBounds().contains (Desktop::getMousePosition()))
        {
            hoverCat = -1;
            repaint();
        }
    }

    Tool current;
    int hoverCat = -1;
    int lastIdx[9];
};

//==============================================================================
class PianoRoll : public Component, private ScrollBar::Listener
{
public:
    explicit PianoRoll (AfinadorProcessor& p) : proc (p), hBar (false), vBar (true)
    {
        addAndMakeVisible (hBar);
        addAndMakeVisible (vBar);
        hBar.addListener (this);
        vBar.addListener (this);
        hBar.setAutoHide (false);
        vBar.setAutoHide (false);
        setWantsKeyboardFocus (true);
        updateCursor();
    }

    void setTool (Tool t) { tool = t; updateCursor(); }
    void setFollow (bool f) { follow = f; }

    void fitView()
    {
        auto pl = plot();
        const double total = totalSec();
        pps = jlimit (8.0, 800.0, pl.getWidth() / jmax (1.0, total));
        originSec = 0.0;
        auto cap = proc.getCapture();
        float lo = 1000.f, hi = -1000.f;
        {
            ScopedLock sl (proc.dataLock);
            for (auto& n : proc.notes) { lo = jmin (lo, jmin (n.target, n.detected)); hi = jmax (hi, jmax (n.target, n.detected)); }
        }
        if (hi >= lo)
        {
            const float span = jmax (12.f, hi - lo + 6.f);
            semiH = jlimit (8.f, 40.f, (float) pl.getHeight() / span);
            topMidi = hi + 3.f;
        }
        clampView();
        updateBars();
        repaint();
    }

    void zoomAt (float px, double factor)
    {
        const double tAt = secOfX (px);
        pps = jlimit (4.0, 2000.0, pps * factor);
        originSec = tAt - (px - keysW) / pps;
        clampView(); updateBars(); repaint();
    }

    // llamado por el temporizador del editor
    void tick()
    {
        if (auditionStopAt != 0 && Time::getMillisecondCounter() >= auditionStopAt)
        {
            auditionStopAt = 0;
            proc.stopAudition();
        }
        if (follow && proc.hostPlaying.load())
        {
            auto cap = proc.getCapture();
            const double sr = cap ? cap->sr : proc.getSampleRate();
            const double t = (double) proc.hostPos.load() / jmax (1.0, sr);
            const double vis = plot().getWidth() / pps;
            if (t < originSec || t > originSec + vis * 0.92)
            {
                originSec = jmax (0.0, t - vis * 0.1);
                clampView(); updateBars();
            }
        }
        repaint();
    }

    //==========================================================================
    void resized() override
    {
        auto b = getLocalBounds();
        hBar.setBounds (keysW, b.getBottom() - sb, b.getWidth() - keysW - sb, sb);
        vBar.setBounds (b.getRight() - sb, rulerH, sb, b.getHeight() - rulerH - sb);
        clampView(); updateBars();
    }

    void paint (Graphics& g) override
    {
        auto pl = plot();
        g.fillAll (Col::bg2);

        auto cap = proc.getCapture();
        auto tr = proc.getTrack();
        const int key = (int) proc.param ("key"), scale = (int) proc.param ("scale");
        const double sr = cap ? cap->sr : (proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0);

        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (pl);

            // filas de tonos
            const int m0 = (int) std::floor (midiOfY ((float) pl.getBottom())) - 1;
            const int m1 = (int) std::ceil (midiOfY ((float) pl.getY())) + 1;
            for (int m = m0; m <= m1; ++m)
            {
                const float y = yOfMidi ((float) m);
                const int pc = ((m % 12) + 12) % 12;
                const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
                g.setColour (black ? Colour (0xff13161d) : Colour (0xff1a1e28));
                g.fillRect ((float) pl.getX(), y - semiH * 0.5f, (float) pl.getWidth(), semiH);
                if (scale > 0 && Scales::contains (pc, key, scale))
                {
                    g.setColour (Col::gold.withAlpha (0.045f));
                    g.fillRect ((float) pl.getX(), y - semiH * 0.5f, (float) pl.getWidth(), semiH);
                }
                g.setColour (pc == 0 ? Col::line.brighter (0.2f) : Col::line.withAlpha (0.45f));
                g.drawHorizontalLine ((int) (y + semiH * 0.5f), (float) pl.getX(), (float) pl.getRight());
            }

            // rejilla de compases
            const double bpm = jmax (20.0, proc.hostBpm.load());
            const int num = jmax (1, proc.hostNum.load());
            const double beatSec = 60.0 / bpm;
            const double tEnd = secOfX ((float) pl.getRight());
            const bool showBeats = beatSec * pps > 14.0;
            for (int64 b = (int64) std::floor (originSec / beatSec); (double) b * beatSec <= tEnd; ++b)
            {
                const bool bar = (b % num) == 0;
                if (! bar && ! showBeats) continue;
                const float x = xOfSec ((double) b * beatSec);
                g.setColour (bar ? Col::line.brighter (0.35f) : Col::line.withAlpha (0.5f));
                g.drawVerticalLine ((int) x, (float) pl.getY(), (float) pl.getBottom());
            }

            // notas
            if (cap != nullptr && tr != nullptr)
            {
                ScopedLock sl (proc.dataLock);
                for (auto& n : proc.notes)
                    drawNote (g, n, *cap, *tr, n.id == selectedId, n.id == hoverId, sr);
            }
            else
            {
                g.setColour (Col::dim);
                g.setFont (15.f);
                const int st = proc.state.load();
                String msg = st == AfinadorProcessor::Analysing ? TX ("Analizando la voz…")
                           : st == AfinadorProcessor::Capturing ? TX ("Transfiriendo audio… deja sonar la canción")
                           : TX ("Pulsa «Transferir» y reproduce la canción en tu DAW");
                g.drawText (msg, pl, Justification::centred);
            }

            // cabezal
            const float px = xOfSec ((double) proc.hostPos.load() / sr);
            g.setColour (Colours::white.withAlpha (0.85f));
            g.drawVerticalLine ((int) px, (float) pl.getY(), (float) pl.getBottom());
        }

        // regla
        g.setColour (Col::panel);
        g.fillRect (0, 0, getWidth(), rulerH);
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (keysW, 0, pl.getWidth(), rulerH);
            const double beatSec = 60.0 / jmax (20.0, proc.hostBpm.load());
            const int num = jmax (1, proc.hostNum.load());
            const double tEnd = secOfX ((float) pl.getRight());
            g.setFont (10.5f);
            for (int64 b = (int64) std::floor (originSec / beatSec); (double) b * beatSec <= tEnd; ++b)
            {
                if ((b % num) != 0) continue;
                const float x = xOfSec ((double) b * beatSec);
                g.setColour (Col::dim);
                g.drawVerticalLine ((int) x, (float) rulerH * 0.45f, (float) rulerH);
                if (beatSec * num * pps > 28.0)
                    g.drawText (String (b / num + 1), (int) x + 3, 0, 40, rulerH, Justification::centredLeft);
            }
        }
        g.setColour (Col::line);
        g.drawHorizontalLine (rulerH - 1, 0.f, (float) getWidth());

        // teclas del piano
        g.setColour (Col::panel);
        g.fillRect (0, rulerH, keysW, pl.getHeight());
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (0, rulerH, keysW, pl.getHeight());
            const int m0 = (int) std::floor (midiOfY ((float) pl.getBottom())) - 1;
            const int m1 = (int) std::ceil (midiOfY ((float) pl.getY())) + 1;
            for (int m = m0; m <= m1; ++m)
            {
                const int pc = ((m % 12) + 12) % 12;
                const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
                const float y = yOfMidi ((float) m);
                g.setColour (black ? Colour (0xff22262f) : Colour (0xffcfcabb));
                g.fillRect (1.f, y - semiH * 0.5f + 0.5f, (float) keysW - (black ? 14.f : 2.f), semiH - 1.f);
                if (pc == 0 || semiH > 15.f)
                {
                    g.setColour (black ? Col::dim : Colour (0xff2a2d36));
                    g.setFont (jmin (10.5f, semiH - 3.f));
                    g.drawText (noteName ((float) m), 4, (int) (y - semiH * 0.5f), keysW - 8, (int) semiH, Justification::centredLeft);
                }
            }
        }
        g.setColour (Col::line);
        g.drawVerticalLine (keysW - 1, (float) rulerH, (float) getHeight());
    }

    //==========================================================================
    void mouseMove (const MouseEvent& e) override
    {
        const int old = hoverId;
        hoverId = -1;
        const int i = noteAt (e.position);
        if (i >= 0) { ScopedLock sl (proc.dataLock); hoverId = proc.notes[(size_t) i].id; }
        if (old != hoverId) repaint();
    }

    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        drag = {};
        if (e.mods.isMiddleButtonDown() || e.mods.isRightButtonDown())
        {
            panning = true; panOrigin = originSec; panTop = topMidi;
            return;
        }
        panning = false;
        if (! plot().contains (e.getPosition())) return;

        if (tool == Tool::ZoomIn || tool == Tool::ZoomOut)
        {
            const bool in = (tool == Tool::ZoomIn) != e.mods.isAltDown();
            zoomAt (e.position.x, in ? 1.5 : 1.0 / 1.5);
            return;
        }

        const int idx = noteAt (e.position);
        if (idx < 0) { selectedId = -1; repaint(); return; }

        Note n;
        { ScopedLock sl (proc.dataLock); n = proc.notes[(size_t) idx]; }
        selectedId = n.id;
        auditionStopAt = 0;

        auto cap = proc.getCapture();
        const double sr = cap ? cap->sr : 44100.0;

        if (tool == Tool::Cut)
        {
            proc.pushUndo();
            proc.splitAt (n.id, (int64) (secOfX (e.position.x) * sr) - n.shift);
            return;
        }
        if (tool == Tool::Erase)
        {
            proc.pushUndo();
            const int id = n.id;
            proc.edit ([id] (std::vector<Note>& ns) { for (auto& x : ns) if (x.id == id) x.muted = ! x.muted; });
            return;
        }

        proc.pushUndo();
        if (tool == Tool::Move || tool == Tool::Tune || tool == Tool::Pencil) proc.setAudition (n.target);
        drag.id = n.id;
        drag.start = n;
        const float x0 = xOfSec ((n.start + n.shift) / sr);
        drag.width0 = (float) (n.outLength() / sr * pps);
        drag.leftHalf = e.position.x < x0 + drag.width0 * 0.5f;
        if (tool == Tool::Pencil) pencil (e.position);
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (panning)
        {
            originSec = panOrigin - e.getDistanceFromDragStartX() / pps;
            topMidi = panTop + e.getDistanceFromDragStartY() / semiH;
            clampView(); updateBars(); repaint();
            return;
        }
        if (drag.id < 0) return;
        if (tool == Tool::Pencil) { pencil (e.position); return; }

        const float dy = (float) -e.getDistanceFromDragStartY();
        const float dx = (float) e.getDistanceFromDragStartX();
        const Note s = drag.start;
        const int id = drag.id;
        const int key = (int) proc.param ("key"), scale = (int) proc.param ("scale");
        const Tool t = tool;
        const float semis = dy / semiH;
        const float w0 = jmax (4.f, drag.width0);
        const bool left = drag.leftHalf;
        const double pxPerMs = pps / 1000.0;

        // Alt (o Shift) = movimiento libre: sin saltos de semitono y también en el tiempo
        const bool freeMove = e.mods.isAltDown() || e.mods.isShiftDown();
        auto capNow = proc.getCapture();
        const double srNow = capNow ? capNow->sr : 44100.0;
        const int64 capLen = capNow ? capNow->length : 0;
        const int64 newShift = jlimit<int64> (-s.start, jmax<int64> (-s.start, capLen - s.end),
                                              s.shift + (int64) std::llround ((double) dx / pps * srNow));
        const float moveTarget = freeMove ? s.target + semis : std::round (s.target + semis);

        if (t == Tool::Move)      proc.setAudition (moveTarget);
        else if (t == Tool::Tune) proc.setAudition (Scales::snap (s.target + semis, key, scale));

        proc.edit ([=] (std::vector<Note>& ns)
        {
            for (auto& n : ns)
            {
                if (n.id != id) continue;
                switch (t)
                {
                    case Tool::Move:
                        n.target = moveTarget;
                        n.shift = freeMove ? newShift : s.shift;
                        break;
                    case Tool::Tune:    n.target = Scales::snap (s.target + semis, key, scale); break;
                    case Tool::Mod:     n.mod = jlimit (0.f, 2.f, s.mod + dy / 100.f); break;
                    case Tool::Drift:   n.drift = jlimit (0.f, 2.f, s.drift + dy / 100.f); break;
                    case Tool::Vibrato: n.vibrato = jlimit (0.f, 1.5f, s.vibrato + dy / 100.f); break;
                    case Tool::Formant: n.formant = jlimit (-12.f, 12.f, s.formant + dy / 12.f); break;
                    case Tool::Gain:    n.gainDb = jlimit (-30.f, 12.f, s.gainDb + dy / 4.f); break;
                    case Tool::Fade:
                        if (left) n.fadeIn = jlimit (0.f, 2000.f, s.fadeIn + (float) (dx / pxPerMs));
                        else      n.fadeOut = jlimit (0.f, 2000.f, s.fadeOut - (float) (dx / pxPerMs));
                        break;
                    case Tool::Stretch: n.stretch = jlimit (0.25f, 4.f, s.stretch * (w0 + dx) / w0); break;
                    case Tool::Trim:    n.trim = jlimit (0.05f, 1.f, s.trim * (w0 + dx) / w0); break;
                    default: break;
                }
            }
        });
        repaint();
    }

    void mouseUp (const MouseEvent&) override
    {
        if (drag.id >= 0) auditionStopAt = Time::getMillisecondCounter() + 220;     // mínimo audible al hacer clic
        panning = false;
        drag = {};
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int idx = noteAt (e.position);
        if (idx < 0) return;
        proc.pushUndo();
        int id;
        { ScopedLock sl (proc.dataLock); id = proc.notes[(size_t) idx].id; }
        proc.edit ([id] (std::vector<Note>& ns) { for (auto& n : ns) if (n.id == id) n.resetEdits(); });
        repaint();
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isCtrlDown() || e.mods.isCommandDown())
        {
            if (e.mods.isShiftDown()) { semiH = jlimit (8.f, 44.f, semiH * (w.deltaY > 0 ? 1.1f : 0.9f)); clampView(); updateBars(); }
            else zoomAt (e.position.x, w.deltaY > 0 ? 1.15 : 1.0 / 1.15);
        }
        else if (e.mods.isShiftDown())
            originSec -= (w.deltaY + w.deltaX) * 120.0 / pps;
        else
            topMidi += w.deltaY * 6.f;
        clampView(); updateBars(); repaint();
    }

private:
    //==========================================================================
    static constexpr int keysW = 48, rulerH = 24, sb = 12;
    static constexpr float minMidi = 20.f, maxMidi = 100.f;

    AfinadorProcessor& proc;
    ScrollBar hBar, vBar;
    Tool tool = Tool::Move;
    bool follow = true, panning = false;
    double pps = 90.0, originSec = 0.0, panOrigin = 0.0;
    float semiH = 18.f, topMidi = 84.f, panTop = 84.f;
    int selectedId = -1, hoverId = -1;
    uint32 auditionStopAt = 0;

    struct Drag { int id = -1; Note start; float width0 = 0; bool leftHalf = true; } drag;

    Rectangle<int> plot() const { return { keysW, rulerH, jmax (1, getWidth() - keysW - sb), jmax (1, getHeight() - rulerH - sb) }; }
    float  xOfSec (double t) const { return keysW + (float) ((t - originSec) * pps); }
    double secOfX (float x) const  { return originSec + (x - keysW) / pps; }
    float  yOfMidi (float m) const { return rulerH + (topMidi - m) * semiH; }
    float  midiOfY (float y) const { return topMidi - (y - rulerH) / semiH; }

    double totalSec() const
    {
        auto c = proc.getCapture();
        return c ? jmax (10.0, (double) c->length / c->sr + 2.0) : 60.0;
    }

    void clampView()
    {
        const double vis = plot().getWidth() / pps;
        originSec = jlimit (0.0, jmax (0.0, totalSec() - vis), originSec);
        const float visSemis = (float) plot().getHeight() / semiH;
        topMidi = jlimit (minMidi + visSemis, maxMidi, topMidi);
        if (minMidi + visSemis > maxMidi) topMidi = maxMidi;
    }

    void updateBars()
    {
        auto pl = plot();
        hBar.setRangeLimits (0.0, totalSec(), dontSendNotification);
        hBar.setCurrentRange (originSec, pl.getWidth() / pps, dontSendNotification);
        vBar.setRangeLimits (0.0, (double) (maxMidi - minMidi), dontSendNotification);
        vBar.setCurrentRange ((double) (maxMidi - topMidi), (double) pl.getHeight() / semiH, dontSendNotification);
    }

    void scrollBarMoved (ScrollBar* b, double start) override
    {
        if (b == &hBar) originSec = start; else topMidi = maxMidi - (float) start;
        clampView(); repaint();
    }

    void updateCursor()
    {
        switch (tool)
        {
            case Tool::Move: case Tool::Tune: case Tool::Gain: case Tool::Formant: case Tool::Mod:
            case Tool::Drift: case Tool::Vibrato:  setMouseCursor (MouseCursor::UpDownResizeCursor); break;
            case Tool::Stretch: case Tool::Trim: case Tool::Fade: setMouseCursor (MouseCursor::LeftRightResizeCursor); break;
            case Tool::Cut: case Tool::Pencil: case Tool::Erase: setMouseCursor (MouseCursor::CrosshairCursor); break;
            default: setMouseCursor (MouseCursor::PointingHandCursor); break;
        }
    }

    // índice de la nota bajo el cursor
    int noteAt (Point<float> p) const
    {
        auto cap = proc.getCapture();
        if (cap == nullptr) return -1;
        ScopedLock sl (proc.dataLock);
        int best = -1; float bd = 1e9f;
        for (int i = 0; i < (int) proc.notes.size(); ++i)
        {
            auto& n = proc.notes[(size_t) i];
            const float x0 = xOfSec ((n.start + n.shift) / cap->sr), x1 = x0 + jmax (3.f, (float) (n.outLength() / cap->sr * pps));
            const float yc = yOfMidi (n.target);
            if (p.x < x0 - 2 || p.x > x1 + 2) continue;
            const float d = std::abs (p.y - yc);
            if (d < semiH * 0.85f && d < bd) { bd = d; best = i; }
        }
        return best;
    }

    void pencil (Point<float> p)
    {
        const int idx = noteAt (p);
        if (idx < 0) return;
        const int key = (int) proc.param ("key"), scale = (int) proc.param ("scale");
        const float m = Scales::snap (midiOfY (p.y), key, scale);
        int id;
        { ScopedLock sl (proc.dataLock); id = proc.notes[(size_t) idx].id; }
        proc.setAudition (m);
        proc.edit ([=] (std::vector<Note>& ns) { for (auto& n : ns) if (n.id == id) n.target = m; });
        repaint();
    }

    //==========================================================================
    void drawNote (Graphics& g, const Note& n, const Capture& cap, const PitchTrack& tr, bool sel, bool hov, double sr)
    {
        const float x0 = xOfSec ((double) (n.start + n.shift) / sr);
        const float x1 = x0 + jmax (3.f, (float) ((double) n.outLength() / sr * pps));
        if (x1 < keysW || x0 > getWidth()) return;
        const float yc = yOfMidi (n.target);
        const float width = x1 - x0;

        // posición original (fantasma) si se movió
        if (std::abs (n.target - n.detected) > 0.05f || n.shift != 0)
        {
            const float xg0 = xOfSec ((double) n.start / sr);
            const float xo1 = xg0 + (float) ((double) n.length() / sr * pps);
            g.setColour (Col::gold.withAlpha (0.2f));
            g.drawRoundedRectangle (xg0, yOfMidi (n.detected) - semiH * 0.42f, xo1 - xg0, semiH * 0.84f, 3.f, 1.f);
        }

        // forma de onda como silueta
        const int step = 2;
        const int cols = jmax (2, (int) (width / step));
        const double srcSpan = (double) n.length() * n.trim;
        const double outSec = (double) n.outLength() / sr;
        const float gainLin = n.muted ? 0.f : Decibels::decibelsToGain (n.gainDb);
        Path path;
        std::vector<float> hs ((size_t) cols + 1);
        for (int c = 0; c <= cols; ++c)
        {
            const double u = (double) c / cols;
            const int64 s0 = n.start + (int64) (u * srcSpan);
            const int64 s1 = s0 + (int64) (srcSpan / cols) + 1;
            float a = 0.f;
            for (int64 b = s0 / Capture::envBlock; b <= jmin<int64> ((int64) cap.env.size() - 1, s1 / Capture::envBlock); ++b)
                a = jmax (a, cap.env[(size_t) b]);
            a = std::pow (a / cap.peak, 0.55f);
            const double tMs = u * outSec * 1000.0;
            float fade = 1.f;
            if (n.fadeIn > 0.f)  fade *= (float) jlimit (0.0, 1.0, tMs / n.fadeIn);
            if (n.fadeOut > 0.f) fade *= (float) jlimit (0.0, 1.0, (outSec * 1000.0 - tMs) / n.fadeOut);
            hs[(size_t) c] = jmin (semiH * 1.5f, a * gainLin * fade * semiH * 0.95f + 1.3f);
        }
        for (int c = 0; c <= cols; ++c)
        {
            const float px = x0 + width * (float) c / (float) cols;
            if (c == 0) path.startNewSubPath (px, yc - hs[(size_t) c]); else path.lineTo (px, yc - hs[(size_t) c]);
        }
        for (int c = cols; c >= 0; --c)
            path.lineTo (x0 + width * (float) c / (float) cols, yc + hs[(size_t) c]);
        path.closeSubPath();

        const float al = n.muted ? 0.25f : 0.93f;
        ColourGradient grad (n.muted ? Colour (0xff6a6f7d) : Colour (0xfff5e6a8), x0, yc,
                             n.muted ? Colour (0xff595d69) : Colour (0xfff1dc92), x1, yc, false);
        if (! n.muted) grad.addColour (0.5, Colour (0xffe8c46a));
        g.setGradientFill (grad);
        g.setOpacity (al);
        g.fillPath (path);
        g.setColour (sel ? Colours::white : (hov ? Col::gold : Col::gold.withAlpha (0.55f)));
        g.strokePath (path, PathStrokeType (sel ? 1.6f : 1.f));

        // curva de tono objetivo
        if (width > 24.f && ! n.muted)
        {
            std::vector<float> orig, tgt;
            int fs = 0;
            Engine::contours (tr, n, sr, proc.param ("vibRate"), orig, tgt, fs);
            Path line;
            for (size_t i = 0; i < tgt.size(); ++i)
            {
                const double ta = ((double) (fs + (int) i) * tr.hop - (double) n.start);
                const float px = x0 + (float) (ta * n.stretch / sr * pps);
                if (px < x0 || px > x1) continue;
                const float py = yOfMidi (tgt[i]);
                if (line.isEmpty()) line.startNewSubPath (px, py); else line.lineTo (px, py);
            }
            g.setColour (Colour (0xff7d5a12).withAlpha (0.9f));
            g.strokePath (line, PathStrokeType (1.3f));
        }

        if (width > 34.f)
        {
            g.setColour (sel ? Colours::white : Col::text.withAlpha (0.8f));
            g.setFont (10.5f);
            const int cents = (int) std::lround ((n.target - n.detected) * 100.f);
            g.drawText (noteName (n.target) + (cents != 0 ? String::formatted ("  %+d", cents) : String()),
                        (int) x0 + 2, (int) (yc - semiH * 1.55f), 90, 12, Justification::centredLeft);
        }
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
};
