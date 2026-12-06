#include "CompEngine.h"
#include <algorithm>

namespace swell::comp
{
namespace
{
constexpr float kLn10Over20 = 0.11512925464970229f;
inline float dbToGain (float db) noexcept { return std::exp (db * kLn10Over20); }
inline float gainToDb (float g) noexcept { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// Quadratic knee: the "over" amount seen by the curve, rounded over a window W centred on the threshold.
inline float kneeOver (float over, float w) noexcept
{
    if (w <= 0.01f) return std::max (0.0f, over);
    if (over <= -0.5f * w) return 0.0f;
    if (over >= 0.5f * w) return over;
    const float t = over + 0.5f * w;
    return t * t / (2.0f * w);
}

// Reduction of a compressor whose ratio rises linearly from 1:1 to `ratio` over `span` dB:
// integral of (1 - 1 / R(o)) do, R(o) = 1 + (R - 1) o / span.
inline float risingIntegral (float o, float ratio, float span) noexcept
{
    const float k = (ratio - 1.0f) / span;
    if (k < 1.0e-5f) return 0.0f;
    return o - std::log1p (k * o) / k;
}

// Cheap one-pole coefficient for times that change every sample (program-dependent laws).
inline float fastCoef (float ms, double sr) noexcept { return 1.0f / (1.0f + ms * 0.001f * (float) sr); }
}

ModelSpec specFor (Character c)
{
    ModelSpec s;
    switch (c)
    {
        case Character::FET:    s = { Detector::Peak, 5.0f,  Curve::Hard,        0.0f, ReleaseLaw::FastFirst, Colour::FET };    break;
        case Character::Opto:   s = { Detector::RMS,  12.0f, Curve::Progressive, 8.0f, ReleaseLaw::Program,   Colour::Opto };   break;
        case Character::VCA:    s = { Detector::Peak, 5.0f,  Curve::Hard,        0.0f, ReleaseLaw::Linear,    Colour::VCA };    break;
        case Character::VariMu: s = { Detector::RMS,  25.0f, Curve::Rising,      6.0f, ReleaseLaw::Smooth,    Colour::VariMu }; break;
        case Character::Clean:
        case Character::Custom:
        default:                s = { Detector::Peak, 10.0f, Curve::Soft,        0.0f, ReleaseLaw::Smooth,    Colour::Clean };  break;
    }
    return s;
}

float staticReduction (float overDb, float ratio, float kneeDb, Curve curve) noexcept
{
    ratio = std::max (1.0f, ratio);
    const float o = kneeOver (overDb, kneeDb);
    if (o <= 0.0f) return 0.0f;
    switch (curve)
    {
        case Curve::Progressive:   // ratio builds up over the first 10 dB, then holds
        {
            constexpr float span = 10.0f;
            if (o <= span) return risingIntegral (o, ratio, span);
            return risingIntegral (span, ratio, span) + (1.0f - 1.0f / ratio) * (o - span);
        }
        case Curve::Rising:        // ratio keeps rising with level: nominal ratio 18 dB over, more beyond
            return risingIntegral (o, ratio, 18.0f);
        case Curve::Hard:
        case Curve::Soft:
        default:
            return (1.0f - 1.0f / ratio) * o;
    }
}

//==============================================================================
void Engine::Biquad::setHighPass (double f, double rate)
{
    const double w = juce::MathConstants<double>::twoPi * f / rate, cw = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
    const double a0 = 1.0 + al;
    b0 = (float) ((1.0 + cw) * 0.5 / a0); b1 = (float) (-(1.0 + cw) / a0); b2 = b0;
    a1 = (float) (-2.0 * cw / a0); a2 = (float) ((1.0 - al) / a0);
}

void Engine::Biquad::setLowPass (double f, double rate)
{
    const double w = juce::MathConstants<double>::twoPi * f / rate, cw = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
    const double a0 = 1.0 + al;
    b0 = (float) ((1.0 - cw) * 0.5 / a0); b1 = (float) ((1.0 - cw) / a0); b2 = b0;
    a1 = (float) (-2.0 * cw / a0); a2 = (float) ((1.0 - al) / a0);
}

float Engine::timeCoef (float ms) const noexcept
{
    const double samples = std::max (0.05, (double) ms * 0.001 * sr);
    return (float) (1.0 - std::exp (-1.0 / samples));
}

void Engine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    maxBlock = std::max (1, maxBlockSize);
    channels = juce::jlimit (1, kMaxChannels, numChannels);
    delaySize = latencyFor (kMaxLookaheadMs, sr) + 2;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        delayMain[c].assign ((size_t) delaySize, 0.0f);
        delayKey[c].assign ((size_t) delaySize, 0.0f);
    }
    for (auto* s : { &thrS, &ratioS, &kneeS, &makeupS, &outS, &mixS }) s->coef = timeCoef (20.0f);
    bypassS.coef = timeCoef (8.0f);
    frameLen = std::max (1, (int) std::lround (sr / 128.0));
    hpfHz = lpfHz = -1;
    reset();
}

