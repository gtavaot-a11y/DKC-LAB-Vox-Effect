#pragma once
// Brush Lab effect engine: offline, one painted word at a time. Every effect returns wet audio only.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>

namespace brush
{
enum Fx { swell, stutter, throwFx, deep, high, tape, doubler, numFx };

struct ParamInfo { const char* name; float def; };
struct FxInfo { const char* name; const char* hint; juce::uint32 colour; bool replaces; ParamInfo p[4]; };

inline const FxInfo& info (int fx)
{
    static const FxInfo table[numFx] = {
        { "Swell",     "reverse reverb into the word",  0xffffb54a, false, { { "Length", 0.75f },  { "Space", 0.5f },   { "Tone", 0.6f },   { "Level", 0.62f } } },
        { "Stutter",   "repeats before the word",       0xff35d0ba, false, { { "Repeats", 0.29f }, { "Rate", 0.4f },    { "Fade in", 0.4f },{ "Level", 0.66f } } },
        { "Throw",     "echoes off the end",            0xffff6f61, false, { { "Time", 0.6f },     { "Feedback", 0.5f },{ "Tone", 0.55f },  { "Level", 0.6f } } },
        { "Deep",      "lower, darker voice",           0xffb876ff, true,  { { "Pitch", 0.36f },   { "Body", 0.6f },    { "Grit", 0.25f },  { "Level", 0.707f } } },
        { "High",      "a layer up to an octave above", 0xffc6f04f, false, { { "Pitch", 1.0f },    { "Formant", 0.3f }, { "Air", 0.4f },    { "Level", 0.5f } } },
        { "Tape stop", "the word slows to a stop",      0xff6f9bff, true,  { { "Stop time", 1.0f },{ "Curve", 0.4f },   { "Tone", 0.8f },   { "Level", 0.707f } } },
        { "Doubler",   "two loose takes, left and right",0xffff8fd0,false, { { "Width", 1.0f },    { "Looseness", 0.45f },{ "Delay", 0.4f },{ "Level", 0.55f } } },
    };
    return table[juce::jlimit (0, (int) numFx - 1, fx)];
}

struct Region
{
    int id = 0, fx = 0;
    double start = 0, end = 0;               // seconds from the start of the capture
    std::array<float, 4> p { 0, 0, 0, 0 };
    bool replace = false;
};

struct Clip                                   // rendered wet audio, placed on the capture's timeline
{
    int id = 0, fx = 0;
    juce::int64 offset = 0;                   // samples from the start of the capture
    juce::AudioBuffer<float> audio;           // stereo
};

inline int pick (float v, int n)              { return juce::jlimit (0, n - 1, (int) std::lround (v * (float) (n - 1))); }
inline float levelGain (float v)              { return 2.0f * v * v; }

struct Division { const char* name; double beats; };
inline Division swellLen (float v)  { static const Division d[] { {"1/2 beat",0.5},{"1 beat",1},{"2 beats",2},{"1 bar",4},{"2 bars",8} };                return d[pick (v, 5)]; }
inline Division stutRate (float v)  { static const Division d[] { {"1/4",1},{"1/4 T",2.0/3},{"1/8",0.5},{"1/8 T",1.0/3},{"1/16",0.25},{"1/32",0.125} }; return d[pick (v, 6)]; }
inline Division throwTime (float v) { static const Division d[] { {"1/16",0.25},{"1/8",0.5},{"1/8 dot",0.75},{"1/4",1},{"1/4 dot",1.5},{"1/2",2} };      return d[pick (v, 6)]; }

inline int numSteps (int fx, int i)
{
    if (fx == swell && i == 0) return 5;
    if (fx == stutter && i == 0) return 8;
    if ((fx == stutter && i == 1) || (fx == throwFx && i == 0)) return 6;
    if ((fx == deep || fx == high) && i == 0) return 12;
    return 0;
}

inline juce::String paramText (int fx, int i, float v)
{
    if (i == 3)
        return v < 0.01f ? juce::String ("off") : juce::String (juce::Decibels::gainToDecibels (levelGain (v)), 1) + " dB";
    if (i == 0)
        switch (fx)
        {
            case swell:   return swellLen (v).name;
            case stutter: return juce::String (1 + pick (v, 8)) + "x";
            case throwFx: return throwTime (v).name;
            case deep:    return "-" + juce::String (1 + pick (v, 12)) + " st";
            case high:    return "+" + juce::String (1 + pick (v, 12)) + " st";
            case tape:    return juce::String (juce::roundToInt (20 + 80 * v)) + "% of word";
            default: break;
        }
    if (fx == stutter && i == 1) return stutRate (v).name;
    if (fx == doubler && i == 2) return juce::String (juce::roundToInt (8 + 32 * v)) + " ms";
    return juce::String (juce::roundToInt (v * 100)) + "%";
}

//==============================================================================
struct OnePole
{
    float a = 1, z = 0;
    void lowpass (double hz, double sr)  { a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * juce::jmin (hz, sr * 0.49) / sr)); }
    float lp (float x)                   { return z += a * (x - z); }
    float hp (float x)                   { return x - lp (x); }
};

