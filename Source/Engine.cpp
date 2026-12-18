#include "Engine.h"

namespace
{
    inline float  hzToMidi (float hz)    { return 69.f + 12.f * std::log2 (hz / 440.f); }
    inline double midiToHz (double m)    { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }
    inline float  smooth (float x)       { x = jlimit (0.f, 1.f, x); return x * x * (3.f - 2.f * x); }
}

//==============================================================================
// Detección de tono: YIN sobre audio diezmado (~12 kHz)
PitchTrack Engine::analyse (const Capture& c, const Settings& s, const AbortFn& abort)
{
    PitchTrack pt;
    const int decim = jmax (1, (int) std::lround (c.sr / 12000.0));
    const double sry = c.sr / decim;
    const int hopY = 64;
    pt.hop = hopY * decim;

    const int64 ny = c.length / decim;
    const int tauMin = jmax (2, (int) (sry / s.fmax));
    const int tauMax = (int) (sry / s.fmin) + 1;
    const int W = tauMax * 2;
    const int pad = W + tauMax + 8;

    std::vector<float> y ((size_t) (ny + 2 * pad), 0.f);
    for (int64 i = 0; i < ny; ++i)
    {
        float a = 0.f;
        for (int k = 0; k < decim; ++k) a += c.mono (i * decim + k);
        y[(size_t) (i + pad)] = a / (float) decim;
    }

    const int64 frames = c.length / pt.hop + 1;
    pt.hz.assign ((size_t) frames, 0.f);

    const float thr = 0.25f - 0.15f * jlimit (0.f, 1.f, s.sensitivity);
    std::vector<float> d ((size_t) tauMax + 2), cm ((size_t) tauMax + 2);

    for (int64 f = 0; f < frames; ++f)
    {
        if ((f & 255) == 0 && abort && abort()) break;

        const int64 t0 = f * hopY - W / 2 + pad;
        if (t0 < 0 || t0 + W + tauMax >= (int64) y.size()) continue;
        const float* p = y.data() + t0;

        double e = 0.0;
        for (int j = 0; j < W; ++j) e += (double) p[j] * p[j];
        if (std::sqrt (e / W) < 0.002) continue;             // ≈ -54 dB: silencio

        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float sum = 0.f;
            const float* q = p + tau;
            for (int j = 0; j < W; ++j) { const float a = p[j] - q[j]; sum += a * a; }
            d[(size_t) tau] = sum;
        }
        cm[0] = 1.f;
        float run = 0.f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            run += d[(size_t) tau];
            cm[(size_t) tau] = run > 1e-12f ? d[(size_t) tau] * (float) tau / run : 1.f;
        }

        int tau = tauMin;
        bool found = false;
        while (tau < tauMax)
        {
            if (cm[(size_t) tau] < thr)
            {
                while (tau + 1 < tauMax && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                found = true;
                break;
            }
            ++tau;
        }
        if (! found) continue;

        float tauF = (float) tau;
        if (tau > 1 && tau < tauMax)
        {
            const float a = cm[(size_t) tau - 1], b = cm[(size_t) tau], cc = cm[(size_t) tau + 1];
            const float den = a - 2.f * b + cc;
            if (std::abs (den) > 1e-9f) tauF += 0.5f * (a - cc) / den;
        }
        const float hz = (float) sry / tauF;
        if (hz >= s.fmin && hz <= s.fmax) pt.hz[(size_t) f] = hz;
    }

    // mediana de 3 sobre el tono (quita saltos sueltos) y elimina tramos muy cortos
    std::vector<float> m = pt.hz;
    for (size_t i = 1; i + 1 < m.size(); ++i)
        if (pt.hz[i - 1] > 0 && pt.hz[i] > 0 && pt.hz[i + 1] > 0)
        {
            float a = pt.hz[i - 1], b = pt.hz[i], cc = pt.hz[i + 1];
            m[i] = jmax (jmin (a, b), jmin (jmax (a, b), cc));
        }
    pt.hz = m;

    size_t i = 0;
    while (i < pt.hz.size())
    {
        if (pt.hz[i] <= 0) { ++i; continue; }
        size_t j = i;
        while (j < pt.hz.size() && pt.hz[j] > 0) ++j;
        if (j - i < 3) for (size_t k = i; k < j; ++k) pt.hz[k] = 0.f;
        i = j;
    }
    return pt;
}