void Engine::reset()
{
    for (int c = 0; c < kMaxChannels; ++c)
    {
        std::fill (delayMain[c].begin(), delayMain[c].end(), 0.0f);
        std::fill (delayKey[c].begin(), delayKey[c].end(), 0.0f);
    }
    delayWrite = 0;
    rmsState.fill (0); gr.fill (0); memory.fill (0); holdValue.fill (0); holdNext.fill (0); holdLeft.fill (0);
    lastKey.fill (0); sinceCrossing.fill (0); period.fill ((float) (sr * 0.01)); dcX.fill (0); dcY.fill (0);
    hpf.clear(); lpf.clear();
    grAverage = 0; shortLevel = -120.0f; phraseLevel = -120.0f; sinceActive = 10.0f;
    frameCount = 0; fIn = fOut = fGr = 0; fKey = -150.0f;
    first = true;
}

float Engine::colour (float y, Colour c, float d, float grDb) const noexcept
{
    switch (c)
    {
        case Colour::FET:      // asymmetric, grows with the reduction: a nervous, gritty edge
        {
            const float k = d * (0.6f + std::min (grDb, 12.0f) / 12.0f);
            const float g = 1.0f + 1.6f * k;
            return std::tanh ((y + 0.35f * k * y * y) * g) / g;
        }
        case Colour::Opto:     // gentle even harmonics
        {
            const float g = 1.0f + d;
            return std::tanh ((y + 0.2f * d * y * y) * g) / g;
        }
        case Colour::VCA:      // firm odd-order rounding of the peaks
        {
            const float g = 1.0f + 3.0f * d;
            return std::tanh (y * g) / g;
        }
        case Colour::VariMu:   // warm tube-like mix of even and odd
        {
            const float g = 1.0f + 2.0f * d;
            return std::tanh ((y + 0.28f * d * y * y) * g) / g;
        }
        case Colour::Clean:
        default:               // transparent until the signal gets hot
        {
            const float g = 1.0f + 0.8f * d;
            return std::tanh (y * g) / g;
        }
    }
}

