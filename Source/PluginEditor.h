#pragma once
#include "PluginProcessor.h"
#include "PianoRoll.h"

//==============================================================================
// Perilla con título
struct Knob : public Component
{
    Slider slider;
    String caption;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;

    Knob() { styleKnob (slider); addAndMakeVisible (slider); }
    void attach (AudioProcessorValueTreeState& apvts, const String& id, const String& cap, std::function<String (double)> fmt)
    {
        caption = cap;
        slider.textFromValueFunction = std::move (fmt);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (apvts, id, slider);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (16)); }
    void paint (Graphics& g) override
    {
        g.setColour (Col::dim);
        g.setFont (11.f);
        g.drawText (caption, getLocalBounds().removeFromBottom (15), Justification::centred);
    }
};

//==============================================================================
class VoiceRow : public Component
{
public:
    VoiceRow (AfinadorProcessor& p, int idx) : proc (p), index (idx)
    {
        Voice v;
        { ScopedLock sl (proc.dataLock); v = proc.voices[(size_t) idx]; }
        label = voiceLabel (v);

        setup (tune, -50.0, 50.0, v.tune, [] (double x) { return String (x, 0) + "c"; });
        setup (stereo, -1.0, 1.0, v.stereo, [] (double) { return String(); });
        setup (level, -24.0, 6.0, v.levelDb, [] (double x) { return String (x, 1); });

        tune.onValueChange   = [this] { push ([&] (Voice& v) { v.tune = (float) tune.getValue(); }); };
        stereo.onValueChange = [this] { push ([&] (Voice& v) { v.stereo = (float) stereo.getValue(); }); };
        level.onValueChange  = [this] { push ([&] (Voice& v) { v.levelDb = (float) level.getValue(); }); };
        for (auto* s : { &tune, &stereo, &level })
            s->onDragStart = [this] { proc.pushUndo(); };

        remove.setButtonText ("x");
        remove.onClick = [this] { auto& pr = proc; const int i = index; MessageManager::callAsync ([&pr, i] { pr.removeVoice (i); }); };
        addAndMakeVisible (remove);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (8, 6);
        auto top = b.removeFromTop (20);
        remove.setBounds (top.removeFromRight (22));
        b.removeFromTop (4);
        const int w = b.getWidth() / 3;
        tune.setBounds (b.removeFromLeft (w).withTrimmedBottom (16).reduced (2));
        stereo.setBounds (b.removeFromLeft (w).withTrimmedBottom (16).reduced (2));
        level.setBounds (b.withTrimmedBottom (16).reduced (2));
    }

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (3.f);
        g.setColour (Col::panel2);
        g.fillRoundedRectangle (b, 8.f);
        g.setColour (Col::line);
        g.drawRoundedRectangle (b, 8.f, 1.f);

        g.setColour (Col::gold);
        g.setFont (Font (FontOptions (12.5f, Font::bold)));
        g.drawText ("Voz " + String (index + 1) + "  ·  " + label, 14, 9, getWidth() - 50, 18, Justification::centredLeft);

        g.setColour (Col::dim);
        g.setFont (11.f);
        const char* caps[] = { "Tune", TX ("Estéreo").toRawUTF8(), "Nivel dB" };
        String c1 = "Tune", c2 = TX ("Estéreo"), c3 = "Nivel";
        (void) caps;
        const int w = (getWidth() - 16) / 3;
        const int y = getHeight() - 22;
        g.drawText (c1, 8, y, w, 14, Justification::centred);
        g.drawText (c2, 8 + w, y, w, 14, Justification::centred);
        g.drawText (c3, 8 + 2 * w, y, w, 14, Justification::centred);

        // símbolos de estéreo (izquierda: amplio) a mono (derecha)
        auto sb = stereo.getBounds().toFloat();
        drawStereoGlyph (g, Rectangle<float> (sb.getX() - 1.f, sb.getBottom() - 9.f, 14.f, 7.f), true, Col::gold.withAlpha (0.8f));
        drawStereoGlyph (g, Rectangle<float> (sb.getRight() - 9.f, sb.getBottom() - 9.f, 8.f, 7.f), false, Col::gold.withAlpha (0.8f));
    }

private:
    template <typename F> void push (F f)
    {
        const int i = index;
        proc.editVoices ([&] (std::vector<Voice>& v) { if (i < (int) v.size()) f (v[(size_t) i]); });
    }
    void setup (Slider& s, double lo, double hi, double val, std::function<String (double)> fmt)
    {
        styleKnob (s);
        s.setRange (lo, hi, 0.01);
        s.setValue (val, dontSendNotification);
        s.textFromValueFunction = std::move (fmt);
        s.setDoubleClickReturnValue (true, lo < 0 && hi > 0 ? 0.0 : val);
        addAndMakeVisible (s);
    }

    AfinadorProcessor& proc;
    int index;
    String label;
    Slider tune, stereo, level;
    TextButton remove;
};

//==============================================================================
class AfinadorEditor : public AudioProcessorEditor,
                       private Timer,
                       private ChangeListener
{
public:
    explicit AfinadorEditor (AfinadorProcessor&);
    ~AfinadorEditor() override;

    void paint (Graphics&) override;
    void resized() override;
    bool keyPressed (const KeyPress&) override;

private:
    void timerCallback() override;
    void changeListenerCallback (ChangeBroadcaster*) override;
    void rebuildVoices();
    void refreshStatus();

    AfinadorProcessor& proc;
    AfLook look;

    ToolBar toolbar;
    PianoRoll roll;

    TextButton transferBtn { "Transferir" }, autoBtn { "Auto-afinar" }, reanalyseBtn { "Reanalizar" },
               undoBtn { "Deshacer" }, redoBtn { "Rehacer" }, addBtn { TX ("Añadir voz") };
    ComboBox keyBox, scaleBox, rangeBox, intervalBox;
    Label timeLabel, statusLabel, keyCap, scaleCap, harmTitle;
    ToggleButton snapToggle { TX ("Armonías a la escala") }, autoToggle { "Transferir al cargar" },
                 auditionToggle { TX ("Escuchar nota al editar") };
    SwitchButton harmSwitch;

    Knob kVoice, kHarm, kOut, kVib, kStrength, kSens;

    Viewport voiceView;
    Component voiceHolder;
    OwnedArray<VoiceRow> voiceRows;

    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt, rangeAtt;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> harmAtt, snapAtt, autoAtt, audAtt;

    TooltipWindow tooltip { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorEditor)
};