float Engine::meanMidi (const PitchTrack& pt, int64 s, int64 e, float fallback)
{
    const int64 f0 = jmax<int64> (0, s / pt.hop), f1 = jmin<int64> ((int64) pt.hz.size() - 1, e / pt.hop);
    double sum = 0; int n = 0;
    for (int64 f = f0; f <= f1; ++f)
        if (pt.hz[(size_t) f] > 0) { sum += hzToMidi (pt.hz[(size_t) f]); ++n; }
    return n > 0 ? (float) (sum / n) : fallback;
}

//==============================================================================
// Segmentación en notas
std::vector<Note> Engine::segment (const PitchTrack& pt, const Capture& c, int& nextId)
{
    std::vector<Note> out;
    const int n = (int) pt.hz.size();
    auto midiAt = [&] (int i) { return hzToMidi (pt.hz[(size_t) i]); };

    int i = 0;
    while (i < n)
    {
        if (pt.hz[(size_t) i] <= 0) { ++i; continue; }

        const int s = i;
        int lastVoiced = i, j = i, deviate = 0, nextStart = -1;
        std::vector<float> recent;

        for (; j < n; ++j)
        {
            if (pt.hz[(size_t) j] <= 0)
            {
                int g = j;
                while (g < n && pt.hz[(size_t) g] <= 0) ++g;
                if (g - j >= 4 || g >= n) break;       // silencio largo: termina la nota
                j = g - 1;                              // hueco corto: se puentea
                continue;
            }
            const float m = midiAt (j);
            if (recent.size() >= 4)
            {
                float ref = 0.f;
                for (float v : recent) ref += v;
                ref /= (float) recent.size();
                if (std::abs (m - ref) > 0.8f)
                {
                    if (++deviate >= 4) { lastVoiced = j - 4; nextStart = j - 3; break; }
                }
                else deviate = 0;
            }
            recent.push_back (m);
            if (recent.size() > 12) recent.erase (recent.begin());
            lastVoiced = j;
        }

        const int e = lastVoiced;
        if (e - s + 1 >= 6)
        {
            Note nt;
            nt.id = nextId++;
            nt.start = jmax<int64> (0, (int64) s * pt.hop - pt.hop / 2);
            nt.end   = jmin<int64> (c.length, (int64) e * pt.hop + pt.hop / 2);
            nt.detected = meanMidi (pt, nt.start, nt.end, 60.f);
            nt.target = nt.detected;
            if (nt.end > nt.start) out.push_back (nt);
        }
        i = (nextStart > s) ? nextStart : jmax (j, s + 1);
    }
    return out;
}

//==============================================================================
void Engine::contours (const PitchTrack& pt, const Note& n, double sr, float vibRate,
                       std::vector<float>& orig, std::vector<float>& tgt, int& fStart)
{
    const int hop = pt.hop;
    const int total = (int) pt.hz.size();
    fStart = jlimit (0, jmax (0, total - 1), (int) (n.start / hop));
    const int fEnd = jlimit (fStart, jmax (0, total - 1), (int) (n.end / hop) + 1);
    const int m = fEnd - fStart + 1;

    orig.assign ((size_t) m, -1000.f);
    for (int i = 0; i < m; ++i)
        if (pt.hz[(size_t) (fStart + i)] > 0) orig[(size_t) i] = hzToMidi (pt.hz[(size_t) (fStart + i)]);

    // rellenar huecos sordos con el vecino más cercano
    float last = -1000.f;
    for (int i = 0; i < m; ++i) { if (orig[(size_t) i] > -999.f) last = orig[(size_t) i]; else if (last > -999.f) orig[(size_t) i] = last; }
    last = -1000.f;
    for (int i = m - 1; i >= 0; --i) { if (orig[(size_t) i] > -999.f && orig[(size_t) i] != -1000.f) last = orig[(size_t) i]; else if (last > -999.f) orig[(size_t) i] = last; }
    for (auto& v : orig) if (v < -999.f) v = n.detected;

    std::vector<float> dev ((size_t) m), slow ((size_t) m);
    for (int i = 0; i < m; ++i) dev[(size_t) i] = orig[(size_t) i] - n.detected;

    const int R = jmax (1, (int) std::lround (0.06 * sr / hop));     // ±60 ms
    for (int i = 0; i < m; ++i)
    {
        float s = 0.f; int cnt = 0;
        for (int k = jmax (0, i - R); k <= jmin (m - 1, i + R); ++k) { s += dev[(size_t) k]; ++cnt; }
        slow[(size_t) i] = s / (float) cnt;
    }

    tgt.assign ((size_t) m, 0.f);
    for (int i = 0; i < m; ++i)
    {
        const float fast = dev[(size_t) i] - slow[(size_t) i];
        float t = n.target + n.mod * fast + n.drift * slow[(size_t) i];
        if (n.vibrato > 1e-3f)
        {
            const double sec = ((double) (fStart + i) * hop - (double) n.start) / sr;
            const float ramp = smooth ((float) (sec / 0.25));
            t += n.vibrato * ramp * (float) std::sin (MathConstants<double>::twoPi * vibRate * sec);
        }
        tgt[(size_t) i] = t;
    }
}

