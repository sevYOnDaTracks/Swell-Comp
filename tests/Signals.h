// Swell Comp tests — audio sources: files from the machine (resampled to 48 kHz) and synthetic
// instruments for the sources no recording exists for (guitar, keys, brass...).
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <random>

namespace sig
{
constexpr double SR = 48000.0;
using Buf = juce::AudioBuffer<float>;

inline Buf load (const juce::File& f, double maxSeconds = 1.0e9)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr) return {};
    const int n = (int) std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * maxSeconds));
    Buf raw ((int) rd->numChannels, n);
    rd->read (&raw, 0, n, 0, true, rd->numChannels > 1);
    Buf st (2, n);
    for (int c = 0; c < 2; ++c) st.copyFrom (c, 0, raw, std::min (c, (int) rd->numChannels - 1), 0, n);
    if (std::abs (rd->sampleRate - SR) < 1) return st;
    const double ratio = rd->sampleRate / SR;
    const int m = (int) (n / ratio);
    Buf out (2, m);
    for (int c = 0; c < 2; ++c) { juce::LagrangeInterpolator li; li.process (ratio, st.getReadPointer (c), out.getWritePointer (c), m); }
    return out;
}

inline float peakDb (const Buf& b)
{
    float p = 0;
    for (int c = 0; c < b.getNumChannels(); ++c) p = std::max (p, b.getMagnitude (c, 0, b.getNumSamples()));
    return juce::Decibels::gainToDecibels (p, -150.0f);
}
inline float rmsDb (const Buf& b, int start = 0, int len = -1)
{
    if (len < 0) len = b.getNumSamples() - start;
    double s = 0;
    for (int c = 0; c < b.getNumChannels(); ++c) for (int i = start; i < start + len; ++i) s += (double) b.getSample (c, i) * b.getSample (c, i);
    return (float) (10.0 * std::log10 (std::max (s / (len * b.getNumChannels()), 1.0e-15)));
}
inline void gainTo (Buf& b, float targetPeakDb) { b.applyGain (juce::Decibels::decibelsToGain (targetPeakDb - peakDb (b))); }
inline void gainRms (Buf& b, float targetRmsDb) { b.applyGain (juce::Decibels::decibelsToGain (targetRmsDb - rmsDb (b))); }

inline Buf concat (std::initializer_list<const Buf*> parts)
{
    int n = 0; for (auto* p : parts) n += p->getNumSamples();
    Buf out (2, n); int pos = 0;
    for (auto* p : parts) { for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, *p, std::min (c, p->getNumChannels() - 1), 0, p->getNumSamples()); pos += p->getNumSamples(); }
    return out;
}
inline Buf silence (double sec) { Buf b (2, (int) (sec * SR)); b.clear(); return b; }
inline Buf sine (double hz, float db, double sec)
{
    Buf b (2, (int) (sec * SR));
    const float a = juce::Decibels::decibelsToGain (db);
    for (int i = 0; i < b.getNumSamples(); ++i) { const float v = a * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / SR); b.setSample (0, i, v); b.setSample (1, i, v); }
    return b;
}
inline Buf dc (float db, double sec) { Buf b (2, (int) (sec * SR)); const float a = juce::Decibels::decibelsToGain (db); for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), a, b.getNumSamples()); return b; }

inline void mixIn (Buf& dst, const Buf& src, int at, float gain = 1.0f)
{
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < src.getNumSamples() && at + i < dst.getNumSamples(); ++i)
            dst.addSample (c, at + i, gain * src.getSample (std::min (c, src.getNumChannels() - 1), i));
}

// Karplus-Strong string (pluck, guitar, bass)
inline Buf string (double hz, double sec, float bright = 0.5f, float decay = 0.996f, unsigned seed = 1)
{
    Buf b (2, (int) (sec * SR));
    const int len = std::max (2, (int) (SR / hz));
    std::vector<float> line ((size_t) len);
    std::mt19937 rng (seed); std::uniform_real_distribution<float> u (-1, 1);
    for (auto& v : line) v = u (rng);
    float lp = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const size_t k = (size_t) (i % len), k1 = (size_t) ((i + 1) % len);
        const float v = line[k];
        const float avg = 0.5f * (line[k] + line[k1]);
        line[k] = decay * (bright * line[k] + (1 - bright) * avg);
        lp += 0.5f * (v - lp);
        b.setSample (0, i, lp); b.setSample (1, i, lp);
    }
    return b;
}

