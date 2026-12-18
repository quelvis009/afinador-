#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
static AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto flt = [&] (const char* id, const String& name, float lo, float hi, float step, float def)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def));
    };
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Tonalidad",
                 StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Escala", Scales::names(), 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "range", 1 }, "Rango de voz",
                 StringArray { "Grave", "Media", "Aguda" }, 1));
    flt ("strength", "Fuerza", 0.f, 100.f, 1.f, 100.f);
    flt ("sens", "Sensibilidad", 0.f, 100.f, 1.f, 50.f);
    flt ("voiceGain", "Voz", -24.f, 12.f, 0.1f, 0.f);
    flt ("harmGain", "Armonias", -24.f, 12.f, 0.1f, 0.f);
    flt ("outGain", "Salida", -24.f, 12.f, 0.1f, 0.f);
    flt ("vibRate", "Vibrato vel.", 3.f, 8.f, 0.1f, 5.5f);
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "harmOn", 1 }, "Armonizador", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "audition", 1 }, "Escuchar nota al editar", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "harmSnap", 1 }, "Armonias a la escala", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "autoTransfer", 1 }, "Transferir al cargar", true));
    return { p.begin(), p.end() };
}

//==============================================================================
void AfinadorProcessor::Worker::run()
{
    while (! threadShouldExit())
    {
        wait (-1);
        if (threadShouldExit()) break;
        if (restoreReq.exchange (false)) owner.runRestore();
        if (analyseReq.exchange (false)) owner.runAnalysis();
        while (renderReq.load() && ! threadShouldExit())
        {
            Thread::sleep (90);
            if (renderReq.exchange (false)) owner.runRender();
        }
    }
}

//==============================================================================
AfinadorProcessor::AfinadorProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pVoice = apvts.getRawParameterValue ("voiceGain");
    pHarm = apvts.getRawParameterValue ("harmGain");
    pOut = apvts.getRawParameterValue ("outGain");
    pHarmOn = apvts.getRawParameterValue ("harmOn");
    pAuto = apvts.getRawParameterValue ("autoTransfer");
    pAudition = apvts.getRawParameterValue ("audition");
    apvts.addParameterListener ("harmOn", this);
    apvts.addParameterListener ("vibRate", this);

    voices = { Voice { 4, 0.f, 0.f, -4.f }, Voice { -12, 0.f, 0.f, -6.f } };
    worker.startThread (Thread::Priority::low);
}

AfinadorProcessor::~AfinadorProcessor()
{
    apvts.removeParameterListener ("harmOn", this);
    apvts.removeParameterListener ("vibRate", this);
    cancelPendingUpdate();
    worker.stopThread (4000);
}

bool AfinadorProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo()) && o == l.getMainInputChannelSet();
}

void AfinadorProcessor::prepareToPlay (double sr, int)
{
    if (captureSr != sr || capLen == 0)
    {
        captureSr = sr;
        capLen = (int64) (sr * maxCaptureSeconds);
        capL.allocate ((size_t) capLen, true);          // calloc: la memoria se reserva solo al usarse
        capR.allocate ((size_t) capLen, true);
    }
    if (state.load() == Idle && pAuto->load() > 0.5f)
        state = Waiting;                                // transferir automáticamente al cargar
    triggerAsyncUpdate();
}

//==============================================================================
void AfinadorProcessor::parameterChanged (const String& id, float)
{
    if (id == "harmOn" || id == "vibRate") requestRender();
}

void AfinadorProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    processMain (buffer);
    mixAudition (buffer);
}

// Tono de referencia: suena mientras se arrastra una nota, aunque el DAW esté parado
void AfinadorProcessor::mixAudition (AudioBuffer<float>& buffer)
{
    const float am = auditionMidi.load();
    if (am < 0.f && audGain < 1.0e-4f) { audGain = 0.f; return; }

    const int n = buffer.getNumSamples();
    const int nch = jmin (2, buffer.getNumChannels());
    if (nch < 1) return;
    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    const float hzTarget = am >= 0.f ? (float) (440.0 * std::pow (2.0, ((double) am - 69.0) / 12.0)) : audHz;
    const float gTarget = am >= 0.f ? 1.f : 0.f;
    const float gCoef = (float) (1.0 - std::exp (-1.0 / (sr * 0.012)));
    const float fCoef = (float) (1.0 - std::exp (-1.0 / (sr * 0.020)));
    const double twoPi = MathConstants<double>::twoPi;

    float* l = buffer.getWritePointer (0);
    float* r = nch > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < n; ++i)
    {
        audGain += (gTarget - audGain) * gCoef;
        audHz   += (hzTarget - audHz) * fCoef;
        audPhase += twoPi * (double) audHz / sr;
        if (audPhase > twoPi) audPhase -= twoPi;
        const float p = (float) audPhase;
        const float s = 0.17f * audGain * (0.6f * std::sin (p) + 0.25f * std::sin (2.f * p) + 0.12f * std::sin (3.f * p));
        l[i] += s;
        if (r != nullptr) r[i] += s;
    }
}