bool Engine::splitNote (std::vector<Note>& ns, int index, int64 at, const PitchTrack& pt, int newId)
{
    if (index < 0 || index >= (int) ns.size()) return false;
    Note a = ns[(size_t) index];
    const int64 minLen = (int64) pt.hop * 3;
    if (at - a.start < minLen || a.end - at < minLen) return false;

    const float rel = a.target - a.detected;
    Note b = a;
    b.id = newId; b.start = at; a.end = at;
    a.fadeOut = 0.f; b.fadeIn = 0.f;
    a.detected = meanMidi (pt, a.start, a.end, a.detected);
    b.detected = meanMidi (pt, b.start, b.end, b.detected);
    a.target = a.detected + rel;
    b.target = b.detected + rel;
    ns[(size_t) index] = a;
    ns.insert (ns.begin() + index + 1, b);
    return true;
}

//==============================================================================
// PSOLA: sintetiza una nota con otro tono (y opcionalmente otros formantes / duración)
static void psola (const Capture& c, const PitchTrack& pt, const Note& n,
                   const std::vector<float>& orig, const std::vector<float>& shift, int fStart,
                   float formantSemis, std::vector<float>& yL, std::vector<float>& yR)
{
    const double sr = c.sr;
    const int hop = pt.hop;
    const int64 outLen = (int64) yL.size();

    auto interp = [&] (const std::vector<float>& v, double tAbs)
    {
        const double u = tAbs / hop - fStart;
        if (u <= 0.0) return v.front();
        if (u >= (double) v.size() - 1.0) return v.back();
        const int i = (int) u;
        const float fr = (float) (u - i);
        return v[(size_t) i] * (1.f - fr) + v[(size_t) i + 1] * fr;
    };
    auto periodAt = [&] (double tAbs)
    {
        const double T = sr / midiToHz (interp (orig, tAbs));
        return jlimit (sr / 1200.0, sr / 45.0, T);
    };
    auto sampleAt = [&] (const std::vector<float>& v, double p)
    {
        if (p < 0.0 || p >= (double) c.length - 1.0) return 0.f;
        const int64 i = (int64) p;
        const float f = (float) (p - (double) i);
        return v[(size_t) i] * (1.f - f) + v[(size_t) i + 1] * f;
    };

    // --- marcas de tono (picos de la forma de onda, uno por periodo)
    std::vector<int64> marks;
    const double T0 = periodAt ((double) n.start);
    float pk = 0.f; int pol = 1;
    for (int64 i = n.start; i < n.start + (int64) (3 * T0) && i < n.end; ++i)
    {
        const float v = c.mono (i);
        if (std::abs (v) > pk) { pk = std::abs (v); pol = v >= 0.f ? 1 : -1; }
    }
    auto peakNear = [&] (double centre, double halfw)
    {
        const int64 lo = (int64) (centre - halfw), hi = (int64) (centre + halfw);
        int64 best = lo; float bv = -1e9f;
        for (int64 i = lo; i <= hi; ++i)
        {
            const float v = (float) pol * c.mono (i);
            if (v > bv) { bv = v; best = i; }
        }
        return best;
    };
    int64 p = peakNear ((double) n.start + T0 * 0.5, T0 * 0.5);
    marks.push_back (p);
    while (p < n.end + (int64) T0)
    {
        const double T = periodAt ((double) p);
        int64 q = peakNear ((double) p + T, T * 0.2);
        if (q <= p) q = p + (int64) T;
        marks.push_back (q);
        p = q;
    }

    // --- síntesis por solapamiento y suma de granos
    const double fr = std::pow (2.0, formantSemis / 12.0);
    const double stretch = (double) outLen / (double) jmax<int64> (1, n.length());
    double ts = 0.0;
    while (ts < (double) outLen)
    {
        const double tAbs = (double) n.start + ts / stretch;
        auto it = std::lower_bound (marks.begin(), marks.end(), (int64) tAbs);
        size_t k = it == marks.end() ? marks.size() - 1 : (size_t) (it - marks.begin());
        if (k > 0 && std::abs ((double) marks[k - 1] - tAbs) < std::abs ((double) marks[k] - tAbs)) --k;

        const double Tin = periodAt ((double) marks[k]);
        const double ratio = std::pow (2.0, (double) interp (shift, tAbs) / 12.0);
        const double Tout = Tin / ratio;
        const int Hn = jmax (8, (int) std::lround (Tin / fr));
        const float scale = (float) (Tout / Hn);
        const int64 centre = (int64) std::llround (ts);
        const double m = (double) marks[k];

        for (int j = -Hn; j <= Hn; ++j)
        {
            const int64 o = centre + j;
            if (o < 0 || o >= outLen) continue;
            const float w = 0.5f * (1.f + std::cos (MathConstants<float>::pi * (float) j / (float) Hn));
            const double sp = m + (double) j * fr;
            yL[(size_t) o] += w * scale * sampleAt (c.L, sp);
            yR[(size_t) o] += w * scale * sampleAt (c.R, sp);
        }
        ts += Tout;
    }
}