inline double toneHz (float v)           { return 700.0 * std::pow (25.0, (double) v); }     // 700 Hz .. 17.5 kHz

inline float peakOf (const std::vector<float>& v)
{
    float m = 0; for (auto x : v) m = juce::jmax (m, std::abs (x)); return m;
}

inline float edgeFade (juce::int64 i, juce::int64 n, juce::int64 f)
{
    if (f <= 0) return 1.0f;
    const auto d = juce::jmin (i, n - 1 - i);
    return d >= f ? 1.0f : 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) juce::jmax ((juce::int64) 0, d) / (float) f);
}

// Windowed-sinc read at a fractional position. cutoff < 1 when reading faster than real time.
inline float sincRead (const std::vector<float>& s, double pos, double cutoff)
{
    const int half = 16;
    const auto base = (juce::int64) std::floor (pos);
    const int reach = (int) std::ceil (half / cutoff);
    double sum = 0, wsum = 0;
    for (juce::int64 k = base - reach + 1; k <= base + reach; ++k)
    {
        const double d = (pos - (double) k) * cutoff;
        if (std::abs (d) >= half) continue;
        const double pd = juce::MathConstants<double>::pi * d;
        const double w = (std::abs (d) < 1e-9 ? 1.0 : std::sin (pd) / pd) * (0.5 + 0.5 * std::cos (pd / half));
        wsum += w;
        if (k >= 0 && k < (juce::int64) s.size()) sum += w * s[(size_t) k];
    }
    return wsum > 1e-9 ? (float) (sum / wsum) : 0.0f;
}

