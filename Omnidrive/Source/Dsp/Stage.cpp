#include "Stage.h"

namespace od
{
static inline float sgn (float x) { return x < 0 ? -1.0f : 1.0f; }
static inline float triFold (float x) { const float t = x * 0.25f + 0.25f; return 1.0f - 4.0f * std::abs (t - std::floor (t) - 0.5f); }
static inline float asymSat (float x, float a) { return x >= 0 ? tsat (x) : tsat (x * (1.0f + a)) / (1.0f + a); }
static inline float play (float& p, float x, float r) { p = clampf (p, x - r, x + r); return p; }

void Stage::prepare (int delaySamples)
{
    int size = 1; while (size < delaySamples) size <<= 1;
    mask = size - 1;
    for (auto& d : dl) d.assign ((size_t) size, 0.0f);
    reset();
}

void Stage::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        st[ch] = Ch();
        st[ch].rng.s = ch ? 0x9E3779B9u : 0x1234567u;
        std::fill (dl[ch].begin(), dl[ch].end(), 0.0f);
    }
    first = true;
}

void Stage::setRate (float f)
{
    fs = f;
    dcR = 1.0f - 2.0f * kPi * 6.0f / fs;
    tiltK = onePoleK (900.0f, fs);
    configure();
}

// Filters that belong to the type (amp cabinets, pedal tone circuits...)
void Stage::configure()
{
    auto cab = [this] (float hp, float peakHz, float peakDb, float lp)
    {
        c[0].pass (hp, 0.9f, fs); c[1].bell (peakHz, 1.0f, peakDb, fs); c[2].pass (lp, 0.8f, fs); c[3].pass (lp * 1.15f, 0.7f, fs);
    };
    switch (type)
    {
        case WarmTape: case OldTape: c[0].bell (85.0f, 0.9f, 4.0f, fs); break;
        case Cassette:   c[0].pass (75.0f, 0.7f, fs); break;
        case AmpTweed:   cab (80, 2400, 4, 5200);  c[4].bell (500, 0.6f, 2, fs); break;
        case AmpBritish: cab (95, 2800, 5, 5000);  c[4].bell (750, 0.7f, 5, fs); break;
        case AmpModern:  cab (85, 3200, 5, 5400);  c[4].bell (600, 0.6f, -8, fs); break;
        case AmpLead:    cab (110, 2500, 5, 4700); c[4].bell (1000, 0.7f, 7, fs); break;
        case AmpBass:    cab (40, 1400, 4, 3400);  c[4].bell (800, 0.7f, 4, fs); break;
        case Chainsaw:   c[0].bell (110, 1.0f, 8, fs); c[1].bell (1000, 0.9f, 12, fs); c[2].pass (7000, 0.7f, fs); break;
        case Codec:      c[0].pass (320, 0.8f, fs); c[1].pass (3300, 0.8f, fs); break;
        case TornSpeaker:c[0].pass (90, 0.8f, fs); c[1].bell (900, 1.5f, 7, fs); c[2].pass (5500, 0.8f, fs); break;
        case SubOctave:  c[0].pass (140, 0.7f, fs); c[1].pass (220, 0.7f, fs); break;
        default: break;
    }
}

float Stage::readDelay (const std::vector<float>& d, int w, float delay) const
{
    const float p = (float) (w & mask) - delay;
    const float fl = std::floor (p);
    const int i = (int) fl;
    const float a = d[(size_t) (i & mask)], b = d[(size_t) ((i + 1) & mask)];
    return a + (b - a) * (p - fl);
}

void Stage::begin (const StageSettings& s, int n)
{
    blockLen = n;
    float mixTarget = s.on ? s.mix : 0.0f;
    if (s.type != type)
    {
        // Fade this stage out, swap the type while it is silent, fade back in.
        if (first || mix.cur < 0.002f)
        {
            type = s.type;
            const float keep = first ? -1.0f : 0.0f;
            reset();
            if (keep >= 0) { first = false; mix.snap (0); }
            configure();
        }
        else mixTarget = 0.0f;
    }
    const bool gd = typeInfo (type).gainDriven;
    const float comp = s.autoGain ? AutoGain::get().db (type, s.drive) : 0.0f;
    const float lev = dbToLin (s.levelDb + comp);
    float g[2];
    for (int ch = 0; ch < 2; ++ch)
    {
        const float d = clampf (s.drive + s.drivePanDb[ch], 0.0f, kMaxDriveDb + 12.0f);
        amt[ch] = clampf (d / kMaxDriveDb, 0.0f, 1.0f);
        g[ch] = gd ? dbToLin (d) : 1.0f;
    }
    chrTarget = s.chr;
    if (first)
    {
        for (int ch = 0; ch < 2; ++ch) gain[ch].snap (g[ch]);
        bias.snap (s.bias); mix.snap (mixTarget); level.snap (lev); tone.snap (s.tone);
        chr = chrTarget; first = false;
    }
    chr += (chrTarget - chr) * 0.25f;
    for (int ch = 0; ch < 2; ++ch) { gain[ch].begin (g[ch], n); st[ch].pos = 0; }
    // Switching on, off or to another type takes a few milliseconds
    const float step = 0.08f;
    mix.begin (clampf (mixTarget, mix.cur - step, mix.cur + step), n);
    bias.begin (s.bias, n); level.begin (lev, n); tone.begin (s.tone, n);
    live = mix.cur > 1.0e-5f || mixTarget > 0.0f;
    ssGain = live ? lerp (1.0f, (s.measuring ? 1.0f : AutoGain::get().steepest (type)) * (gd ? dbToLin (s.drive) : 1.0f) * lev, mixTarget) : 1.0f;
}

