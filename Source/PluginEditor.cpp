#include "PluginEditor.h"

void forwardKeyToHost (void* nativeHandle, int virtualKey);      // HostKeys.cpp

namespace
{
    constexpr int kTopH = ToolBar::rowA + ToolBar::rowB;
    constexpr int kSideW = 318;
    constexpr int kBottomH = 100;
    constexpr int kStatusH = 22;
}

AfinadorEditor::AfinadorEditor (AfinadorProcessor& p)
    : AudioProcessorEditor (&p), proc (p), roll (p)
{
    setLookAndFeel (&look);
    setSize (1200, 760);
    setResizable (true, true);
    setResizeLimits (1000, 640, 1900, 1200);
    setWantsKeyboardFocus (true);

    addAndMakeVisible (toolbar);
    addAndMakeVisible (roll);
    toolbar.onTool = [this] (Tool t) { roll.setTool (t); };
    toolbar.onFit = [this] { roll.fitView(); };
    toolbar.setCurrent (Tool::Move);

    // --- cabecera
    for (auto* b : { &transferBtn, &autoBtn, &reanalyseBtn, &undoBtn, &redoBtn })
        addAndMakeVisible (*b);
    transferBtn.setColour (TextButton::buttonColourId, Col::goldLo);
    transferBtn.onClick = [this]
    {
        const int s = proc.state.load();
        if (s == AfinadorProcessor::Capturing || s == AfinadorProcessor::Waiting) proc.stopTransfer();
        else proc.startTransfer();
    };
    autoBtn.onClick = [this] { proc.autoTune(); };
    reanalyseBtn.onClick = [this] { proc.reanalyse(); };
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    autoBtn.setTooltip (TX ("Ajusta todas las notas a la tonalidad y escala elegidas (según «Fuerza»)"));
    reanalyseBtn.setTooltip ("Vuelve a detectar las notas con el rango y la sensibilidad actuales (borra las ediciones)");

    timeLabel.setFont (Font (FontOptions (20.f, Font::bold)));
    timeLabel.setColour (Label::textColourId, Col::text);
    timeLabel.setJustificationType (Justification::centredRight);
    statusLabel.setFont (Font (FontOptions (12.f)));
    statusLabel.setJustificationType (Justification::centredRight);
    addAndMakeVisible (timeLabel);
    addAndMakeVisible (statusLabel);

    keyBox.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    scaleBox.addItemList (Scales::names(), 1);
    rangeBox.addItemList ({ "Grave", "Media", "Aguda" }, 1);
    keyCap.setText ("Tonalidad", dontSendNotification);
    scaleCap.setText ("Escala", dontSendNotification);
    for (auto* l : { &keyCap, &scaleCap }) { l->setFont (Font (FontOptions (11.f))); addAndMakeVisible (*l); }
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);
    keyAtt   = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "scale", scaleBox);

    // --- perillas globales
    auto db = [] (double v) { return String (v, 1) + " dB"; };
    kVoice.attach (proc.apvts, "voiceGain", "Voz", db);
    kHarm.attach (proc.apvts, "harmGain", TX ("Armonías"), db);
    kOut.attach (proc.apvts, "outGain", "Salida", db);
    kVib.attach (proc.apvts, "vibRate", "Vibrato vel.", [] (double v) { return String (v, 1) + " Hz"; });
    kStrength.attach (proc.apvts, "strength", "Fuerza", [] (double v) { return String ((int) v) + "%"; });
    kSens.attach (proc.apvts, "sens", "Sensibilidad", [] (double v) { return String ((int) v) + "%"; });
    for (auto* k : { &kVoice, &kHarm, &kOut, &kVib, &kStrength, &kSens }) addAndMakeVisible (*k);

    addAndMakeVisible (rangeBox);
    rangeAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "range", rangeBox);
    addAndMakeVisible (autoToggle);
    autoAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "autoTransfer", autoToggle);
    addAndMakeVisible (auditionToggle);
    audAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "audition", auditionToggle);

    // --- armonizador
    harmTitle.setText (TX ("Armonizador"), dontSendNotification);
    harmTitle.setFont (Font (FontOptions (16.f, Font::bold)));
    harmTitle.setColour (Label::textColourId, Col::gold);
    addAndMakeVisible (harmTitle);
    addAndMakeVisible (harmSwitch);
    harmAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "harmOn", harmSwitch);
    addAndMakeVisible (snapToggle);
    snapAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "harmSnap", snapToggle);
    snapToggle.onClick = [this] { proc.requestRender(); };

    voiceView.setViewedComponent (&voiceHolder, false);
    voiceView.setScrollBarsShown (true, false);
    addAndMakeVisible (voiceView);

    for (int s = -12; s <= 12; ++s)
        if (s != 0) intervalBox.addItem (intervalName (s) + "  (" + (s > 0 ? "+" : "") + String (s) + ")", s + 100);
    intervalBox.setSelectedId (4 + 100, dontSendNotification);
    addAndMakeVisible (intervalBox);
    addAndMakeVisible (addBtn);
    addBtn.onClick = [this] { proc.addVoice (intervalBox.getSelectedId() - 100); };

    proc.addChangeListener (this);
    rebuildVoices();
    startTimerHz (30);
    refreshStatus();
}