//==============================================================================
// Phase-locked vocoder. ratio = pitch ratio; formant = how far the vocal tract moves (1 = natural).
inline std::vector<float> pitchShift (const std::vector<float>& in, double ratio, double formant, double sr)
{
    const int order = sr > 60000 ? 12 : 11, N = 1 << order, H = N / 8, bins = N / 2 + 1;
    const auto outLen = (juce::int64) in.size();
    const auto stretched = (juce::int64) std::ceil ((double) outLen * ratio) + 2 * N;
    std::vector<float> st ((size_t) stretched, 0.0f), norm ((size_t) stretched, 0.0f), win ((size_t) N);
    for (int i = 0; i < N; ++i)
        win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);

    juce::dsp::FFT fft (order);
    using C = juce::dsp::Complex<float>;
    std::vector<C> t ((size_t) N), X ((size_t) N), P ((size_t) N), Y ((size_t) N);
    std::vector<float> mag ((size_t) bins), env ((size_t) bins);
    std::vector<C> prevY ((size_t) bins, C (0, 0));
    std::vector<int> peaks;

    auto spectrum = [&] (double centre, std::vector<C>& dst)
    {
        const auto s0 = (juce::int64) std::llround (centre) - N / 2;
        for (int i = 0; i < N; ++i)
        {
            const auto k = s0 + i;
            t[(size_t) i] = C (k >= 0 && k < outLen ? in[(size_t) k] * win[(size_t) i] : 0.0f, 0.0f);
        }
        fft.perform (t.data(), dst.data(), false);
    };

    const bool warp = std::abs (ratio / formant - 1.0) > 0.01;
    const int lifter = (int) (sr * 0.0018);
    bool first = true;

    for (juce::int64 m = 0; m * H < stretched - N; ++m)
    {
        const double centre = std::round ((double) (m * H) / ratio);
        if (centre > (double) (outLen + N)) break;
        spectrum (centre, X);
        spectrum (centre - H, P);

        float top = 0;
        for (int k = 0; k < bins; ++k) { mag[(size_t) k] = std::abs (X[(size_t) k]); top = juce::jmax (top, mag[(size_t) k]); }

        if (top < 1.0e-6f) { std::fill (prevY.begin(), prevY.end(), C (0, 0)); first = true; }
        else
        {
            peaks.clear();
            for (int k = 2; k < bins - 2; ++k)
            {
                const float a = mag[(size_t) k];
                if (a > mag[(size_t) k - 1] && a >= mag[(size_t) k + 1] && a > mag[(size_t) k - 2] && a >= mag[(size_t) k + 2]) peaks.push_back (k);
            }
            if (peaks.empty()) peaks.push_back (1);

            size_t pi = 0;
            C rot (1, 0);
            int hi = -1;
            for (int k = 0; k < bins; ++k)
            {
                if (k > hi)
                {
                    if (hi >= 0) ++pi;
                    const int pk = peaks[pi];
                    hi = pi + 1 < peaks.size() ? (pk + peaks[pi + 1]) / 2 : bins - 1;
                    rot = C (1, 0);
                    if (! first)
                    {
                        // output phase = last output phase + the phase the input really advanced over one hop
                        const C want = prevY[(size_t) pk] * std::conj (P[(size_t) pk]);
                        const float w = std::abs (want);
                        if (w > 1.0e-12f) rot = want / w;
                    }
                }
                Y[(size_t) k] = X[(size_t) k] * rot;
            }
            for (int k = 0; k < bins; ++k) prevY[(size_t) k] = Y[(size_t) k];
            first = false;

            if (warp)
            {
                const float floorMag = top * 1.0e-4f;
                for (int k = 0; k < N; ++k)
                    t[(size_t) k] = C (std::log (juce::jmax (floorMag, mag[(size_t) (k < bins ? k : N - k)])), 0);
                fft.perform (t.data(), P.data(), true);
                for (int k = lifter; k <= N - lifter; ++k) P[(size_t) k] = C (0, 0);
                fft.perform (P.data(), t.data(), false);
                for (int k = 0; k < bins; ++k) env[(size_t) k] = t[(size_t) k].real();
                for (int k = 0; k < bins; ++k)
                {
                    const double src = (double) k * ratio / formant;
                    const int i0 = juce::jmin ((int) src, bins - 1), i1 = juce::jmin (i0 + 1, bins - 1);
                    const float e = env[(size_t) i0] + (float) (src - i0) * (env[(size_t) i1] - env[(size_t) i0]);
                    Y[(size_t) k] *= std::exp (juce::jlimit (-5.0f, 3.0f, e - env[(size_t) k]));
                }
            }

            Y[0] = C (Y[0].real(), 0); Y[(size_t) bins - 1] = C (Y[(size_t) bins - 1].real(), 0);
            for (int k = bins; k < N; ++k) Y[(size_t) k] = std::conj (Y[(size_t) (N - k)]);
            fft.perform (Y.data(), t.data(), true);
            for (int i = 0; i < N; ++i) st[(size_t) (m * H + i)] += t[(size_t) i].real() * win[(size_t) i];
        }
        for (int i = 0; i < N; ++i) norm[(size_t) (m * H + i)] += win[(size_t) i] * win[(size_t) i];
    }
    for (size_t i = 0; i < st.size(); ++i) st[i] /= juce::jmax (0.5f, norm[i]);

    std::vector<float> out ((size_t) outLen);
    const double cutoff = juce::jmin (1.0, 1.0 / ratio) * 0.97;
    for (juce::int64 i = 0; i < outLen; ++i)
        out[(size_t) i] = sincRead (st, (double) i * ratio + N / 2, cutoff);
    return out;
}

//==============================================================================
struct Verb                                   // eight-line feedback delay network with an exact decay time
{
    std::vector<float> d[8]; size_t w[8] {}; float g[8] {}; OnePole damp[8];
    Verb (double sr, double rt60, float space, double toneFreq)
    {
        const double ms[8] { 29.7, 37.1, 41.1, 43.7, 53.3, 61.7, 71.3, 79.9 };
        for (int i = 0; i < 8; ++i)
        {
            const double len = ms[i] * 0.001 * (0.45 + 1.1 * space);
            d[i].assign ((size_t) juce::jmax (8.0, len * sr), 0.0f);
            g[i] = (float) std::pow (10.0, -3.0 * len / rt60);
            damp[i].lowpass (toneFreq, sr);
        }
    }
    void process (float x, float& l, float& r)
    {
        float o[8], sum = 0;
        for (int i = 0; i < 8; ++i) { o[i] = damp[i].lp (d[i][w[i]]) * g[i]; sum += o[i]; }
        sum *= 0.25f;
        for (int i = 0; i < 8; ++i)
        {
            d[i][w[i]] = x * ((i & 2) ? -0.5f : 0.5f) + o[i] - sum;
            if (++w[i] >= d[i].size()) w[i] = 0;
        }
        l = o[0] - o[2] + o[4] - o[6];
        r = o[1] - o[3] + o[5] - o[7];
    }
};