// Ganancia, fundidos y suavizado de bordes
static void applyEnvelope (std::vector<float>& yL, std::vector<float>& yR, int64 outLen,
                           const Note& n, double sr, float extraGain)
{
    const float g = n.muted ? 0.f : Decibels::decibelsToGain (n.gainDb) * extraGain;
    const int64 edge = jmax<int64> (8, (int64) (0.003 * sr));
    const int64 fi = jmax<int64> (edge, (int64) (n.fadeIn * 0.001 * sr));
    const int64 fo = jmax<int64> (edge, (int64) (n.fadeOut * 0.001 * sr));
    for (int64 j = 0; j < outLen; ++j)
    {
        float e = g;
        if (j < fi) e *= smooth ((float) j / (float) fi);
        if (outLen - 1 - j < fo) e *= smooth ((float) (outLen - 1 - j) / (float) fo);
        yL[(size_t) j] *= e;
        yR[(size_t) j] *= e;
    }
}

std::shared_ptr<Rendered> Engine::renderClean (const Capture& c)
{
    auto r = std::make_shared<Rendered>();
    r->length = c.length;
    r->sr = c.sr;
    r->leadL = c.L;
    r->leadR = c.R;
    r->harmL.assign ((size_t) c.length, 0.f);
    r->harmR = r->harmL;
    return r;
}