AfinadorEditor::~AfinadorEditor()
{
    proc.removeChangeListener (this);
    proc.stopAudition();
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void AfinadorEditor::paint (Graphics& g)
{
    g.fillAll (Col::bg);

    // panel lateral
    auto side = Rectangle<int> (getWidth() - kSideW, kTopH, kSideW, getHeight() - kTopH - kStatusH);
    g.setColour (Col::panel);
    g.fillRect (side);
    g.setColour (Col::line);
    g.drawVerticalLine (side.getX(), (float) side.getY(), (float) side.getBottom());

    // panel inferior
    auto bottom = Rectangle<int> (0, getHeight() - kStatusH - kBottomH, getWidth() - kSideW, kBottomH);
    g.setColour (Col::panel);
    g.fillRect (bottom);
    g.setColour (Col::line);
    g.drawHorizontalLine (bottom.getY(), 0.f, (float) bottom.getRight());

    // marco "Añadir voz"
    auto addPanel = Rectangle<int> (side.getX() + 10, side.getBottom() - 84, kSideW - 20, 76);
    g.setColour (Col::panel2);
    g.fillRoundedRectangle (addPanel.toFloat(), 8.f);
    g.setColour (Col::line);
    g.drawRoundedRectangle (addPanel.toFloat(), 8.f, 1.f);
    g.setColour (Col::dim);
    g.setFont (11.f);
    g.drawText (TX ("AÑADIR VOZ"), addPanel.getX() + 10, addPanel.getY() + 5, 120, 14, Justification::centredLeft);

    // barra de estado
    g.setColour (Col::dim);
    g.setFont (11.f);
    g.drawText (TX ("Alt+arrastrar: mover libre (tono y tiempo) · Ctrl+Z deshacer · Ctrl+Alt+Z rehacer · rueda: desplazar · Ctrl+rueda: zoom · doble clic en nota: restablecer"),
                10, getHeight() - kStatusH, getWidth() - 20, kStatusH, Justification::centredLeft);
}

void AfinadorEditor::resized()
{
    auto b = getLocalBounds();
    toolbar.setBounds (0, 0, getWidth(), kTopH);

    // fila A (derecha): tiempo + estado + transferir
    transferBtn.setBounds (getWidth() - 190, 12, 176, 34);
    timeLabel.setBounds (getWidth() - 190 - 330, 6, 320, 28);
    statusLabel.setBounds (getWidth() - 190 - 430, 34, 420, 18);

    // fila B (derecha): tonalidad, escala y acciones
    int x = getWidth() - 10;
    const int y = ToolBar::rowA + 6, h = 26;
    redoBtn.setBounds (x - 74, y, 74, h);      x -= 80;
    undoBtn.setBounds (x - 80, y, 80, h);      x -= 86;
    reanalyseBtn.setBounds (x - 84, y, 84, h); x -= 90;
    autoBtn.setBounds (x - 96, y, 96, h);      x -= 106;
    scaleBox.setBounds (x - 132, y, 132, h);   x -= 134;
    scaleCap.setBounds (x - 50, y, 50, h);     x -= 56;
    keyBox.setBounds (x - 58, y, 58, h);       x -= 60;
    keyCap.setBounds (x - 64, y, 64, h);

    // piano roll
    roll.setBounds (0, kTopH, getWidth() - kSideW, getHeight() - kTopH - kStatusH - kBottomH);

    // panel inferior: perillas
    auto bot = Rectangle<int> (0, getHeight() - kStatusH - kBottomH, getWidth() - kSideW, kBottomH).reduced (12, 8);
    const int kw = 84;
    for (auto* k : { &kVoice, &kHarm, &kOut, &kVib, &kStrength, &kSens })
        k->setBounds (bot.removeFromLeft (kw));
    bot.removeFromLeft (14);
    rangeBox.setBounds (bot.removeFromTop (26).withWidth (130));
    bot.removeFromTop (4);
    autoToggle.setBounds (bot.removeFromTop (24).withWidth (190));
    bot.removeFromTop (2);
    auditionToggle.setBounds (bot.removeFromTop (24).withWidth (210));

    // panel lateral
    auto side = Rectangle<int> (getWidth() - kSideW, kTopH, kSideW, getHeight() - kTopH - kStatusH).reduced (10, 10);
    auto head = side.removeFromTop (28);
    harmTitle.setBounds (head);

    auto addArea = side.removeFromBottom (80);
    auto inner = addArea.reduced (8, 0).withTrimmedTop (22).withTrimmedBottom (8);
    intervalBox.setBounds (inner.removeFromLeft (inner.getWidth() - 104));
    inner.removeFromLeft (6);
    addBtn.setBounds (inner);

    side.removeFromBottom (6);
    auto switchRow = side.removeFromBottom (30);                 // switch justo encima de «Añadir voz», a la derecha
    snapToggle.setBounds (switchRow.removeFromLeft (190));
    harmSwitch.setBounds (switchRow.removeFromRight (52).reduced (0, 3));
    side.removeFromBottom (4);

    voiceView.setBounds (side);
    rebuildVoices();
}

//==============================================================================
void AfinadorEditor::rebuildVoices()
{
    voiceRows.clear();
    int n;
    { ScopedLock sl (proc.dataLock); n = (int) proc.voices.size(); }
    const int w = voiceView.getWidth() - voiceView.getScrollBarThickness() - 2;
    const int rowH = 112;
    for (int i = 0; i < n; ++i)
    {
        auto* r = voiceRows.add (new VoiceRow (proc, i));
        voiceHolder.addAndMakeVisible (r);
        r->setBounds (0, i * rowH, w, rowH - 2);
    }
    voiceHolder.setSize (w, jmax (1, n * rowH));
}

void AfinadorEditor::changeListenerCallback (ChangeBroadcaster*)
{
    int n;
    { ScopedLock sl (proc.dataLock); n = (int) proc.voices.size(); }
    if (n != voiceRows.size()) rebuildVoices();
    else
    {
        // un deshacer / rehacer puede haber cambiado valores: se reconstruye para reflejarlos
        rebuildVoices();
    }
    if (proc.state.load() == AfinadorProcessor::Ready && ! roll.isShowing()) {}
    refreshStatus();
    repaint();
}

void AfinadorEditor::refreshStatus()
{
    String s;
    Colour c = Col::dim;
    switch (proc.state.load())
    {
        case AfinadorProcessor::Idle:      s = "Sin audio · pulsa Transferir"; break;
        case AfinadorProcessor::Waiting:   s = TX ("Esperando… reproduce la canción en el DAW"); c = Col::gold; break;
        case AfinadorProcessor::Capturing: s = TX ("Transfiriendo audio… (detén la reproducción para terminar)"); c = Col::gold; break;
        case AfinadorProcessor::Finishing:
        case AfinadorProcessor::Analysing: s = TX ("Analizando la voz…"); c = Col::gold; break;
        case AfinadorProcessor::Ready:
        {
            ScopedLock sl (proc.dataLock);
            s = String ((int) proc.notes.size()) + " notas" + (proc.rendering.load() ? TX (" · procesando…") : TX (" · listo"));
            break;
        }
    }
    statusLabel.setText (s, dontSendNotification);
    statusLabel.setColour (Label::textColourId, c);

    const int st = proc.state.load();
    transferBtn.setButtonText (st == AfinadorProcessor::Capturing || st == AfinadorProcessor::Waiting ? "Detener" : "Transferir");
}

void AfinadorEditor::timerCallback()
{
    const auto cap = proc.getCapture();
    const double sr = cap ? cap->sr : (proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0);
    const double sec = (double) proc.hostPos.load() / sr;
    const int mm = (int) (sec / 60.0);
    const double ss = sec - mm * 60.0;
    const double bpm = jmax (20.0, proc.hostBpm.load());
    const int num = jmax (1, proc.hostNum.load());
    const double beats = sec * bpm / 60.0;
    const int bar = (int) (beats / num) + 1;
    const int beat = (int) std::fmod (beats, (double) num) + 1;

    timeLabel.setText (String::formatted ("%02d:%06.3f   %d.%d   %.0f BPM", mm, ss, bar, beat, bpm), dontSendNotification);
    refreshStatus();
    roll.tick();
}

bool AfinadorEditor::keyPressed (const KeyPress& k)
{
    const auto m = k.getModifiers();
    const int kc = k.getKeyCode();
    const int up = (kc >= 'a' && kc <= 'z') ? kc - 32 : kc;

    // Barra espaciadora: reproducir / pausar en el DAW (se le reenvía la tecla)
    if (kc == KeyPress::spaceKey && ! m.isCommandDown() && ! m.isCtrlDown() && ! m.isAltDown())
    {
        if (auto* peer = getPeer()) forwardKeyToHost (peer->getNativeHandle(), 0x20);
        return true;
    }

    if (m.isCommandDown() || m.isCtrlDown())
    {
        if (up == 'Z') { if (m.isAltDown() || m.isShiftDown()) proc.redo(); else proc.undo(); return true; }
        if (up == 'Y') { proc.redo(); return true; }
        return false;
    }

    if (up == 'H') { roll.fitView(); return true; }
    if (kc == KeyPress::deleteKey || kc == KeyPress::backspaceKey) { toolbar.setCurrent (Tool::Erase); roll.setTool (Tool::Erase); return true; }

    for (int t = 0; t <= (int) Tool::ZoomOut; ++t)
    {
        const auto& ti = toolInfo ((Tool) t);
        if (up == ti.key)
        {
            toolbar.setCurrent (ti.tool);
            roll.setTool (ti.tool);
            return true;
        }
    }
    return false;
}