//==============================================================================
void Engine::process (float* const* io, int numChannels, const float* const* sc, int numScChannels,
                      int n, const Params& p, float* grOut) noexcept
{
    const int nCh = juce::jlimit (1, kMaxChannels, std::min (numChannels, channels));
    if (n <= 0) return;

    const ModelSpec spec = p.character == Character::Custom ? p.custom : specFor (p.character);

    // side-chain filters
    const float wantHpf = p.scHpfHz > 20.5f ? p.scHpfHz : 0.0f;
    const float wantLpf = p.scLpfHz < 19900.0f ? std::min (p.scLpfHz, (float) (sr * 0.45)) : 0.0f;
    if (wantHpf != hpfHz) { hpfHz = wantHpf; hpf.active = wantHpf > 0; if (hpf.active) hpf.setHighPass (wantHpf, sr); else hpf.clear(); }
    if (wantLpf != lpfHz) { lpfHz = wantLpf; lpf.active = wantLpf > 0; if (lpf.active) lpf.setLowPass (wantLpf, sr); else lpf.clear(); }

    latency = std::min (latencyFor (p.lookaheadMs, sr), delaySize - 1);

    const bool useExt = p.extSidechain && sc != nullptr && numScChannels > 0;
    scActive.store (useExt, std::memory_order_relaxed);

    // Auto Threshold transitions
    if (requestPending.exchange (false)) { autoThr = requestedThr.load(); useRequested = true; sinceActive = 10.0f; }
    if (p.autoThreshold && ! wasAuto)
    {
        handover.store (false);
        if (! useRequested) autoThr = first ? p.thresholdDb : thrS.value;   // starts from the manual threshold
        grAverage = 0.5f * p.autoTargetDb;
        sinceActive = 10.0f;
    }
    if (! p.autoThreshold && wasAuto) handover.store (true);   // keep the applied value until it is copied
    wasAuto = p.autoThreshold;
    useRequested = false;
    const bool holdApplied = p.autoThreshold || handover.load (std::memory_order_relaxed);
    const float thrTarget = holdApplied ? autoThr : p.thresholdDb;
    if (! holdApplied) appliedThreshold.store (p.thresholdDb, std::memory_order_relaxed);

    const float ratioT = juce::jlimit (1.0f, 100.0f, p.ratio);
    const float kneeT = std::max (0.0f, p.kneeDb);
    const float mixT = juce::jlimit (0.0f, 1.0f, p.mix);
    const float bypassT = p.bypass ? 1.0f : 0.0f;
    if (first)
    {
        thrS.reset (thrTarget); ratioS.reset (ratioT); kneeS.reset (kneeT);
        makeupS.reset (p.makeupDb); outS.reset (p.outputDb); mixS.reset (mixT); bypassS.reset (bypassT);
        first = false;
    }

    const float attMs = std::max (0.01f, p.attackMs), relMs = std::max (1.0f, p.releaseMs);
    const float attC = timeCoef (attMs), relC = timeCoef (relMs);
    const float ffC = timeCoef (relMs / 0.679f);             // fast-first: same 63 % recovery point from 10 dB
    const float linRate = 6.32f / (relMs * 0.001f * (float) sr);   // linear: 63 % of 10 dB in `release`
    const float rmsC = timeCoef (std::max (0.5f, spec.rmsMs));
    const bool program = spec.release == ReleaseLaw::Program;
    const bool autoRel = p.autoRelease;
    const float chargeC = timeCoef (600.0f), dischargeC = timeCoef (autoRel ? 1000.0f : 2500.0f);
    const float shortC = timeCoef (50.0f);
    const float drive = juce::jlimit (0.0f, 1.0f, p.drivePct * 0.01f);
    const float link = juce::jlimit (0.0f, 1.0f, p.stereoLink);
    const float holdMin = (float) (sr * 0.001), holdMax = (float) (sr * 0.045), crossingCap = (float) (sr * 0.06);
    const int la = latency;

    float blkIn = 0, blkOut = 0, blkGr = 0, grSum = 0, grCount = 0;
    const float gatePow = std::pow (10.0f, (std::max (-50.0f, phraseLevel - 20.0f)) / 10.0f) * 0.5f;
    float shortPow = std::pow (10.0f, shortLevel / 10.0f) * 0.5f;

    for (int i = 0; i < n; ++i)
    {
        const float thr = thrS.next (thrTarget);
        const float ratio = ratioS.next (ratioT);
        const float knee = std::max (kneeS.next (kneeT), spec.minKneeDb);
        const float makeup = dbToGain (makeupS.next (p.makeupDb));
        const float outG = dbToGain (outS.next (p.outputDb));
        const float mix = mixS.next (mixT);
        const float byp = bypassS.next (bypassT);

        std::array<float, kMaxChannels> lvl {};
        float keyPow = 0;
        for (int c = 0; c < nCh; ++c)
        {
            const float x = io[c][i];
            float k = x;
            if (useExt)
                k = (nCh == 1 && numScChannels > 1) ? 0.5f * (sc[0][i] + sc[1][i]) : sc[std::min (c, numScChannels - 1)][i];
            if (hpf.active) k = hpf.run (c, k);
            if (lpf.active) k = lpf.run (c, k);
            delayMain[c][(size_t) delayWrite] = x;
            delayKey[c][(size_t) delayWrite] = k;
            blkIn = std::max (blkIn, std::abs (x));
            keyPow = std::max (keyPow, k * k);

            float l;
            if (spec.detector == Detector::RMS)
            {
                rmsState[(size_t) c] += (k * k - rmsState[(size_t) c]) * rmsC;
                l = std::sqrt (2.0f * rmsState[(size_t) c]);   // a steady sine reads its peak level
            }
            else l = std::abs (k);
            lvl[(size_t) c] = gainToDb (l);

            // period of the key (positive zero crossings) sizes the cycle hold of Auto Release
            if (lastKey[(size_t) c] <= 0.0f && k > 0.0f)
            {
                if (sinceCrossing[(size_t) c] > 2.0f)
                    period[(size_t) c] += 0.3f * (sinceCrossing[(size_t) c] - period[(size_t) c]);
                sinceCrossing[(size_t) c] = 0.0f;
            }
            else sinceCrossing[(size_t) c] = std::min (sinceCrossing[(size_t) c] + 1.0f, crossingCap);
            lastKey[(size_t) c] = k;
        }
        shortPow += (keyPow - shortPow) * shortC;

        if (nCh == 2 && link > 0.0f)
        {
            const float m = std::max (lvl[0], lvl[1]);
            lvl[0] += link * (m - lvl[0]);
            lvl[1] += link * (m - lvl[1]);
        }

        float grMax = 0.0f;
        for (int c = 0; c < nCh; ++c)
        {
            const size_t ci = (size_t) c;
            float tgt = staticReduction (lvl[ci] - thr, ratio, knee, spec.curve);

            // Hold the target: for the look-ahead window (so the reduction is complete when the delayed peak
            // arrives) and, with Auto Release, for one cycle of the key (no ripple on a held 808).
            if (autoRel || la > 0)
            {
                float holdLen = (float) la;
                if (autoRel) holdLen = std::max (holdLen, juce::jlimit (holdMin, holdMax, period[ci] * 1.1f));
                // windowed maximum: after each window the held value steps to the highest target of that
                // window, so the reduction follows the note envelope instead of dropping into each trough
                if (tgt >= holdValue[ci]) { holdValue[ci] = tgt; holdNext[ci] = tgt; holdLeft[ci] = holdLen; }
                else
                {
                    holdNext[ci] = std::max (holdNext[ci], tgt);
                    holdLeft[ci] -= 1.0f;
                    if (holdLeft[ci] <= 0.0f) { holdValue[ci] = holdNext[ci]; holdNext[ci] = tgt; holdLeft[ci] = holdLen; }
                    tgt = holdValue[ci];
                }
            }

            float g = gr[ci];
            if (program || autoRel)   // memory: charges while compressing, empties slowly afterwards
                memory[ci] += ((g > 1.0f ? 1.0f : 0.0f) - memory[ci]) * (g > 1.0f ? chargeC : dischargeC);

            if (tgt > g)
            {
                if (program && ! autoRel)   // an opto cell reacts faster to a big jump
                    g += (tgt - g) * fastCoef (attMs / (1.0f + (tgt - g) / 6.0f), sr);
                else
                    g += (tgt - g) * attC;
            }
            else if (autoRel)
            {
                // short events (memory low) recover at a quarter of the release, sustained notes at 2.5x
                const float m = memory[ci];
                g += (tgt - g) * fastCoef (relMs * (0.25f + 2.25f * m * m), sr);
            }
            else
            {
                switch (spec.release)
                {
                    case ReleaseLaw::Linear:    g = std::max (tgt, g - linRate); break;
                    case ReleaseLaw::FastFirst:
                    {
                        float gl = dbToGain (-g);
                        gl += (dbToGain (-tgt) - gl) * ffC;
                        g = -gainToDb (gl);
                        break;
                    }
                    case ReleaseLaw::Program:
                    {
                        const float m = memory[ci];
                        g += (tgt - g) * fastCoef (relMs * (0.25f + 3.75f * m * m), sr);
                        break;
                    }
                    case ReleaseLaw::Smooth:
                    default:                    g += (tgt - g) * relC; break;
                }
            }
            g = std::max (0.0f, g);
            gr[ci] = g;
            grMax = std::max (grMax, g);
        }
        if (nCh == 1) grMax = gr[0];
        if (shortPow > gatePow) { grSum += grMax; grCount += 1.0f; }
        blkGr = std::max (blkGr, grMax);
        if (grOut != nullptr) grOut[i] = grMax;

        // look-ahead read: dry and processed paths share the same delay, so they stay aligned
        int r = delayWrite - la;
        if (r < 0) r += delaySize;
        float outPeak = 0, inAligned = 0;
        for (int c = 0; c < nCh; ++c)
        {
            const size_t ci = (size_t) c;
            const float xd = delayMain[c][(size_t) r];
            inAligned = std::max (inAligned, std::abs (xd));
            float wet = xd * dbToGain (-gr[ci]);
            if (drive > 0.0005f)
            {
                wet = colour (wet, spec.colour, drive, gr[ci]);
                const float y = wet - dcX[ci] + 0.9995f * dcY[ci];   // even harmonics leave DC: remove it
                dcX[ci] = wet; dcY[ci] = y; wet = y;
            }
            wet *= makeup;
            float out = (xd + mix * (wet - xd)) * outG;
            if (p.listen) out = delayKey[c][(size_t) r];
            out += byp * (xd - out);
            io[c][i] = out;
            outPeak = std::max (outPeak, std::abs (out));
        }
        blkOut = std::max (blkOut, outPeak);

        if (++delayWrite >= delaySize) delayWrite = 0;

        // history frame
        if (history != nullptr)
        {
            fIn = std::max (fIn, inAligned);
            fKey = std::max (fKey, std::max (lvl[0], nCh == 2 ? lvl[1] : -150.0f));
            fOut = std::max (fOut, outPeak);
            fGr = std::max (fGr, grMax);
            if (++frameCount >= frameLen)
            {
                history->push ({ gainToDb (fIn), fKey, gainToDb (fOut), fGr });
                frameCount = 0; fIn = 0; fKey = -150.0f; fOut = 0; fGr = 0;
            }
        }
    }

    // Auto Threshold: move slowly towards the target reduction during active passages only
    const float sl = 10.0f * std::log10 (std::max (2.0f * shortPow, 1.0e-12f));
    shortLevel = sl;
    const float dt = (float) n / (float) sr;
    phraseLevel = std::max (sl, phraseLevel - 6.0f * dt);
    if (p.autoThreshold)
    {
        // the reduction is measured only on samples where the key is within 20 dB of the phrase level;
        // the gaps between hits of a sparse part (drums, stabs) still count as playing: the threshold keeps
        // moving for 0.5 s after the last gated sample, so it is suspended only in real silence
        if (grCount > 0.0f) sinceActive = 0.0f; else sinceActive += dt;
        const bool active = sinceActive < 0.5f;
        if (grCount > 0.1f * (float) n)
        {
            // running median of the measured reduction: what the meter typically shows, not pulled up by
            // a few big peaks nor down by short gaps
            const float meanGr = grSum / grCount;
            grAverage += (meanGr > grAverage ? 1.0f : -1.0f) * 6.0f * dt;
            grAverage = std::max (0.0f, grAverage);
        }
        if (active)
        {
            const float step = juce::jlimit (-2.5f, 2.5f, 0.9f * (p.autoTargetDb - grAverage)) * dt;   // ≤ 2.5 dB/s
            autoThr = juce::jlimit (-60.0f, 0.0f, autoThr - step);
        }

        appliedThreshold.store (autoThr, std::memory_order_relaxed);
    }
    else if (handover.load (std::memory_order_relaxed))
        appliedThreshold.store (autoThr, std::memory_order_relaxed);

    meterIn.store (gainToDb (blkIn), std::memory_order_relaxed);
    meterOut.store (gainToDb (blkOut), std::memory_order_relaxed);
    meterGr.store (blkGr, std::memory_order_relaxed);
}
} // namespace swell::comp
