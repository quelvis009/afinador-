#pragma once
#include "Model.h"

// Motor de análisis (YIN) y de síntesis (PSOLA) – sin dependencias de interfaz
namespace Engine
{
    struct Settings
    {
        float fmin = 80.f, fmax = 800.f;
        float sensitivity = 0.5f;           // 0..1
    };

    using AbortFn = std::function<bool()>;

    PitchTrack analyse (const Capture&, const Settings&, const AbortFn& abort);
    std::vector<Note> segment (const PitchTrack&, const Capture&, int& nextId);

    float meanMidi (const PitchTrack&, int64 s, int64 e, float fallback);

    // Curvas de tono por fotograma de una nota (original y objetivo)
    void contours (const PitchTrack&, const Note&, double sr, float vibRate,
                   std::vector<float>& orig, std::vector<float>& tgt, int& fStart);

    bool splitNote (std::vector<Note>&, int index, int64 at, const PitchTrack&, int newId);

    // Copia exacta del audio original (sin ningún proceso): sonido limpio al importar
    std::shared_ptr<Rendered> renderClean (const Capture&);

    std::shared_ptr<Rendered> render (const Capture&, const PitchTrack&, std::vector<Note> notes,
                                      const std::vector<Voice>& voices, float vibRate, bool harmOn,
                                      bool snapHarm, int key, int scale, const AbortFn& abort);
}