//==============================================================================
inline std::shared_ptr<Clip> render (const Region& r, const std::vector<float>& src, double sr, double bpm)
{
    auto clip = std::make_shared<Clip>();
    clip->id = r.id; clip->fx = r.fx;
    const auto total = (juce::int64) src.size();
    const auto s0 = juce::jlimit ((juce::int64) 0, total, (juce::int64) std::llround (r.start * sr));
    const auto s1 = juce::jlimit (s0, total, (juce::int64) std::llround (r.end * sr));
    const auto n = s1 - s0;
    if (n < 32) { clip->audio.setSize (2, 1); clip->audio.clear(); return clip; }

    const double beat = 60.0 / juce::jlimit (20.0, 400.0, bpm) * sr;
    const float gain = levelGain (r.p[3]);
    const auto fade = juce::jmin ((juce::int64) (0.005 * sr), n / 4);
    std::vector<float> word (src.begin() + s0, src.begin() + s1);
    for (juce::int64 i = 0; i < n; ++i) word[(size_t) i] *= edgeFade (i, n, fade);

    auto make = [&] (juce::int64 offset, juce::int64 length)
    {
        clip->offset = offset;
        clip->audio.setSize (2, (int) juce::jmax ((juce::int64) 1, length));
        clip->audio.clear();
    };
    auto L = [&] { return clip->audio.getWritePointer (0); };
    auto R = [&] { return clip->audio.getWritePointer (1); };

    // The voice around the word, so analysis windows never see a hard edge.
    auto shifted = [&] (double ratio, double formant)
    {
        const juce::int64 pad = 4096;
        std::vector<float> ctx ((size_t) (n + 2 * pad), 0.0f);
        for (juce::int64 i = 0; i < (juce::int64) ctx.size(); ++i)
        {
            const auto k = s0 - pad + i;
            if (k >= 0 && k < total) ctx[(size_t) i] = src[(size_t) k];
        }
        auto o = pitchShift (ctx, ratio, formant, sr);
        return std::vector<float> (o.begin() + pad, o.begin() + pad + n);
    };

    switch (r.fx)
    {
        case swell:
        {
            // Reverse the word, reverberate it, reverse again: the tail now rises into the word.
            const auto lead = (juce::int64) (swellLen (r.p[0]).beats * beat);
            const auto len = lead + n;
            Verb verb (sr, 1.7 * (double) lead / sr, r.p[1], toneHz (r.p[2]));
            make (s0 - lead, len);
            OnePole low; low.lowpass (140, sr);
            float pk = 1.0e-9f;
            for (juce::int64 i = 0; i < len; ++i)
            {
                float a, b;
                verb.process (low.hp (i < n ? word[(size_t) (n - 1 - i)] : 0.0f), a, b);
                const auto at = (int) (len - 1 - i);
                const float in = juce::jmin (1.0f, (float) at / (0.15f * (float) lead));
                const float past = at > lead ? (float) (at - lead) / (float) juce::jmin (n, (juce::int64) (0.35 * sr)) : 0.0f;
                const float shape = in * in * juce::jmax (0.0f, 1.0f - past);
                L()[at] = a * shape; R()[at] = b * shape;
                pk = juce::jmax (pk, std::abs (L()[at]), std::abs (R()[at]));
            }
            clip->audio.applyGain (gain * peakOf (word) / pk);
            break;
        }
        case stutter:
        {
            const int reps = 1 + pick (r.p[0], 8);
            const double step = stutRate (r.p[1]).beats * beat;
            const auto slice = juce::jmin (n, (juce::int64) step);
            const auto lead = (juce::int64) std::llround (reps * step);
            make (s0 - lead, lead);
            for (int k = 0; k < reps; ++k)
            {
                const auto at = (juce::int64) std::llround (k * step);
                const float ramp = (float) (k + 1) / (float) (reps + 1);
                const float g = gain * (1.0f - r.p[2] * (1.0f - ramp));
                const float pan = (k & 1) ? 0.18f : -0.18f;
                for (juce::int64 i = 0; i < slice && at + i < lead; ++i)
                {
                    const float x = src[(size_t) (s0 + i)] * edgeFade (i, slice, juce::jmin ((juce::int64) (0.006 * sr), slice / 4)) * g;
                    L()[at + i] += x * (1.0f - pan); R()[at + i] += x * (1.0f + pan);
                }
            }
            break;
        }
        case throwFx:
        {
            const auto d = (juce::int64) juce::jmax (64.0, throwTime (r.p[0]).beats * beat);
            const float fb = 0.85f * r.p[1];
            const int echoes = fb < 0.02f ? 1 : juce::jlimit (1, 24, 1 + (int) std::ceil (std::log (0.004f) / std::log (fb)));
            make (s0 + d, d * (echoes - 1) + n);
            auto echo = word;                                      // each pass is filtered again, like a real delay
            float g = gain * 0.9f;
            for (int k = 0; k < echoes; ++k)
            {
                OnePole lp1, lp2, hp;
                lp1.lowpass (toneHz (r.p[2]), sr); lp2.lowpass (toneHz (r.p[2]) * 1.3, sr); hp.lowpass (160, sr);
                for (auto& x : echo) x = hp.hp (lp2.lp (lp1.lp (x)));
                const float left = (k & 1) ? 0.25f : 1.0f, right = (k & 1) ? 1.0f : 0.25f;
                for (juce::int64 i = 0; i < n; ++i)
                {
                    L()[d * k + i] += echo[(size_t) i] * g * left;
                    R()[d * k + i] += echo[(size_t) i] * g * right;
                }
                g *= fb;
            }
            break;
        }
        case deep:
        {
            const double ratio = std::pow (2.0, -(1 + pick (r.p[0], 12)) / 12.0);
            auto o = shifted (ratio, std::pow (2.0, -7.0 * r.p[1] / 12.0));
            const float pk = juce::jmax (1.0e-6f, peakOf (o)), target = peakOf (word), drive = 1.0f + 9.0f * r.p[2] * r.p[2];
            make (s0, n);
            OnePole lp; lp.lowpass (9000 - 4500 * r.p[2], sr);
            for (juce::int64 i = 0; i < n; ++i)
            {
                float x = o[(size_t) i] / pk;
                x = std::tanh (x * drive) / std::tanh (drive);
                x = lp.lp (x) * target * gain * edgeFade (i, n, fade);
                L()[i] = x; R()[i] = x;
            }
            break;
        }
        case high:
        {
            const double st = 1 + pick (r.p[0], 12), ratio = std::pow (2.0, st / 12.0);
            auto o = shifted (ratio, std::pow (2.0, st * r.p[1] / 12.0));
            make (s0, n);
            OnePole hp, hp2; hp.lowpass (120 + 700 * r.p[2], sr); hp2.lowpass (120 + 700 * r.p[2], sr);
            const auto haas = (juce::int64) (0.009 * sr);
            for (juce::int64 i = 0; i < n; ++i) o[(size_t) i] = hp2.hp (hp.hp (o[(size_t) i])) * gain * edgeFade (i, n, fade);
            for (juce::int64 i = 0; i < n; ++i)
            {
                const float late = i >= haas ? o[(size_t) (i - haas)] : 0.0f;
                L()[i] = 0.85f * o[(size_t) i] + 0.25f * late;
                R()[i] = 0.85f * o[(size_t) i] - 0.25f * late;
            }
            break;
        }
        case tape:
        {
            const auto stop = juce::jmax ((juce::int64) 64, (juce::int64) ((0.2 + 0.8 * r.p[0]) * (double) n));
            const double curve = 0.5 + 2.0 * r.p[1];
            make (s0, n);
            double pos = 0; float z = 0;
            for (juce::int64 i = 0; i < juce::jmin (stop, n); ++i)
            {
                const double speed = std::pow (1.0 - (double) i / (double) stop, curve);
                const float a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * juce::jmin (0.49 * sr, toneHz (r.p[2]) * (0.08 + 0.92 * speed)) / sr));
                z += a * (sincRead (src, (double) s0 + pos, 1.0) - z);
                const float x = z * gain * (float) juce::jmin (1.0, speed * 6.0) * edgeFade (i, n, fade);
                L()[i] = x; R()[i] = x;
                pos += speed;
            }
            break;
        }
        case doubler:
        {
            // Two takes that drift in time, which also drifts their pitch, as a second singer would.
            const double base = (8 + 32 * r.p[2]) * 0.001 * sr, depth = (0.5 + 5.5 * r.p[1]) * 0.001 * sr;
            const auto len = n + (juce::int64) (base * 1.4 + depth * 2);
            make (s0, len);
            const float w = r.p[0];
            for (int take = 0; take < 2; ++take)
            {
                const double tb = take == 0 ? base : base * 1.37, ph = take == 0 ? 0.4 + r.id : 2.9 + 1.7 * r.id;
                OnePole hp; hp.lowpass (take == 0 ? 130 : 170, sr);
                for (juce::int64 i = 0; i < len; ++i)
                {
                    const double tm = (double) i / sr;
                    const double wob = 0.6 * std::sin (juce::MathConstants<double>::twoPi * (take == 0 ? 0.53 : 0.41) * tm + ph)
                                     + 0.4 * std::sin (juce::MathConstants<double>::twoPi * (take == 0 ? 1.37 : 1.73) * tm + ph * 2.1);
                    const float x = hp.hp (sincRead (word, (double) i - tb - depth * (1.0 + wob) * 0.5, 1.0)) * gain * 0.85f;
                    const float same = 0.5f + 0.5f * w, other = 0.5f - 0.5f * w;
                    L()[i] += x * (take == 0 ? same : other);
                    R()[i] += x * (take == 0 ? other : same);
                }
            }
            break;
        }
        default: make (s0, 1); break;
    }

    if (clip->offset < 0)                      // trimmed where the effect would begin before the capture
    {
        const int cut = (int) juce::jmin ((juce::int64) clip->audio.getNumSamples() - 1, -clip->offset);
        juce::AudioBuffer<float> b (2, clip->audio.getNumSamples() - cut);
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, clip->audio, c, cut, b.getNumSamples());
        b.applyGainRamp (0, juce::jmin (b.getNumSamples(), 256), 0.0f, 1.0f);
        clip->audio = std::move (b); clip->offset = 0;
    }
    return clip;
}

