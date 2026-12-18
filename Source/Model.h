#pragma once
#include "Common.h"

//==============================================================================
// Una nota detectada en la voz y todas sus ediciones
struct Note
{
    int   id = 0;
    int64 start = 0, end = 0;          // muestras (tiempo del proyecto) del audio original
    int64 shift = 0;                   // desplazamiento en el tiempo (muestras) de la nota ya editada
    float detected = 60.f;             // tono medio detectado (MIDI, decimales)
    float target   = 60.f;             // tono objetivo (MIDI)
    float mod = 1.f;                   // modulación de afinación (variación rápida dentro de la nota) 0..2
    float drift = 1.f;                 // fluctuación de afinación (deriva lenta) 0..2
    float vibrato = 0.f;               // profundidad del vibrato en semitonos
    float formant = 0.f;               // desplazamiento de formantes en semitonos
    float gainDb = 0.f;                // amplitud
    float fadeIn = 0.f, fadeOut = 0.f; // fundidos en milisegundos
    float stretch = 1.f;               // alargar / acortar
    float trim = 1.f;                  // fracción de la nota que se conserva (cortar final)
    bool  muted = false;

    int64 length() const    { return end - start; }
    int64 outLength() const { return (int64) std::llround ((double) length() * stretch * trim); }

    bool needsPitchWork() const
    {
        return std::abs (target - detected) > 1e-3f || std::abs (mod - 1.f) > 1e-3f || std::abs (drift - 1.f) > 1e-3f
            || vibrato > 1e-3f || std::abs (formant) > 1e-3f || std::abs (stretch - 1.f) > 1e-3f;
    }
    bool isEdited() const
    {
        return needsPitchWork() || shift != 0 || muted || std::abs (gainDb) > 1e-3f || fadeIn > 0.f || fadeOut > 0.f || trim < 0.999f;
    }
    void resetEdits()
    {
        target = detected; mod = drift = 1.f; vibrato = 0.f; formant = 0.f; gainDb = 0.f;
        fadeIn = fadeOut = 0.f; stretch = trim = 1.f; muted = false; shift = 0;
    }
};

//==============================================================================
// Una voz del armonizador
struct Voice
{
    int   semitones = 12;
    float tune = 0.f;        // desafinación en cents (-50..50)
    float stereo = 0.f;      // -1 = muy ancha (estéreo), 0 = centro del dial, +1 = mono
    float levelDb = -3.f;
};

//==============================================================================
namespace Scales
{
    inline StringArray names()
    {
        return { TX ("Cromática"), TX ("Mayor"), TX ("Menor natural"), TX ("Menor armónica"),
                 TX ("Pentatónica mayor"), TX ("Pentatónica menor"), "Blues", TX ("Dórica") };
    }

    inline constexpr int kMask[8][12] = {
        { 1,1,1,1,1,1,1,1,1,1,1,1 },
        { 1,0,1,0,1,1,0,1,0,1,0,1 },
        { 1,0,1,1,0,1,0,1,1,0,1,0 },
        { 1,0,1,1,0,1,0,1,1,0,0,1 },
        { 1,0,1,0,1,0,0,1,0,1,0,0 },
        { 1,0,0,1,0,1,0,1,0,0,1,0 },
        { 1,0,0,1,0,1,1,1,0,0,1,0 },
        { 1,0,1,1,0,1,0,1,0,1,1,0 } };

    inline bool contains (int pitchClass, int key, int scale)
    {
        return kMask[jlimit (0, 7, scale)][((pitchClass - key) % 12 + 12) % 12] != 0;
    }

    // Nota de la escala más cercana
    inline float snap (float midi, int key, int scale)
    {
        if (scale <= 0) return std::round (midi);
        const int base = (int) std::floor (midi);
        float best = std::round (midi), bd = 1e9f;
        for (int c = base - 2; c <= base + 3; ++c)
        {
            if (! contains (((c % 12) + 12) % 12, key, scale)) continue;
            const float d = std::abs ((float) c - midi);
            if (d < bd) { bd = d; best = (float) c; }
        }
        return best;
    }
}

inline String noteName (float midi)
{
    static const char* nm[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    const int m = (int) std::lround (midi);
    return String (nm[((m % 12) + 12) % 12]) + String (m / 12 - 1);
}

inline String intervalName (int s)
{
    static const char* n[] = { "Unísono","2ª menor","2ª mayor","3ª menor","3ª mayor","4ª justa","Trítono",
                               "5ª justa","6ª menor","6ª mayor","7ª menor","7ª mayor","Octava" };
    const int a = std::abs (s);
    String base = a <= 12 ? TX (n[a]) : "Octava + " + TX (n[a - 12]);
    if (s == 0) return base;
    return base + (s < 0 ? " abajo" : " arriba");
}

inline String voiceLabel (const Voice& v)
{
    return intervalName (v.semitones) + "  (" + (v.semitones > 0 ? "+" : "") + String (v.semitones) + ")";
}

//==============================================================================
// Audio capturado del DAW (indexado por tiempo del proyecto)
struct Capture
{
    double sr = 44100.0;
    int64  length = 0;
    std::vector<float> L, R;
    std::vector<float> env;                 // pico por bloque (para dibujar las notas)
    float peak = 1e-6f;
    static constexpr int envBlock = 128;

    float mono (int64 i) const { return (i >= 0 && i < length) ? 0.5f * (L[(size_t) i] + R[(size_t) i]) : 0.f; }

    void buildEnv()
    {
        const int64 nb = length / envBlock + 1;
        env.assign ((size_t) nb, 0.f);
        peak = 1e-6f;
        for (int64 b = 0; b < nb; ++b)
        {
            float m = 0.f;
            const int64 i1 = jmin (length, (b + 1) * envBlock);
            for (int64 i = b * envBlock; i < i1; ++i)
                m = jmax (m, std::abs (mono (i)));
            env[(size_t) b] = m;
            peak = jmax (peak, m);
        }
    }
};

struct PitchTrack
{
    int hop = 256;
    std::vector<float> hz;      // 0 = sin tono (sordo / silencio)
};

struct Rendered
{
    int64 length = 0;
    double sr = 44100.0;
    std::vector<float> leadL, leadR, harmL, harmR;
};