inline float saw (double phase) { return (float) (2.0 * (phase - std::floor (phase + 0.5))); }

// Pad: detuned saws, chords changing every 2 s with uneven loudness, slow attack
inline Buf pad (double sec)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    const double chords[4][3] { { 220.0, 261.6, 329.6 }, { 196.0, 246.9, 293.7 }, { 174.6, 220.0, 261.6 }, { 164.8, 207.7, 246.9 } };
    const float levels[4] { 1.0f, 0.55f, 1.3f, 0.75f };
    float lp = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / SR; const int ci = (int) (t / 2.0) % 4; const double tc = std::fmod (t, 2.0);
        float v = 0;
        for (double f : chords[ci]) for (double det : { -0.004, 0.0, 0.005 }) v += saw (f * (1 + det) * t);
        const float env = (float) std::min (1.0, tc / 0.25) * levels[ci];
        lp += 0.08f * (v * env - lp);
        b.setSample (0, i, lp * 0.12f); b.setSample (1, i, lp * 0.12f);
    }
    return b;
}

// Bell: FM notes with a sharp ting and a long ring
inline Buf bells (double sec)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    const double notes[] { 880, 1046.5, 784, 1318.5, 987.8, 880 };
    for (int n = 0; n * 0.6 < sec - 0.1; ++n)
    {
        const double f = notes[n % 6]; const int at = (int) (n * 0.6 * SR); const float vel = 0.6f + 0.4f * (float) ((n * 37) % 10) / 10.0f;
        for (int i = 0; at + i < b.getNumSamples() && i < (int) (2.5 * SR); ++i)
        {
            const double t = i / SR;
            const float env = (float) std::exp (-t * 2.2), idx = (float) (3.0 * std::exp (-t * 12));
            const float ting = (float) std::exp (-t * 40) * 0.6f;
            const float v = vel * (env * (float) std::sin (juce::MathConstants<double>::twoPi * f * t + idx * std::sin (juce::MathConstants<double>::twoPi * f * 3.5 * t))
                                   + ting * (float) std::sin (juce::MathConstants<double>::twoPi * f * 4.2 * t));
            b.addSample (0, at + i, v * 0.3f); b.addSample (1, at + i, v * 0.3f);
        }
    }
    return b;
}

// Brass stabs: saw stack with a bright, peaky front
inline Buf brass (double sec, bool stabs)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    const double notes[] { 233.1, 261.6, 311.1, 349.2 };
    const double step = stabs ? 0.5 : 2.0, dur = stabs ? 0.22 : 1.9;
    float lp = 0;
    for (int n = 0; n * step < sec - 0.05; ++n)
    {
        const int at = (int) (n * step * SR); const double f = notes[n % 4];
        for (int i = 0; at + i < b.getNumSamples() && i < (int) (dur * SR); ++i)
        {
            const double t = i / SR;
            float env = stabs ? (float) (std::min (1.0, t / 0.008) * (1.0 + 1.8 * std::exp (-t * 30)) * std::exp (-t * 4))
                              : (float) (std::min (1.0, t / 0.15) * (0.8 + 0.4 * std::sin (t * 2.5)));
            if (t > dur - 0.03) env *= (float) ((dur - t) / 0.03);
            const float v = (saw (f * t) + saw (f * 1.003 * t) + 0.5f * saw (f * 2 * t)) * env;
            lp += (stabs ? 0.35f : 0.15f) * (v - lp);
            b.addSample (0, at + i, lp * 0.2f); b.addSample (1, at + i, lp * 0.2f);
        }
    }
    return b;
}

