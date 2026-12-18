#include "../Source/Engine.h"
#include <cstdio>

static double estimate (const std::vector<float>& x, int64 a, int64 b, double sr)
{
    Capture c; c.sr = sr; c.length = (int64) x.size(); c.L = x; c.R = x;
    Engine::Settings s; s.fmin = 60; s.fmax = 900;
    auto pt = Engine::analyse (c, s, nullptr);
    std::vector<float> v;
    for (int64 f = a / pt.hop; f < b / pt.hop; ++f) if (pt.hz[(size_t) f] > 0) v.push_back (pt.hz[(size_t) f]);
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    return v[v.size() / 2];
}

int main()
{
    const double sr = 44100; const int N = (int) (sr * 3);
    Capture c; c.sr = sr; c.length = N; c.L.assign (N, 0.f); c.R = c.L;
    // voz sintética: tren de pulsos con resonancias (formantes) a 220 Hz
    double ph = 0, y1 = 0, y2 = 0, z1 = 0, z2 = 0;
    for (int i = 0; i < N; ++i)
    {
        const double t = i / sr;
        const double f0 = 220.0 * (1.0 + 0.01 * std::sin (2 * M_PI * 5.5 * t));
        ph += f0 / sr; double e = 0; if (ph >= 1.0) { ph -= 1.0; e = 1.0; }
        // dos resonadores ~700 Hz y ~1200 Hz
        auto res = [&] (double in, double fc, double bw, double& a, double& b) { double r = std::exp (-M_PI * bw / sr), th = 2 * M_PI * fc / sr; double o = in + 2 * r * std::cos (th) * a - r * r * b; b = a; a = o; return o; };
        double o = 0.6 * res (e, 700, 90, y1, y2) + 0.4 * res (e, 1200, 120, z1, z2);
        double env = (t > 0.2 && t < 2.8) ? 1.0 : 0.0;
        c.L[(size_t) i] = (float) (o * 0.02 * env);
    }
    c.R = c.L; c.buildEnv();
    float pk = 0; for (auto v : c.L) pk = jmax (pk, std::abs (v)); printf ("peak %.3f\n", pk);
    for (auto& v : c.L) v *= 0.5f / pk; c.R = c.L; c.buildEnv();

    Engine::Settings s; auto pt = Engine::analyse (c, s, nullptr);
    int id = 1; auto notes = Engine::segment (pt, c, id);
    printf ("notas detectadas: %d\n", (int) notes.size());
    for (auto& n : notes) printf ("  %lld..%lld  midi %.2f (%s)\n", (long long) n.start, (long long) n.end, n.detected, noteName (n.detected).toRawUTF8());
    printf ("pitch original estimado: %.1f Hz\n", estimate (c.L, (int64) (0.5 * sr), (int64) (2.5 * sr), sr));

    for (auto& n : notes) { n.target = n.detected + 3.f; n.mod = 0.f; n.drift = 0.f; }   // +3 semitonos y sin vibrato natural
    std::vector<Voice> vs = { Voice { 7, 0.f, 0.f, 0.f } };
    auto r = Engine::render (c, pt, notes, vs, 5.5f, true, false, 0, 0, nullptr);
    const double f0 = estimate (c.L, (int64) (0.5 * sr), (int64) (2.5 * sr), sr);
    printf ("lead (+3 st): %.1f Hz (esperado %.1f)\n", estimate (r->leadL, (int64) (0.5 * sr), (int64) (2.5 * sr), sr), f0 * std::pow (2.0, 3 / 12.0));
    printf ("armonia (+3+7=+10 st): %.1f Hz (esperado %.1f)\n", estimate (r->harmL, (int64) (0.5 * sr), (int64) (2.5 * sr), sr), f0 * std::pow (2.0, 10 / 12.0));
    float pr = 0; for (int i = (int) sr; i < (int) (2 * sr); ++i) pr = jmax (pr, std::abs (r->leadL[(size_t) i]));
    printf ("pico salida %.3f (entrada 0.5)\n", pr);

    // alargar x1.5 y formantes +2
    for (auto& n : notes) { n.target = n.detected; n.mod = n.drift = 1.f; n.stretch = 1.f; n.formant = 2.f; }
    auto r2 = Engine::render (c, pt, notes, {}, 5.5f, true, false, 0, 0, nullptr);
    printf ("formantes +2: pitch %.1f Hz (debe seguir ~%.1f)\n", estimate (r2->leadL, (int64) (0.5 * sr), (int64) (2.5 * sr), sr), f0);

    // --- sin editar: la salida debe ser idéntica al original (sin armonizador) y sin armonías
    {
        auto fresh = notes; for (auto& n : fresh) n.resetEdits();
        auto clean = Engine::render (c, pt, fresh, vs, 5.5f, false, false, 0, 0, nullptr);
        double maxDiff = 0, harm = 0;
        for (size_t i = 0; i < c.L.size(); ++i) { maxDiff = jmax (maxDiff, (double) std::abs (clean->leadL[i] - c.L[i])); harm = jmax (harm, (double) std::abs (clean->harmL[i])); }
        printf ("SIN EDITAR: diferencia maxima con el original = %g (debe ser 0), armonias = %g (debe ser 0)\n", maxDiff, harm);
    }
    // --- desplazar la primera nota 0.25 s sin cambiar el tono
    {
        auto moved = notes;
        for (auto& n : moved) { n.target = n.detected; n.mod = n.drift = 1.f; n.formant = 0.f; n.stretch = 1.f; n.shift = 0; }
        moved[0].shift = (int64) (0.25 * sr);
        auto rm = Engine::render (c, pt, moved, {}, 5.5f, false, false, 0, 0, nullptr);
        const int64 a = moved[0].start;
        double d0 = 0, d1 = 0;
        for (int64 i = a + (int64) (0.3 * sr); i < a + (int64) (0.6 * sr); ++i)
        {
            d0 += std::abs (rm->leadL[(size_t) (i + (int64) (0.25 * sr))] - c.L[(size_t) i]);   // debe coincidir con el original desplazado
            d1 += std::abs (rm->leadL[(size_t) i] - c.L[(size_t) i]);
        }
        printf ("DESPLAZAR 0.25 s: error vs original desplazado = %.3f, error sin desplazar = %.3f (el primero debe ser mucho menor)\n", d0, d1);
    }
    return 0;
}