void Stage::end()
{
    for (auto& g : gain) g.end (blockLen);
    bias.end (blockLen); mix.end (blockLen); level.end (blockLen); tone.end (blockLen);
}

template <typename F>
void Stage::run (float* x, Ch& s, int ch, int n, F&& f)
{
    const float tn = tone.at (0);
    const float gl = dbToLin (-9.0f * tn), gh = dbToLin (9.0f * tn);
    for (int i = 0; i < n; ++i)
    {
        const int p = s.pos + i;
        const float dry = x[i];
        float y = f (dry * gain[ch].at (p) + bias.at (p), dry);
        // DC blocker
        const float dc = y - s.dcx + dcR * s.dcy;
        s.dcx = y; s.dcy = dc;
        // tilt
        s.tilt += tiltK * (dc - s.tilt);
        y = (s.tilt * gl + (dc - s.tilt) * gh) * level.at (p);
        x[i] = dry + (y - dry) * mix.at (p);
    }
    if (! std::isfinite (s.dcy) || ! std::isfinite (x[n - 1]))
    {
        const auto rng = s.rng; s = Ch(); s.rng = rng;
        std::fill (dl[ch].begin(), dl[ch].end(), 0.0f);
        for (int i = 0; i < n; ++i) if (! std::isfinite (x[i])) x[i] = 0.0f;
    }
    s.pos += n;
}