// Piano / Rhodes-like: decaying harmonic notes and chords with varied velocity
inline Buf keys (double sec, bool rhodes)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    const double roots[] { 261.6, 329.6, 392.0, 220.0, 293.7, 349.2, 196.0, 246.9 };
    for (int n = 0; n * 0.45 < sec - 0.1; ++n)
    {
        const double f = roots[n % 8]; const int at = (int) (n * 0.45 * SR);
        const float vel = 0.35f + 0.65f * (float) ((n * 53) % 11) / 10.0f;
        for (int i = 0; at + i < b.getNumSamples() && i < (int) (2.0 * SR); ++i)
        {
            const double t = i / SR; float v = 0;
            if (rhodes)
                v = (float) (std::sin (juce::MathConstants<double>::twoPi * f * t) * std::exp (-t * 1.5)
                             + 0.5 * vel * std::sin (juce::MathConstants<double>::twoPi * f * 7.1 * t) * std::exp (-t * 9));
            else
                for (int h = 1; h <= 6; ++h) v += (float) (std::sin (juce::MathConstants<double>::twoPi * f * h * t) * std::exp (-t * (1.2 + h * 0.8)) / h);
            v += (float) (std::exp (-t * 300) * 0.4 * std::sin (juce::MathConstants<double>::twoPi * 3000 * t));   // hammer / tine knock
            b.addSample (0, at + i, v * vel * 0.25f); b.addSample (1, at + i, v * vel * 0.25f);
        }
    }
    return b;
}

// Sequence of short notes with uneven velocity (arp / pluck / strum / bass lines)
inline Buf notes (double sec, double step, std::initializer_list<double> freqs, double noteSec, float bright, float decay, float velSpread, unsigned seed)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    std::vector<double> fs (freqs);
    std::mt19937 rng (seed); std::uniform_real_distribution<float> u (1.0f - velSpread, 1.0f);
    for (int n = 0; n * step < sec - 0.05; ++n)
    {
        auto s = string (fs[(size_t) n % fs.size()], noteSec, bright, decay, seed + (unsigned) n);
        mixIn (b, s, (int) (n * step * SR), u (rng));
    }
    return b;
}

inline Buf strum (double sec, unsigned seed)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    const double chord[] { 82.4, 110.0, 146.8, 196.0, 246.9, 329.6 };
    std::mt19937 rng (seed); std::uniform_real_distribution<float> u (0.4f, 1.0f);
    for (int n = 0; n * 0.25 < sec - 0.05; ++n)
    {
        const float vel = u (rng);
        for (int s = 0; s < 6; ++s)
            mixIn (b, string (chord[s], 0.6, 0.6f, 0.995f, seed + (unsigned) (n * 7 + s)), (int) ((n * 0.25 + s * 0.006) * SR), vel * 0.3f);
    }
    return b;
}

inline Buf synthBass (double sec)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    const double fs[] { 55.0, 55.0, 65.4, 49.0 };
    float lp = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / SR; const int n = (int) (t / 0.5); const double tn = std::fmod (t, 0.5);
        const float env = (float) (std::min (1.0, tn / 0.005) * (0.7 + 0.3 * std::exp (-tn * 8))) * (n % 3 == 0 ? 1.0f : 0.7f);
        lp += 0.05f * (saw (fs[n % 4] * t) * env - lp);
        b.setSample (0, i, lp * 0.8f); b.setSample (1, i, lp * 0.8f);
    }
    return b;
}

// Drum pattern from one-shot samples (95 bpm, 16ths)
inline Buf pattern (double sec, const Buf& kick, const Buf& snare, const Buf& hat, const Buf* clap = nullptr)
{
    Buf b (2, (int) (sec * SR)); b.clear();
    const double s16 = 60.0 / 95.0 / 4.0;
    for (int k = 0; k * s16 < sec - 0.4; ++k)
    {
        const int at = (int) (k * s16 * SR), pos = k % 16;
        if (pos == 0 || pos == 6 || pos == 10) mixIn (b, kick, at, pos == 6 ? 0.7f : 1.0f);
        if (pos == 4 || pos == 12) { mixIn (b, snare, at, 0.9f); if (clap != nullptr) mixIn (b, *clap, at, 0.6f); }
        if (k % 2 == 0) mixIn (b, hat, at, (k % 4 == 0) ? 0.5f : 0.3f);
    }
    return b;
}
} // namespace sig