void AfinadorProcessor::processMain (AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    const int nch = jmin (2, buffer.getNumChannels());
    if (nch < 1) return;

    int64 pos = 0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pi = ph->getPosition())
        {
            playing = pi->getIsPlaying();
            if (auto t = pi->getTimeInSamples()) pos = *t;
            else if (auto s = pi->getTimeInSeconds()) pos = (int64) std::llround (*s * getSampleRate());
            if (auto b = pi->getBpm()) hostBpm = *b;
            if (auto ts = pi->getTimeSignature()) hostNum = ts->numerator;
        }
    // El tiempo que da el DAW a veces "tiembla" unas muestras entre bloques: se sigue un contador continuo
    // para que el audio capturado y el reproducido no tengan saltos (suenan metálicos / robóticos).
    if (playing)
    {
        if (wasPlaying && std::abs (pos - expectedPos) <= 256) pos = expectedPos;
        expectedPos = pos + n;
    }
    wasPlaying = playing;

    hostPos = pos;
    hostPlaying = playing;

    float* chL = buffer.getWritePointer (0);
    float* chR = nch > 1 ? buffer.getWritePointer (1) : nullptr;

    int st = state.load();
    if (st == Waiting && playing)
    {
        capLast = -1;
        state = Capturing;
        st = Capturing;
        triggerAsyncUpdate();
    }

    if (st == Capturing)                                 // la señal pasa sin cambios mientras se transfiere
    {
        if (playing)
        {
            int64 last = capLast.load();
            for (int i = 0; i < n; ++i)
            {
                const int64 idx = pos + i;
                if (idx < 0 || idx >= capLen) continue;
                capL[(size_t) idx] = chL[i];
                capR[(size_t) idx] = chR ? chR[i] : chL[i];
                last = jmax (last, idx);
            }
            capLast = last;
            if (pos + n >= capLen) { state = Finishing; triggerAsyncUpdate(); }
        }
        else { state = Finishing; triggerAsyncUpdate(); }
        return;
    }

    if (st == Ready && playing)
    {
        {
            SpinLock::ScopedTryLockType l (renderLock);
            if (l.isLocked()) audioRender = currentRender;
        }
        if (audioRender != nullptr && std::abs (audioRender->sr - getSampleRate()) < 1.0)
        {
            const Rendered& r = *audioRender;
            const float gv = Decibels::decibelsToGain (pVoice->load());
            const float gh = pHarmOn->load() > 0.5f ? Decibels::decibelsToGain (pHarm->load()) : 0.f;
            const float go = Decibels::decibelsToGain (pOut->load());
            for (int i = 0; i < n; ++i)
            {
                const int64 idx = pos + i;
                if (idx < 0 || idx >= r.length) continue;
                const float l = (r.leadL[(size_t) idx] * gv + r.harmL[(size_t) idx] * gh) * go;
                const float rr = (r.leadR[(size_t) idx] * gv + r.harmR[(size_t) idx] * gh) * go;
                if (chR) { chL[i] = l; chR[i] = rr; }
                else chL[i] = 0.5f * (l + rr);
            }
        }
    }
}

//==============================================================================
// Acciones
void AfinadorProcessor::startTransfer()
{
    {
        ScopedLock sl (dataLock);
        notes.clear();
        track.reset();
        capture.reset();
        undoStack.clear(); redoStack.clear();
    }
    clearRendered();
    capLast = -1;
    state = Waiting;
    sendChangeMessage();
}

void AfinadorProcessor::stopTransfer()
{
    if (state.load() == Capturing) { state = Finishing; triggerAsyncUpdate(); }
    else if (state.load() == Waiting) { state = Idle; sendChangeMessage(); }
}

void AfinadorProcessor::reanalyse()
{
    if (getCapture() == nullptr) return;
    state = Analysing;
    clearRendered();
    worker.analyseReq = true;
    worker.notify();
    sendChangeMessage();
}