void Stage::process (float* x, int ch, int n)
{
    if (! live) return;
    Ch& s = st[ch];
    const float k = chr, a = amt[ch];
    auto& d = dl[ch];
    auto K = [this] (float hz) { return onePoleK (hz, fs); };
    float* z = s.z;

    switch (type)
    {
        // ------------------------------------------------------------------ tubes
        case CleanTube:
        {
            const float b = 0.1f + k * 0.6f, tb = tsat (b), norm = 1.0f / (0.7f * (1.0f - tb * tb));
            run (x, s, ch, n, [=] (float v, float) { return (tsat (0.7f * v + b) - tb) * norm; });
            break;
        }
        case WarmTube:
        {
            const float ke = K (9.0f);
            run (x, s, ch, n, [=] (float v, float)
            {
                z[0] += ke * (std::min (std::abs (v), 3.0f) - z[0]);
                const float b = 0.15f + 0.7f * k + 0.25f * z[0];
                return (tsat (v + b) - tsat (b)) * (1.0f + b * 0.5f);
            });
            break;
        }
        case Pentode:
            run (x, s, ch, n, [=] (float v, float)
            {
                const float v2 = v * v, y1 = v / std::sqrt (1.0f + v2), y2 = v / std::sqrt (std::sqrt (1.0f + v2 * v2));
                return lerp (y1, y2, k) + 0.1f * y1 * y1;
            });
            break;
        case BrokenTube:
        {
            const float ke = K (14.0f), kg = K (180.0f), rate = 40.0f / fs;
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                z[0] += ke * (std::min (std::abs (v), 2.0f) - z[0]);
                z[1] -= rate;
                if (z[1] <= 0) { z[1] = 0.2f + s.rng.uni() * 2.0f; z[2] = s.rng.uni() < k * 0.65f ? 0.15f + 0.4f * s.rng.uni() : 1.0f; }
                z[3] += kg * (z[2] - z[3]);
                const float dead = 0.05f + 0.35f * k * z[0];
                float y = sgn (v) * std::max (0.0f, std::abs (v) - dead);
                y = tsat (1.4f * y + 0.2f * z[0]);
                return std::max (y, -0.55f) * z[3];
            });
            break;
        }
        // ------------------------------------------------------------------ tape
        case CleanTape:
        {
            const float kl = K (19000.0f - 11000.0f * k);
            run (x, s, ch, n, [=] (float v, float)
            {
                const float h = 0.75f * v + 0.25f * play (z[0], v, 0.05f);
                z[1] += kl * (tsat (0.8f * h) * 1.25f - z[1]);
                return z[1];
            });
            break;
        }
        case WarmTape: case OldTape:
        {
            const bool old = type == OldTape;
            const float ke = K (2600.0f), kl = K (old ? 8500.0f : 15000.0f);
            const float w1 = 2.0f * kPi * 0.55f / fs, w2 = 2.0f * kPi * 6.7f / fs, ms = fs * 0.001f;
            const float bump = old ? 0.5f : k;
            run (x, s, ch, n, [=, &s, &d] (float v, float)
            {
                z[0] += ke * (v - z[0]);
                const float e = v + 0.7f * (v - z[0]);                       // record emphasis
                const float h = 0.5f * e + 0.3f * play (z[1], e, 0.12f) + 0.2f * play (z[2], e, 0.35f);
                float y = tsat (h);
                z[3] += ke * (y - z[3]);
                y = z[3] + (y - z[3]) * 0.6f;                                // playback de-emphasis
                z[4] += kl * (y - z[4]); y = z[4];
                y = lerp (y, s.f[0].eq (y, c[0]), bump);
                if (old)
                {
                    d[(size_t) (s.w & mask)] = y;
                    z[5] += w1; if (z[5] > 2.0f * kPi) z[5] -= 2.0f * kPi;
                    z[6] += w2; if (z[6] > 2.0f * kPi) z[6] -= 2.0f * kPi;
                    y = readDelay (d, s.w, ms * (0.2f + k * (2.2f * (1.0f + std::sin (z[5])) + 0.12f * (1.0f + std::sin (z[6])))) + 1.0f);
                    ++s.w;
                }
                return y;
            });
            break;
        }
        case Cassette:
        {
            const float kl = K (9500.0f - 6500.0f * k), ke = K (20.0f);
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                z[0] += ke * (std::min (std::abs (v), 2.0f) - z[0]);
                float y = tsat (v / (1.0f + 0.5f * z[0]) * 1.3f + 0.1f);
                y += s.rng.bi() * 0.06f * k * std::min (z[0], 1.0f);
                z[1] += kl * (y - z[1]); z[2] += kl * (z[1] - z[2]);
                return s.f[0].hp (z[2], c[0]);
            });
            break;
        }
        // ------------------------------------------------------------------ transformers
        case SubtleIron: case WarmIron: case HeavyIron:
        {
            const int m = type - SubtleIron;
            const float f = (m == 0 ? 70.0f : m == 1 ? 180.0f : 420.0f) * (0.6f + 0.9f * k), G = 1.2f + 0.9f * (float) m + k, as = 0.2f + 0.25f * (float) m;
            const float kl = K (f), hs = 0.15f + 0.25f * (float) m;
            run (x, s, ch, n, [=] (float v, float)
            {
                z[0] += kl * (v - z[0]);
                const float lo = asymSat (z[0] * G, as) / G;
                const float hi = v - z[0], y = lo * 1.1f + hi / std::sqrt (1.0f + hs * hi * hi);
                return y / std::sqrt (1.0f + 0.12f * y * y);
            });
            break;
        }
        // ------------------------------------------------------------------ consoles
        case Console:
        {
            const float g = 0.6f + 0.9f * k;
            run (x, s, ch, n, [=] (float v, float) { return std::sin (clampf (v * g, -1.5707963f, 1.5707963f)) / g; });
            break;
        }
        case Transistor:
        {
            const float g = 1.0f + 2.5f * k;
            run (x, s, ch, n, [=] (float v, float)
            {
                return v >= 0 ? 1.0f - std::exp (-std::min (v, 20.0f)) : -(1.0f - std::exp (std::max (v * g, -20.0f))) / g;
            });
            break;
        }
        case Broadcast:
        {
            const float kh = K (35.0f), g = 1.2f + 3.0f * k;
            run (x, s, ch, n, [=] (float v, float)
            {
                float y = asymSat (v * g, 0.6f);
                z[0] += kh * (y - z[0]); y -= z[0];
                return asymSat (-y * 1.5f, 0.3f) * -0.8f;
            });
            break;
        }
        case ClassB:
        {
            const float dz = 0.01f + 0.4f * k;
            run (x, s, ch, n, [=] (float v, float) { return tsat (v - dz * tsat (v / dz)); });
            break;
        }
        // ------------------------------------------------------------------ amps
        case AmpTweed: case AmpBritish: case AmpModern: case AmpLead:
        {
            const int m = type - AmpTweed;
            static const float hpHz[] = { 45, 110, 95, 230 }, g1[] = { 0.9f, 1.8f, 3.5f, 4.5f }, g2[] = { 1.5f, 2.5f, 5.0f, 5.0f }, as[] = { 0.5f, 0.35f, 0.2f, 0.4f };
            const float kh = K (hpHz[m]), ki = K (60.0f), ka = K (9000.0f), G1 = g1[m], G2 = g2[m], A = as[m];
            const bool hi = m >= 2;
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                z[0] += kh * (v - z[0]);
                float y = asymSat ((v - z[0]) * G1, A);
                z[1] += ki * (y - z[1]); y -= z[1];
                y = s.f[4].eq (y, c[4]);
                z[2] += ka * (y - z[2]); y = z[2];
                y = asymSat (-y * G2, A * 0.5f);
                if (hi) { z[3] += ki * (y - z[3]); y = tsat ((y - z[3]) * 1.8f); }
                const float cb = s.f[3].lp (s.f[2].lp (s.f[1].eq (s.f[0].hp (y, c[0]), c[1]), c[2]), c[3]);
                return lerp (y * 0.7f, cb, k);
            });
            break;
        }
        case AmpBass:
        {
            const float kl = K (180.0f), ka = K (6000.0f);
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                z[0] += kl * (v - z[0]);
                const float lo = z[0] / std::sqrt (1.0f + 0.5f * z[0] * z[0]);
                float y = s.f[4].eq (asymSat ((v - z[0]) * 2.0f, 0.5f), c[4]);
                z[1] += ka * (tsat (y * 1.5f) - z[1]);
                y = lo + 0.6f * z[1];
                const float cb = s.f[3].lp (s.f[2].lp (s.f[1].eq (s.f[0].hp (y, c[0]), c[1]), c[2]), c[3]);
                return lerp (y, cb, k);
            });
            break;
        }
        // ------------------------------------------------------------------ pedals
        case GreenDrive:
        {
            const float kh = K (650.0f), kt = K (900.0f * std::pow (9.0f, k));
            run (x, s, ch, n, [=] (float v, float u)
            {
                z[0] += kh * (v - z[0]);
                const float y = u * 0.8f + tsat ((v - z[0]) * 1.4f) * 0.7f;
                z[1] += kt * (y - z[1]);
                return z[1];
            });
            break;
        }
        case Rodent:
        {
            const float kp = K (9000.0f), kh = K (120.0f), kt = K (450.0f * std::pow (25.0f, k));
            run (x, s, ch, n, [=] (float v, float)
            {
                z[0] += kp * (v - z[0]); z[1] += kh * (z[0] - z[1]);
                const float y = clampf ((z[0] - z[1]) * 2.2f, -0.75f, 0.75f);
                z[2] += kt * (y - z[2]);
                return z[2];
            });
            break;
        }
        case WallFuzz:
        {
            const float kp = K (6500.0f), kh = K (70.0f), k1 = K (380.0f), k2 = K (1300.0f);
            run (x, s, ch, n, [=] (float v, float)
            {
                z[0] += kp * (v - z[0]); z[1] += kh * (z[0] - z[1]);
                float y = tsat ((z[0] - z[1]) * 2.0f);
                z[2] += kp * (y * 4.0f - z[2]);
                y = tsat (z[2]);
                z[3] += k1 * (y - z[3]); z[4] += k2 * (y - z[4]);
                return z[3] * 1.6f * (1.0f - k) + (y - z[4]) * 1.3f * k + y * 0.15f;
            });
            break;
        }
        case GermFuzz:
        {
            const float ke = K (12.0f), kl = K (7500.0f);
            run (x, s, ch, n, [=] (float v, float)
            {
                z[0] += ke * (std::min (std::abs (v), 4.0f) - z[0]);
                const float t = v * 1.8f - 0.1f - k * z[0] * 0.9f;
                const float y = t >= 0 ? clampf (t, 0.0f, 0.9f) : 0.7f * tsat (t * 1.1f);
                z[1] += kl * (y - z[1]);
                return z[1];
            });
            break;
        }
        case OctaveFuzz:
        {
            const float kh = K (60.0f), kb = K (200.0f);
            run (x, s, ch, n, [=] (float v, float)
            {
                z[0] += kh * (v - z[0]);
                const float y = tsat ((v - z[0]) * 1.5f), r = std::abs (y);
                z[1] += kb * (r - z[1]);
                return tsat (3.0f * lerp (y, (r - z[1]) * 1.7f, k)) * 0.8f;
            });
            break;
        }
        case GatedFuzz:
        {
            const float ka = K (400.0f), kr = K (9.0f), kg = K (90.0f), th = dbToLin (-58.0f + 40.0f * k);
            run (x, s, ch, n, [=] (float v, float u)
            {
                const float e = std::abs (u);
                z[0] += (e > z[0] ? ka : kr) * (e - z[0]);
                if (z[0] > th) z[1] = 1; else if (z[0] < th * 0.55f) z[1] = 0;
                z[2] += kg * (z[1] - z[2]);
                return asymSat (v * 7.0f, 0.5f) * 0.8f * z[2] * z[2];
            });
            break;
        }
        case Chainsaw:
        {
            const float kh = K (90.0f);
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                z[0] += kh * (v - z[0]);
                float y = clampf (tsat ((v - z[0]) * 3.0f) * 4.0f, -0.8f, 0.8f);
                const float saw = s.f[2].lp (s.f[1].eq (s.f[0].eq (y, c[0]), c[1]), c[2]) * 0.45f;
                return lerp (y, tsat (saw * 1.3f), k);
            });
            break;
        }
        // ------------------------------------------------------------------ clippers
        case SoftClip:
            run (x, s, ch, n, [=] (float v, float) { const float y = tsat (v); return lerp (y, tsat (v + y * y * y), k); });
            break;
        case SmoothClip:
            run (x, s, ch, n, [=] (float v, float)
            {
                const float t = clampf (v, -1.5f, 1.5f), y = t - 0.1481481f * t * t * t;
                return y + 0.4f * k * y * y;
            });
            break;
        case ArcClip:
            run (x, s, ch, n, [=] (float v, float) { const float y = 0.6366198f * std::atan (1.5707963f * v); return y + 0.4f * k * y * y; });
            break;
        case HardClip:
        {
            const float top = 1.0f - 0.8f * k;
            run (x, s, ch, n, [=] (float v, float) { return clampf (v, -1.0f * top, 1.0f * top); });
            break;
        }
        case KneeClip:
        {
            const float p = 1.2f * std::pow (20.0f, k), ip = 1.0f / p;
            run (x, s, ch, n, [=] (float v, float)
            {
                const float av = std::abs (v) + 1.0e-9f;
                return av < 1.0f ? v / std::pow (1.0f + std::pow (av, p), ip) : sgn (v) / std::pow (1.0f + std::pow (1.0f / av, p), ip);
            });
            break;
        }
        case DiodeClip:
        {
            const float gp = 4.0f, gn = 4.0f / (1.0f + 5.0f * k), np = 1.0f / gp, nn = 1.0f / gn;
            run (x, s, ch, n, [=] (float v, float) { return 0.8f * (v >= 0 ? std::log1p (v * gp) * np : -std::log1p (-v * gn) * nn * 0.8f); });
            break;
        }
        // ------------------------------------------------------------------ wavefolders
        case SineFold:
        {
            const float f = 1.0f + 2.0f * k;
            run (x, s, ch, n, [=] (float v, float) { return std::sin (v * f) * 0.8f; });
            break;
        }
        case LinearFold:
            run (x, s, ch, n, [=] (float v, float) { return lerp (triFold (v), std::sin (v * 1.5707963f), k) * 0.8f; });
            break;
        case WestFold:
        {
            const float off = k * 0.8f;
            run (x, s, ch, n, [=] (float v0, float)
            {
                const float v = v0 * 1.5f + off, av = std::abs (v), sg = sgn (v);
                auto cell = [=] (float g, float th) { return av > th ? g * (v - sg * th) : 0.0f; };
                // alternating slopes: the wave turns round at every threshold
                const float y = 0.8333f * v - 1.6667f * cell (1.0f, 0.6f) + 1.6667f * cell (1.0f, 1.4f) - 1.6667f * cell (1.0f, 2.3f)
                              + 1.6667f * cell (1.0f, 3.3f) - 0.8333f * cell (1.0f, 4.4f);
                return tsat (y * 1.3f);
            });
            break;
        }
        case TripleFold:
        {
            const float g = 1.1f + 1.4f * k;
            run (x, s, ch, n, [=] (float v, float) { return 0.8f * std::sin (g * std::sin (g * std::sin (v))); });
            break;
        }
        case Wrap:
        {
            const float kl = K (20000.0f * std::pow (0.08f, k));
            run (x, s, ch, n, [=] (float v, float)
            {
                const float t = (v + 1.0f) * 0.5f, y = (t - std::floor (t)) * 2.0f - 1.0f;
                z[0] += kl * (y - z[0]);
                return z[0] * 0.8f;
            });
            break;
        }
        // ------------------------------------------------------------------ rectifiers
        case HalfRect:
            run (x, s, ch, n, [=] (float v, float) { const float y = tsat (v); return y >= 0 ? y : y * (1.0f - k); });
            break;
        case FullRect:
            run (x, s, ch, n, [=] (float v, float) { const float y = tsat (v); return lerp (y, std::abs (y), k) * (1.0f + 0.5f * k); });
            break;
        case CrunchRect:
        {
            const float kh = K (25.0f);
            run (x, s, ch, n, [=] (float v, float)
            {
                const float r = std::min (std::abs (v), 8.0f);
                z[0] += kh * (r - z[0]);
                return tsat (v + 2.0f * k * (r - z[0]));
            });
            break;
        }
        // ------------------------------------------------------------------ harmonics
        case EvenHarm:
            run (x, s, ch, n, [=] (float v, float) { const float t = tsat (v); return t * (1.0f - 0.3f * k) + k * 1.4f * t * std::abs (t) * std::abs (t) * 0.2f + k * 1.3f * t * t; });
            break;
        case OddHarm:
            run (x, s, ch, n, [=] (float v, float) { const float t = tsat (v); return t * (1.0f - 0.3f * k) - k * 0.9f * (4.0f * t * t * t - 3.0f * t) * std::abs (t); });
            break;
        case HarmMorph:
        {
            const float nn = 2.0f + 6.0f * k;
            run (x, s, ch, n, [=] (float v, float)
            {
                const float t = clampf (tsat (v), -0.9999f, 0.9999f);
                return 0.5f * t + 0.8f * std::abs (t) * std::cos (nn * std::acos (t));
            });
            break;
        }
        case Exciter:
        {
            const float kh = K (900.0f * std::pow (9.0f, k)), g = dbToLin (a * 36.0f), m = 0.15f + 0.85f * a;
            run (x, s, ch, n, [=] (float v, float u)
            {
                z[0] += kh * (v - z[0]); const float h1 = v - z[0];
                z[1] += kh * (h1 - z[1]); const float h2 = h1 - z[1];
                const float e = asymSat (h2 * g, 0.7f);
                z[2] += kh * (e - z[2]);
                return u + m * 0.35f * (e - z[2]);
            });
            break;
        }
        // ------------------------------------------------------------------ digital
        case BitCrush:
        {
            const float q = std::exp2 (15.0f - 14.0f * a), iq = 1.0f / q;
            run (x, s, ch, n, [=, &s] (float v, float) { return std::floor (v * q + 0.5f + k * s.rng.bi() * std::min (1.0f, std::abs (v) * q * 2.0f)) * iq; });
            break;
        }
        case Downsample: case Destroy:
        {
            const bool des = type == Destroy;
            const float inc = (des ? 30000.0f * std::exp2 (-6.0f * a) : 40000.0f * std::exp2 (-7.5f * a)) / fs;
            const float q = des ? std::exp2 (11.0f - 8.0f * a - 2.0f * k) : 1.0f, iq = 1.0f / q, g = des ? 1.0f + 10.0f * a : 1.0f, j = des ? 0.0f : k;
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                z[0] += inc * (1.0f + j * 0.9f * z[2]);
                if (z[0] >= 1.0f)
                {
                    z[0] -= std::floor (z[0]);
                    z[1] = des ? std::floor (clampf (v * g, -0.9f, 0.9f) * q + 0.5f) * iq : v;
                    z[2] = s.rng.bi();
                }
                return z[1];
            });
            break;
        }
        case BitMangle:
        {
            const int m = ((int) (a * 255.0f)) & 255, r = (int) (k * 7.0f);
            const int rot = ((m << r) | (m >> (8 - r))) & 255;
            run (x, s, ch, n, [=] (float v, float)
            {
                const float t = clampf (v, -1.0f, 1.0f);
                const int i = (int) (std::abs (t) * 255.0f);
                return sgn (t) * (float) (i ^ (i > 1 ? rot : 0)) * (1.0f / 255.0f) * std::min (1.0f, (float) i * 0.1f);
            });
            break;
        }
        case Codec:
        {
            const float inc = (9000.0f - 5000.0f * a) / fs, lv = std::exp2 (7.0f - 4.5f * a);
            const float drop = k * a * 0.25f, ks = K (300.0f);
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                const float b = s.f[0].hp (v, c[0]);
                z[0] += inc;
                if (z[0] >= 1.0f)
                {
                    z[0] -= 1.0f;
                    const float t = clampf (b * 1.5f, -1.0f, 1.0f);
                    const float mu = std::log1p (255.0f * std::abs (t)) * 0.1803457f;      // mu-law
                    const float qz = std::floor (mu * lv + 0.5f) / lv;
                    z[1] = sgn (t) * (std::exp (qz * 5.5451774f) - 1.0f) / 255.0f;
                    z[3] -= 1.0f;
                    if (z[3] <= 0) { z[3] = 200.0f + 900.0f * s.rng.uni(); z[2] = s.rng.uni() < drop ? 0.0f : 1.0f; }
                }
                z[4] += ks * (z[2] - z[4]);
                return s.f[1].lp (z[1] * z[4], c[1]) * 1.2f;
            });
            break;
        }
        case Glitch:
        {
            const float len = fs * 0.008f * std::pow (9.0f, k), ks = K (700.0f);
            run (x, s, ch, n, [=, &s, &d] (float v, float)
            {
                d[(size_t) (s.w & mask)] = v;
                z[0] -= 1.0f;
                if (z[0] <= 0)
                {
                    z[0] = len * (1.0f + std::floor (s.rng.uni() * 6.0f));           // how long this event lasts
                    z[1] = s.rng.uni() < a * 0.9f ? 1.0f : 0.0f;                        // repeat or pass
                    z[2] = len * (s.rng.uni() < 0.4f ? 0.25f : 1.0f);                  // loop length
                    z[0] = std::min (z[0], (float) mask - z[2] - 8.0f);
                    z[3] = 0;
                }
                float y = v;
                if (z[1] > 0.5f)
                {
                    z[3] += 1.0f;
                    const float ph = std::fmod (z[3], z[2]), edge = std::min (1.0f, std::min (ph, z[2] - ph) / (fs * 0.0006f));
                    y = readDelay (d, s.w, std::min (z[3] - ph + 1.0f + z[2], (float) mask - 4.0f)) * edge;
                }
                ++s.w;
                z[4] += ks * (z[1] - z[4]);
                return tsat (y * (1.0f + a));
            });
            break;
        }
        // ------------------------------------------------------------------ weird
        case Smudge:
        {
            const float len = fs * (0.012f + 0.045f * k), spread = fs * 0.028f * a, slow = 0.75f * a;
            run (x, s, ch, n, [=, &s, &d] (float v, float u)
            {
                d[(size_t) (s.w & mask)] = v;
                float y = 0;
                for (int h = 0; h < 2; ++h)
                {
                    float& ph = z[h * 3]; float& off = z[h * 3 + 1]; float& rate = z[h * 3 + 2];
                    if (ph == 0 && h == 1 && s.w == 0) ph = len * 0.5f;
                    if (ph >= len || ph == 0) { if (ph >= len) ph = 0; off = 1.0f + spread * s.rng.uni(); rate = slow * s.rng.uni(); }
                    const float w = std::sin (kPi * ph / len);
                    y += w * w * readDelay (d, s.w, std::min (off + ph * rate, (float) mask - 4.0f));
                    ph += 1.0f;
                }
                ++s.w;
                return tsat (lerp (u, y, std::min (1.0f, a * 4.0f)) * (1.0f + 1.5f * a));
            });
            break;
        }
        case Breakdown:
        {
            const float len = fs * 0.045f, rate = 1.0f - std::exp2 (-(0.5f + k)), g = 1.0f + 14.0f * a * a, m = std::min (1.0f, a * 2.5f), kl = K (6000.0f);
            run (x, s, ch, n, [=, &s, &d] (float v, float u)
            {
                d[(size_t) (s.w & mask)] = v;
                z[0] += rate; if (z[0] >= len) z[0] -= len;
                float p2 = z[0] + len * 0.5f; if (p2 >= len) p2 -= len;
                const float w = std::sin (kPi * z[0] / len), w2 = w * w;
                float y = readDelay (d, s.w, 1.0f + z[0]) * w2 + readDelay (d, s.w, 1.0f + p2) * (1.0f - w2);
                ++s.w;
                y = asymSat (y * g * 2.0f, 0.5f);
                z[1] += kl * (y - z[1]);
                return lerp (u, z[1], m) + 0.15f * asymSat (u * g, 0.3f) * a;
            });
            break;
        }
        case RingBurn:
        {
            const float inc = 2.0f * kPi * 25.0f * std::pow (180.0f, k) / fs, g = 1.0f + 5.0f * a;
            run (x, s, ch, n, [=] (float v, float)
            {
                z[0] += inc; if (z[0] > 2.0f * kPi) z[0] -= 2.0f * kPi;
                return tsat (v * lerp (1.0f, std::sin (z[0]) * 1.4f, std::min (1.0f, a * 1.5f)) * g) / (1.0f + 2.0f * a);
            });
            break;
        }
        case PhaseWarp:
        {
            const float range = fs * (0.0002f + 0.002f * k) * a, kl = K (2500.0f);
            run (x, s, ch, n, [=, &s, &d] (float v, float)
            {
                d[(size_t) (s.w & mask)] = v;
                z[0] += kl * (tsat (v * 4.0f) - z[0]);
                const float y = readDelay (d, s.w, 1.0f + range * (1.0f + z[0]));
                ++s.w;
                return y;
            });
            break;
        }
        case SlewRate:
        {
            const float up = 2.0f * kPi * 12000.0f * std::exp2 (-9.0f * a) / fs, dn = up * std::exp2 (3.0f * k);
            run (x, s, ch, n, [=] (float v, float) { z[0] += clampf (v - z[0], -dn, up); return z[0]; });
            break;
        }
        case TornSpeaker:
        {
            const float kb = K (70.0f);
            run (x, s, ch, n, [=, &s] (float v, float)
            {
                float y = tsat (v);
                const float over = std::max (0.0f, std::abs (y) - 0.25f);
                z[0] += kb * (over - z[0]);
                z[1] += 0.2f * (s.rng.bi() - z[1]);
                y = y - sgn (y) * over * 0.9f * k + over * k * 1.6f * sgn (z[1]) * std::sin (y * 9.0f);
                return s.f[2].lp (s.f[1].eq (s.f[0].hp (y, c[0]), c[1]), c[2]);
            });
            break;
        }
        case SubOctave:
        {
            const float ka = K (60.0f), kr = K (10.0f);
            run (x, s, ch, n, [=, &s] (float v, float u)
            {
                const float l = s.f[0].lp (v, c[0]), e = std::abs (l);
                z[0] += (e > z[0] ? ka : kr) * (e - z[0]);
                if (z[1] <= 0 && l > z[0] * 0.2f + 1.0e-5f) { z[1] = 1; z[2] = z[2] > 0 ? -1.0f : 1.0f; if (z[2] > 0) z[3] = z[3] > 0 ? -1.0f : 1.0f; }
                else if (l < -z[0] * 0.2f) z[1] = 0;
                const float sub = s.f[1].lp (lerp (z[2], z[3], k) * z[0] * 1.4f, c[1]);
                return u + tsat (sub * (1.0f + 3.0f * a)) * a * 1.6f;
            });
            break;
        }
        case Crusher:
        {
            const float ka = K (900.0f), kr = K (40.0f * std::pow (0.04f, k)), kl = K (9000.0f), g = 1.0f + 5.0f * a;
            run (x, s, ch, n, [=] (float v, float)
            {
                const float e = std::abs (v);
                z[0] += (e > z[0] ? ka : kr) * (e - z[0]);
                const float comp = 0.3f / (z[0] + 0.3f / (1.0f + 60.0f * a * a));
                const float y = asymSat (v * lerp (1.0f, comp, std::min (1.0f, a * 3.0f)) * g, 0.3f);
                z[1] += kl * (y - z[1]);
                return lerp (y, z[1], a);
            });
            break;
        }
        case NoiseBurn:
        {
            const float ka = K (300.0f), kr = K (25.0f), kl = K (300.0f * std::pow (50.0f, k));
            run (x, s, ch, n, [=, &s] (float v, float u)
            {
                const float e = std::abs (v);
                z[0] += (e > z[0] ? ka : kr) * (e - z[0]);
                z[1] += kl * (s.rng.bi() - z[1]);
                return tsat ((u + z[1] * (1.0f + 1.5f * (1.0f - k)) * z[0] * 3.0f * a) * (1.0f + a));
            });
            break;
        }
        default: break;
    }
}