std::shared_ptr<Rendered> Engine::render (const Capture& c, const PitchTrack& pt, std::vector<Note> notes,
                                          const std::vector<Voice>& voices, float vibRate, bool harmOn,
                                          bool snapHarm, int key, int scale, const AbortFn& abort)
{
    auto r = std::make_shared<Rendered>();
    const int64 len = c.length;
    r->length = len;
    r->sr = c.sr;
    r->leadL = c.L;
    r->leadR = c.R;
    r->harmL.assign ((size_t) len, 0.f);
    r->harmR = r->harmL;

    std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    const double sr = c.sr;
    const int64 edge = jmax<int64> (8, (int64) (0.003 * sr));

    for (size_t ni = 0; ni < notes.size(); ++ni)
    {
        if (abort && abort()) return nullptr;

        Note n = notes[ni];
        const int64 limit = ni + 1 < notes.size() ? notes[ni + 1].start : len;
        const float maxStretch = (float) (limit - n.start) / (float) jmax<int64> (1, n.length());
        n.stretch = jlimit (0.25f, jmax (1.f, maxStretch), n.stretch);
        const int64 fullLen = jmax<int64> (1, (int64) std::llround ((double) n.length() * n.stretch));

        std::vector<float> orig, tgt;
        int fStart = 0;
        contours (pt, n, sr, vibRate, orig, tgt, fStart);

        // ---------------- voz principal
        if (n.isEdited())
        {
            std::vector<float> yL, yR;
            if (n.needsPitchWork())
            {
                std::vector<float> shift (tgt.size());
                for (size_t i = 0; i < tgt.size(); ++i) shift[i] = tgt[i] - orig[i];
                yL.assign ((size_t) fullLen, 0.f);
                yR = yL;
                psola (c, pt, n, orig, shift, fStart, n.formant, yL, yR);
            }
            else
            {
                yL.assign (c.L.begin() + n.start, c.L.begin() + n.end);
                yR.assign (c.R.begin() + n.start, c.R.begin() + n.end);
            }
            const int64 outLen = jmax<int64> (1, (int64) std::llround ((double) yL.size() * n.trim));
            applyEnvelope (yL, yR, outLen, n, sr, 1.f);

            for (int64 i = n.start; i < n.end && i < len; ++i)       // se retira el original
            {
                const int64 k = jmin (i - n.start, n.end - 1 - i);
                const float w = k >= edge ? 1.f : smooth ((float) k / (float) edge);
                r->leadL[(size_t) i] *= (1.f - w);
                r->leadR[(size_t) i] *= (1.f - w);
            }
            for (int64 j = 0; j < outLen; ++j)
            {
                const int64 pos = n.start + n.shift + j;
                if (pos < 0) continue;
                if (pos >= len) break;
                r->leadL[(size_t) pos] += yL[(size_t) j];
                r->leadR[(size_t) pos] += yR[(size_t) j];
            }
        }

        // ---------------- armonías
        if (n.muted || ! harmOn) continue;                 // sin armonizador no se procesa nada
        for (size_t vi = 0; vi < voices.size(); ++vi)
        {
            const Voice& v = voices[vi];
            float delta = (float) v.semitones;
            if (snapHarm && scale > 0)
                delta = Scales::snap (n.target + (float) v.semitones, key, scale) - n.target;
            delta += v.tune / 100.f;

            std::vector<float> shift (tgt.size());
            for (size_t i = 0; i < tgt.size(); ++i) shift[i] = tgt[i] + delta - orig[i];

            std::vector<float> yL ((size_t) fullLen, 0.f), yR ((size_t) fullLen, 0.f);
            psola (c, pt, n, orig, shift, fStart, n.formant, yL, yR);

            const int64 outLen = jmax<int64> (1, (int64) std::llround ((double) fullLen * n.trim));
            applyEnvelope (yL, yR, outLen, n, sr, Decibels::decibelsToGain (v.levelDb));

            const float width = (1.f - jlimit (-1.f, 1.f, v.stereo)) * 0.5f;       // 0 = mono, 1 = muy ancho
            const float pan = ((vi % 2 == 0) ? -1.f : 1.f) * width;
            const float ang = (pan + 1.f) * MathConstants<float>::pi * 0.25f;
            const float gl = std::cos (ang) * 1.41421356f, gr = std::sin (ang) * 1.41421356f;

            for (int64 j = 0; j < outLen; ++j)
            {
                const int64 pos = n.start + n.shift + j;
                if (pos < 0) continue;
                if (pos >= len) break;
                r->harmL[(size_t) pos] += yL[(size_t) j] * gl;
                r->harmR[(size_t) pos] += yR[(size_t) j] * gr;
            }
        }
    }
    return r;
}