void AfinadorProcessor::autoTune()
{
    pushUndo();
    const int key = (int) param ("key"), scale = (int) param ("scale");
    const float strength = param ("strength") / 100.f;
    edit ([&] (std::vector<Note>& ns)
    {
        for (auto& n : ns)
            n.target = n.detected + strength * (Scales::snap (n.detected, key, scale) - n.detected);
    });
}

bool AfinadorProcessor::splitAt (int noteId, int64 at)
{
    auto tr = getTrack();
    if (tr == nullptr) return false;
    bool ok = false;
    const int id = newId();
    edit ([&] (std::vector<Note>& ns)
    {
        for (int i = 0; i < (int) ns.size(); ++i)
            if (ns[(size_t) i].id == noteId) { ok = Engine::splitNote (ns, i, at, *tr, id); break; }
    });
    return ok;
}

void AfinadorProcessor::addVoice (int semitones)
{
    if ((int) voices.size() >= maxVoices) return;
    pushUndo();
    editVoices ([&] (std::vector<Voice>& v) { Voice nv; nv.semitones = semitones; v.push_back (nv); });
    sendChangeMessage();
}

void AfinadorProcessor::removeVoice (int index)
{
    pushUndo();
    editVoices ([&] (std::vector<Voice>& v) { if (index >= 0 && index < (int) v.size()) v.erase (v.begin() + index); });
    sendChangeMessage();
}