//==============================================================================
// Finds sung words: splits at silences, then at deep valleys inside long phrases.
inline std::vector<juce::Range<double>> findWords (const std::vector<float>& s, double sr)
{
    const int hop = juce::jmax (1, (int) (sr * 0.01));
    std::vector<float> e;
    for (size_t i = 0; i < s.size(); i += (size_t) hop)
    {
        double sum = 0; size_t c = 0;
        for (size_t k = i; k < juce::jmin (s.size(), i + (size_t) hop * 2); ++k, ++c) sum += (double) s[k] * s[k];
        e.push_back ((float) std::sqrt (sum / (double) juce::jmax ((size_t) 1, c)));
    }
    std::vector<juce::Range<double>> out;
    if (e.empty()) return out;
    const float thr = juce::jmax (1.0e-5f, *std::max_element (e.begin(), e.end()) * 0.035f);

    auto add = [&] (int a, int b) { if (b - a >= 5) out.push_back ({ a * 0.01, juce::jmin (b * 0.01, (double) s.size() / sr) }); };
    std::function<void (int, int)> split = [&] (int a, int b)
    {
        int best = -1; float score = 0.4f;
        for (int i = a + 8; i < b - 8; ++i)
        {
            float l = 0, r = 0;
            for (int k = juce::jmax (a, i - 40); k < i; ++k) l = juce::jmax (l, e[(size_t) k]);
            for (int k = i + 1; k < juce::jmin (b, i + 40); ++k) r = juce::jmax (r, e[(size_t) k]);
            const float q = e[(size_t) i] / juce::jmax (1.0e-9f, juce::jmin (l, r));
            if (q < score) { score = q; best = i; }
        }
        if (best < 0) add (a, b); else { split (a, best); split (best, b); }
    };
    int st = -1, quiet = 0;
    for (int i = 0; i <= (int) e.size(); ++i)
    {
        const bool on = i < (int) e.size() && e[(size_t) i] > thr;
        if (on) { if (st < 0) st = i; quiet = 0; }
        else if (st >= 0 && (++quiet > 4 || i == (int) e.size())) { split (st, i - quiet + 1); st = -1; }
    }
    return out;
}
} // namespace brush