// ============================================================================ auto gain
const AutoGain& AutoGain::get() { static const AutoGain a; return a; }

float AutoGain::db (int t, float driveDb) const
{
    const float p = clampf (driveDb / kMaxDriveDb, 0.0f, 1.0f) * (float) (points - 1);
    const int i = std::min ((int) p, points - 2);
    return lerp (table[t][i], table[t][i + 1], p - (float) i);
}

AutoGain::AutoGain()
{
    for (auto& k : slope) k = 1;
    constexpr int N = 6144, skip = 2048;
    constexpr float sr = 48000.0f;
    std::vector<float> ref ((size_t) N), buf ((size_t) N);
    const float fr[] = { 61, 113, 197, 331, 587, 1033, 1811, 3203 };
    for (int i = 0; i < N; ++i)
    {
        float v = 0, g = 1;
        for (float f : fr) { v += g * std::sin (2.0f * kPi * f * (float) i / sr + f); g *= 0.8f; }
        ref[(size_t) i] = v;
    }
    // Louder-sounding highs count a little more
    auto loud = [&] (const std::vector<float>& b)
    {
        float lp = 0; double e = 0; const float k = onePoleK (1500.0f, sr);
        for (int i = 0; i < N; ++i) { lp += k * (b[(size_t) i] - lp); const float w = b[(size_t) i] + 0.6f * (b[(size_t) i] - lp); if (i >= skip) e += w * w; }
        return (float) std::sqrt (e / (N - skip));
    };
    double e = 0; for (float v : ref) e += v * v;
    const float norm = dbToLin (-15.0f) / (float) std::sqrt (e / N);
    for (float& v : ref) v *= norm;
    const float target = loud (ref);

    Stage st; st.prepare (8192);
    auto settings = [] (int t, float drive) { StageSettings q; q.type = t; q.on = true; q.autoGain = false; q.measuring = true; q.chr = typeInfo (t).characterDefault; q.drive = drive; return q; };
    // The most any type can amplify a tone: keeps normal feedback from running away
    for (int t = 0; t < numTypes; ++t)
        for (float lv : { 0.003f, 0.2f, 0.7f })
            for (float f : { 110.0f, 900.0f })
                for (float drive : { 0.0f, 24.0f })
                {
                    if (drive > 0 && typeInfo (t).gainDriven) continue;
                    constexpr int M = 1800;
                    st.reset(); st.begin (settings (t, drive), M); st.setRate (sr);
                    for (int i = 0; i < M; ++i) buf[(size_t) i] = lv * std::sin (2.0f * kPi * f * (float) i / sr);
                    st.process (buf.data(), 0, M); st.end();
                    double o = 0; for (int i = M / 2; i < M; ++i) o += buf[(size_t) i] * buf[(size_t) i];
                    slope[t] = std::max (slope[t], std::min (20.0f, (float) std::sqrt (o / (M / 2)) / (lv * 0.7071f)));
                }
    for (int t = 0; t < numTypes; ++t)
        for (int p = 0; p < points; ++p)
        {
            st.reset(); st.begin (settings (t, kMaxDriveDb * (float) p / (float) (points - 1)), N); st.setRate (sr);
            buf = ref; st.process (buf.data(), 0, N); st.end();
            table[t][p] = clampf (linToDb (target / std::max (1.0e-5f, loud (buf))), -60.0f, 18.0f);
        }
}
}