void AfinadorProcessor::pushUndo()
{
    ScopedLock sl (dataLock);
    undoStack.push_back ({ notes, voices });
    if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void AfinadorProcessor::undo()
{
    {
        ScopedLock sl (dataLock);
        if (undoStack.empty()) return;
        redoStack.push_back ({ notes, voices });
        notes = undoStack.back().notes; voices = undoStack.back().voices;
        undoStack.pop_back();
    }
    requestRender();
    sendChangeMessage();
}

void AfinadorProcessor::redo()
{
    {
        ScopedLock sl (dataLock);
        if (redoStack.empty()) return;
        undoStack.push_back ({ notes, voices });
        notes = redoStack.back().notes; voices = redoStack.back().voices;
        redoStack.pop_back();
    }
    requestRender();
    sendChangeMessage();
}

void AfinadorProcessor::requestRender()
{
    worker.renderReq = true;
    worker.notify();
}

void AfinadorProcessor::clearRendered()
{
    SpinLock::ScopedLockType l (renderLock);
    if (currentRender != nullptr) graveyard.push_back (currentRender);
    currentRender.reset();
}

//==============================================================================
Engine::Settings AfinadorProcessor::currentSettings() const
{
    Engine::Settings s;
    switch ((int) param ("range"))
    {
        case 0:  s.fmin = 60.f;  s.fmax = 450.f;  break;
        case 2:  s.fmin = 130.f; s.fmax = 1100.f; break;
        default: s.fmin = 80.f;  s.fmax = 800.f;  break;
    }
    s.sensitivity = param ("sens") / 100.f;
    return s;
}

void AfinadorProcessor::handleAsyncUpdate()
{
    if (state.load() == Finishing)
    {
        const int64 n = capLast.load() + 1;
        if (n < (int64) (captureSr * 0.5))              // demasiado corto: se vuelve a esperar
        {
            state = Waiting;
            sendChangeMessage();
            return;
        }
        auto c = std::make_shared<Capture>();
        c->sr = captureSr;
        c->length = n;
        c->L.assign (capL.get(), capL.get() + n);
        c->R.assign (capR.get(), capR.get() + n);
        c->buildEnv();
        {
            ScopedLock sl (dataLock);
            capture = c;
            notes.clear();
            track.reset();
            undoStack.clear(); redoStack.clear();
        }
        state = Analysing;
        worker.analyseReq = true;
        worker.notify();
    }
    sendChangeMessage();
}

void AfinadorProcessor::runAnalysis()
{
    auto cap = getCapture();
    if (cap == nullptr) { state = Idle; triggerAsyncUpdate(); return; }

    const auto settings = currentSettings();
    auto pt = std::make_shared<PitchTrack> (Engine::analyse (*cap, settings, [this] { return worker.threadShouldExit(); }));
    int id = 1;
    auto ns = Engine::segment (*pt, *cap, id);
    {
        ScopedLock sl (dataLock);
        track = pt;
        notes = std::move (ns);
        nextId = id;
        undoStack.clear(); redoStack.clear();
    }
    publishRender (Engine::renderClean (*cap));          // al importar suena el audio original, sin proceso
    state = Ready;
    requestRender();
    encodeFlac();
    triggerAsyncUpdate();
}

void AfinadorProcessor::runRender()
{
    if (state.load() != Ready) return;
    std::shared_ptr<const Capture> cap;
    std::shared_ptr<const PitchTrack> tr;
    std::vector<Note> ns;
    std::vector<Voice> vs;
    {
        ScopedLock sl (dataLock);
        cap = capture; tr = track; ns = notes; vs = voices;
    }
    if (cap == nullptr || tr == nullptr) return;

    rendering = true;
    auto r = Engine::render (*cap, *tr, std::move (ns), vs, param ("vibRate"), param ("harmOn") > 0.5f,
                             param ("harmSnap") > 0.5f, (int) param ("key"), (int) param ("scale"),
                             [this] { return worker.renderReq.load() || worker.threadShouldExit(); });
    rendering = false;
    if (r == nullptr) return;

    publishRender (r);
}

void AfinadorProcessor::publishRender (std::shared_ptr<const Rendered> r)
{
    SpinLock::ScopedLockType l (renderLock);
    if (currentRender != nullptr) graveyard.push_back (currentRender);
    currentRender = std::move (r);
    while (graveyard.size() > 4) graveyard.erase (graveyard.begin());
}

void AfinadorProcessor::encodeFlac()
{
    auto cap = getCapture();
    if (cap == nullptr || cap->length <= 0) return;
    MemoryBlock block;
    {
        FlacAudioFormat flac;
        auto* mos = new MemoryOutputStream (block, false);
        std::unique_ptr<AudioFormatWriter> w (flac.createWriterFor (mos, cap->sr, 2, 24, {}, 5));
        if (w == nullptr) { delete mos; return; }
        const float* ch[2] = { cap->L.data(), cap->R.data() };
        w->writeFromFloatArrays (ch, 2, (int) cap->length);
    }
    ScopedLock sl (dataLock);
    flacBlock = block;
}

//==============================================================================
// Guardado del proyecto (parámetros + voces + notas + audio capturado en FLAC)
static constexpr int kMagic = 0x41465631;

void AfinadorProcessor::getStateInformation (MemoryBlock& dest)
{
    auto xml = std::make_unique<XmlElement> ("AFV");
    if (auto s = apvts.copyState().createXml()) xml->addChildElement (s.release());

    MemoryBlock flac;
    {
        ScopedLock sl (dataLock);
        auto* vs = xml->createNewChildElement ("Voices");
        for (auto& v : voices)
        {
            auto* e = vs->createNewChildElement ("V");
            e->setAttribute ("semi", v.semitones); e->setAttribute ("tune", (double) v.tune);
            e->setAttribute ("st", (double) v.stereo); e->setAttribute ("lvl", (double) v.levelDb);
        }
        if (capture != nullptr && flacBlock.getSize() > 0)
        {
            xml->setAttribute ("sr", capture->sr);
            xml->setAttribute ("len", (double) capture->length);
            auto* ns = xml->createNewChildElement ("Notes");
            for (auto& n : notes)
            {
                auto* e = ns->createNewChildElement ("N");
                e->setAttribute ("id", n.id); e->setAttribute ("s", (double) n.start); e->setAttribute ("e", (double) n.end);
                e->setAttribute ("det", (double) n.detected); e->setAttribute ("tgt", (double) n.target);
                e->setAttribute ("mod", (double) n.mod); e->setAttribute ("dr", (double) n.drift);
                e->setAttribute ("vib", (double) n.vibrato); e->setAttribute ("fm", (double) n.formant);
                e->setAttribute ("g", (double) n.gainDb); e->setAttribute ("fi", (double) n.fadeIn);
                e->setAttribute ("fo", (double) n.fadeOut); e->setAttribute ("st", (double) n.stretch);
                e->setAttribute ("tr", (double) n.trim); e->setAttribute ("mu", n.muted);
                e->setAttribute ("sh", (double) n.shift);
            }
            flac = flacBlock;
        }
    }
    MemoryOutputStream out (dest, false);
    out.writeInt (kMagic);
    out.writeString (xml->toString (XmlElement::TextFormat().singleLine()));
    out.writeInt64 ((int64) flac.getSize());
    if (flac.getSize() > 0) out.write (flac.getData(), flac.getSize());
}

void AfinadorProcessor::setStateInformation (const void* data, int size)
{
    MemoryInputStream in (data, (size_t) size, false);
    if (in.readInt() != kMagic) return;
    auto xml = parseXML (in.readString());
    const int64 flacSize = in.readInt64();
    if (xml == nullptr || ! xml->hasTagName ("AFV")) return;

    if (auto* p = xml->getChildByName (apvts.state.getType()))
        apvts.replaceState (ValueTree::fromXml (*p));

    std::vector<Voice> vs;
    if (auto* ve = xml->getChildByName ("Voices"))
        for (auto* e : ve->getChildIterator())
            vs.push_back ({ e->getIntAttribute ("semi"), (float) e->getDoubleAttribute ("tune"),
                            (float) e->getDoubleAttribute ("st"), (float) e->getDoubleAttribute ("lvl") });
    {
        ScopedLock sl (dataLock);
        voices = vs;
    }

    if (flacSize > 0 && flacSize < (int64) 2000000000)
    {
        MemoryBlock flac;
        in.readIntoMemoryBlock (flac, (ssize_t) flacSize);
        std::vector<Note> ns;
        if (auto* ne = xml->getChildByName ("Notes"))
            for (auto* e : ne->getChildIterator())
            {
                Note n;
                n.id = e->getIntAttribute ("id"); n.start = (int64) e->getDoubleAttribute ("s"); n.end = (int64) e->getDoubleAttribute ("e");
                n.detected = (float) e->getDoubleAttribute ("det"); n.target = (float) e->getDoubleAttribute ("tgt");
                n.mod = (float) e->getDoubleAttribute ("mod", 1.0); n.drift = (float) e->getDoubleAttribute ("dr", 1.0);
                n.vibrato = (float) e->getDoubleAttribute ("vib"); n.formant = (float) e->getDoubleAttribute ("fm");
                n.gainDb = (float) e->getDoubleAttribute ("g"); n.fadeIn = (float) e->getDoubleAttribute ("fi");
                n.fadeOut = (float) e->getDoubleAttribute ("fo"); n.stretch = (float) e->getDoubleAttribute ("st", 1.0);
                n.trim = (float) e->getDoubleAttribute ("tr", 1.0); n.muted = e->getBoolAttribute ("mu");
                n.shift = (int64) e->getDoubleAttribute ("sh", 0.0);
                ns.push_back (n);
            }
        {
            ScopedLock sl (dataLock);
            pendingFlac = flac;
            pendingNotes = ns;
            pendingSr = xml->getDoubleAttribute ("sr", 44100.0);
            pendingLength = (int64) xml->getDoubleAttribute ("len", 0.0);
        }
        state = Analysing;
        worker.restoreReq = true;
        worker.notify();
    }
    sendChangeMessage();
}

void AfinadorProcessor::runRestore()
{
    MemoryBlock flac;
    std::vector<Note> ns;
    int64 len = 0;
    {
        ScopedLock sl (dataLock);
        flac = pendingFlac; ns = pendingNotes; len = pendingLength;
        pendingFlac = {}; pendingNotes.clear();
    }
    FlacAudioFormat fmt;
    std::unique_ptr<AudioFormatReader> rd (fmt.createReaderFor (new MemoryInputStream (flac, false), true));
    if (rd == nullptr || rd->lengthInSamples <= 0) { state = Idle; triggerAsyncUpdate(); return; }

    const int64 n = jmin<int64> (rd->lengthInSamples, len > 0 ? len : rd->lengthInSamples);
    AudioBuffer<float> buf (2, (int) n);
    rd->read (&buf, 0, (int) n, 0, true, true);

    auto c = std::make_shared<Capture>();
    c->sr = rd->sampleRate;
    c->length = n;
    c->L.assign (buf.getReadPointer (0), buf.getReadPointer (0) + n);
    c->R.assign (buf.getReadPointer (1), buf.getReadPointer (1) + n);
    c->buildEnv();

    auto pt = std::make_shared<PitchTrack> (Engine::analyse (*c, currentSettings(), [this] { return worker.threadShouldExit(); }));
    int maxId = 0;
    for (auto& nt : ns) maxId = jmax (maxId, nt.id);
    {
        ScopedLock sl (dataLock);
        capture = c; track = pt; notes = ns;
        flacBlock = flac;
        undoStack.clear(); redoStack.clear();
    }
    nextId = maxId + 1;
    captureSr = c->sr;
    state = Ready;
    requestRender();
    triggerAsyncUpdate();
}

AudioProcessorEditor* AfinadorProcessor::createEditor() { return new AfinadorEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AfinadorProcessor(); }
