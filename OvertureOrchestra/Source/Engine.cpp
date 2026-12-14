#include "Engine.h"
#include <cmath>

namespace oo
{
int menuIndexOf (const char* id)
{
    for (int i = 0; i < kMenuSize; ++i)
        if (juce::String (kMenu[i].id) == id) return i;
    return -1;
}

Engine::Engine()
{
    lib = Library::get();
    demo.reserve (2048);
    test.reserve (64);
    buildDemo();
    for (auto& m : meters) m.store (0);
}

void Engine::prepare (double sampleRate, int block)
{
    sr = sampleRate;
    maxBlock = juce::jmax (16, block);
    for (auto& p : parts) { p.buf.setSize (2, maxBlock, false, true, true); p.buf.clear(); }
    wet.setSize (2, maxBlock, false, true, true);
    merged.ensureSize (8192);
    hall.reset();
    hall.prepare ({ sr, (juce::uint32) maxBlock, 2 });
    hall.loadImpulseResponse (makeHall (sr), sr, juce::dsp::Convolution::Stereo::yes,
                              juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
    for (auto& v : voices) v.active = false;
    limGain = 1;
}

void Engine::setPart (int p, const PartSettings& s)
{
    if (p < 0 || p >= kParts) return;
    auto& P = parts[(size_t) p];
    P.set = s;
    P.inst = lib ? lib->instrumentForMenu (s.menu) : nullptr;
}

float Engine::velGain (int vel)
{
    return 0.25f + 0.75f * std::pow (juce::jlimit (1, 127, vel) / 127.0f, 1.4f);
}

// ---------------------------------------------------------------- the hall
juce::AudioBuffer<float> Engine::makeHall (double rate) const
{
    const float seconds = 2.6f;
    const int n = (int) (rate * seconds);
    const int pre = (int) (rate * 0.022);
    juce::AudioBuffer<float> ir (2, n);
    ir.clear();
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::Random r (ch == 0 ? 0x0D0E : 0x5EA7);
        auto* d = ir.getWritePointer (ch);
        // early reflections off the stage walls
        for (int k = 0; k < 14; ++k)
        {
            const double t = 0.004 + 0.075 * std::pow (r.nextDouble(), 0.8);
            const int i = pre + (int) (t * rate);
            if (i < n) d[i] += (r.nextBool() ? 1.0f : -1.0f) * (0.55f - 0.03f * (float) k) * (0.6f + 0.4f * r.nextFloat());
        }
        // diffuse tail: noise that gets darker and quieter (-60 dB at the end)
        float lp = 0, lp2 = 0, hpPrev = 0, hp = 0;
        for (int i = pre; i < n; ++i)
        {
            const float t = (float) (i - pre) / (float) rate;
            const float fade = std::exp (-6.9f * t / seconds);
            const float build = juce::jmin (1.0f, t / 0.06f);       // the tail swells in over the first 60 ms
            const float a = juce::jlimit (0.15f, 0.92f, 0.3f + 0.65f * t / seconds);
            lp += (1.0f - a) * (r.nextFloat() * 2.0f - 1.0f - lp);
            lp2 += (1.0f - a) * (lp - lp2);
            hp = 0.995f * (hp + lp2 - hpPrev);                       // keep low rumble out
            hpPrev = lp2;
            d[i] += hp * fade * build * 0.9f;
        }
    }
    return ir;
}

// ---------------------------------------------------------------- notes
void Engine::startVoice (int ch, int note, const Zone& z, float gain, float attack, float release, bool isRelease)
{
    if (! lib || z.sample < 0) return;
    int pick = -1;
    for (int i = 0; i < kVoices; ++i)
        if (! voices[(size_t) i].active) { pick = i; break; }
    if (pick < 0)   // steal: the quietest released voice, else the oldest
    {
        float best = 1e9f;
        for (int i = 0; i < kVoices; ++i)
        {
            auto& v = voices[(size_t) i];
            const float score = (v.released ? 0.0f : 1.0f) + v.env + (float) (v.started) * 1e-12f;
            if (score < best) { best = score; pick = i; }
        }
    }
    auto& v = voices[(size_t) pick];
    const auto& s = lib->sample (z.sample);
    v.active = true; v.released = false; v.pedalHeld = false; v.isRelease = isRelease;
    v.part = ch; v.note = note; v.zone = &z; v.sample = &s;
    v.pos = 0;
    v.baseInc = (s.rate / sr) * std::pow (2.0, (note - z.root) / 12.0);
    v.gain = gain * z.gain;
    v.env = 0;
    v.attackStep = 1.0f / (float) juce::jmax (1.0, attack * sr);
    v.releaseCoef = (float) std::exp (std::log (0.001) / juce::jmax (1.0, release * sr));
    v.started = clock;
    lib->requestWarm (z.sample);
}

void Engine::noteOn (int ch, int note, int vel)
{
    auto& P = parts[(size_t) ch];
    if (P.inst == nullptr || vel <= 0) return;
    for (auto& v : voices)   // the same key again: let the old note go quickly (like a real damper / bow change)
        if (v.active && v.part == ch && v.note == note && ! v.isRelease)
        {
            v.released = true; v.pedalHeld = false;
            v.releaseCoef = juce::jmin (v.releaseCoef, (float) std::exp (std::log (0.001) / (0.08 * sr)));
        }
    ++P.rr;
    const float g = velGain (vel);
    for (auto& z : P.inst->zones)
        if (note >= z.lo && note <= z.hi && vel >= z.vl && vel <= z.vh && (z.rrn <= 1 || (int) (P.rr % (uint32_t) z.rrn) == z.rr))
            startVoice (ch, note, z, g, P.inst->attack, P.inst->release, false);
    P.vel[(size_t) note] = (uint8_t) vel;
    P.onAt[(size_t) note] = clock;
}

void Engine::noteOff (int ch, int note)
{
    auto& P = parts[(size_t) ch];
    bool any = false;
    for (auto& v : voices)
        if (v.active && v.part == ch && v.note == note && ! v.released && ! v.isRelease)
        {
            any = true;
            if (P.sustain) v.pedalHeld = true;
            else v.released = true;
        }
    // Piano: the soft thump of the damper coming down (quieter the longer the note was held).
    if (any && ! P.sustain && P.inst != nullptr && ! P.inst->releaseZones.empty())
    {
        const double held = (double) (clock - P.onAt[(size_t) note]) / sr;
        const float g = velGain (P.vel[(size_t) note]) * juce::Decibels::decibelsToGain ((float) (-2.0 * held));
        for (auto& z : P.inst->releaseZones)
            if (note >= z.lo && note <= z.hi)
                startVoice (ch, note, z, g, 0.001f, 0.3f, true);
    }
}

void Engine::allNotesOff()
{
    for (auto& v : voices)
        if (v.active) { v.released = true; v.pedalHeld = false; }
    for (auto& p : parts) p.sustain = false;
}

void Engine::handle (const juce::MidiMessage& m)
{
    const int ch = m.getChannel() - 1;
    if (ch < 0 || ch >= kParts) return;
    auto& P = parts[(size_t) ch];
    if (m.isNoteOn()) noteOn (ch, m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff()) noteOff (ch, m.getNoteNumber());
    else if (m.isPitchWheel()) P.bend = (float) std::pow (2.0, ((m.getPitchWheelValue() - 8192) / 8192.0) * 2.0 / 12.0);
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), val = m.getControllerValue();
        if (cc == 64)
        {
            const bool down = val >= 64;
            if (P.sustain && ! down)
                for (auto& v : voices)
                    if (v.active && v.part == ch && v.pedalHeld) { v.pedalHeld = false; v.released = true; }
            P.sustain = down;
        }
        else if (cc == 7) P.cc7 = juce::jmin (1.27f, val / 100.0f) * juce::jmin (1.27f, val / 100.0f);
        else if (cc == 11) P.cc11 = (val / 127.0f) * (val / 127.0f);
        else if (cc == 120 || cc == 123)
        {
            for (auto& v : voices)
                if (v.active && v.part == ch) { v.released = true; v.pedalHeld = false; }
            P.sustain = false;
        }
        else if (cc == 121) { P.cc7 = 1; P.cc11 = 1; P.bend = 1; P.sustain = false; }
    }
}

// ---------------------------------------------------------------- audio
void Engine::renderVoice (Voice& v, float* l, float* r, int num)
{
    const auto& s = *v.sample;
    const auto& z = *v.zone;
    const int16_t* d = s.data;
    const int64_t frames = s.frames;
    const bool loop = z.loopEnd > 0;
    const int64_t ls = z.loopStart, le = z.loopEnd, len = le - ls;
    const double inc = v.baseInc * parts[(size_t) v.part].bend;
    constexpr float k = 1.0f / 32768.0f;
    double pos = v.pos;
    float env = v.env;

    auto at = [&] (int64_t i, int c) -> float
    {
        if (loop && i >= le) i -= len;
        if (i < 0 || i >= frames) return 0.0f;
        return (float) d[i * 2 + c];
    };

    for (int n = 0; n < num; ++n)
    {
        if (! v.released && ! v.pedalHeld) { if (env < 1.0f) env = juce::jmin (1.0f, env + v.attackStep); }
        else if (v.pedalHeld) { if (env < 1.0f) env = juce::jmin (1.0f, env + v.attackStep); }
        else
        {
            env *= v.releaseCoef;
            if (env < 0.0005f) { v.active = false; break; }
        }
        const int64_t i = (int64_t) pos;
        if (! loop && i >= frames - 1) { v.active = false; break; }
        const float f = (float) (pos - (double) i);
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            const float ym1 = at (i - 1, c), y0 = at (i, c), y1 = at (i + 1, c), y2 = at (i + 2, c);
            // 4-point Hermite
            const float c1 = 0.5f * (y1 - ym1);
            const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
            const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
            out[c] = ((c3 * f + c2) * f + c1) * f + y0;
        }
        const float g = env * v.gain * k;
        l[n] += out[0] * g;
        r[n] += out[1] * g;
        pos += inc;
        if (loop && pos >= (double) le) pos -= (double) len;
    }
    v.pos = pos;
    v.env = env;
}

void Engine::render (int start, int num)
{
    if (num <= 0) return;
    for (auto& v : voices)
        if (v.active)
        {
            auto& P = parts[(size_t) v.part];
            P.used = true;
            renderVoice (v, P.buf.getWritePointer (0, start), P.buf.getWritePointer (1, start), num);
        }
    clock += (uint64_t) num;
}

void Engine::buildTest (int p)
{
    test.clear();
    auto& P = parts[(size_t) p];
    if (P.inst == nullptr || P.inst->zones.empty()) return;
    int lo = 127, hi = 0;
    for (auto& z : P.inst->zones) { lo = juce::jmin (lo, z.root); hi = juce::jmax (hi, z.root); }
    int base = (lo + hi) / 2;
    base -= ((base - 2) % 12 + 12) % 12;                // a D near the middle of the instrument
    const int phrase[] = { 0, 3, 7, 12, 10, 7, 5, 7 };
    const double q = 0.36;
    for (int i = 0; i < 8; ++i)
    {
        test.push_back ({ i * q, (uint8_t) p, (uint8_t) (base + phrase[i]), (uint8_t) (70 + 4 * i), true });
        test.push_back ({ i * q + q * 0.95, (uint8_t) p, (uint8_t) (base + phrase[i]), 0, false });
    }
    for (int n : { 0, 3, 7 })
    {
        test.push_back ({ 8 * q, (uint8_t) p, (uint8_t) (base + n), 96, true });
        test.push_back ({ 8 * q + 2.2, (uint8_t) p, (uint8_t) (base + n), 0, false });
    }
    std::stable_sort (test.begin(), test.end(), [] (const SeqEvent& a, const SeqEvent& b) { return a.t < b.t; });
}

void Engine::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi)
{
    const int num = out.getNumSamples();
    out.clear();
    if (num > maxBlock) prepare (sr, num);   // a host sent a bigger block than it promised
    for (auto& p : parts) { p.used = false; p.buf.clear (0, num); }

    // UI requests: demo / test / stop
    const int req = request.exchange (0);
    if (req == 1) { allNotesOff(); seq = &demo; seqIndex = 0; seqTime = 0; seqActive = true; }
    else if (req == -1 && seqActive) { seqActive = false; seq = nullptr; allNotesOff(); }
    else if (req >= 100 && req < 100 + kParts)
    {
        if (seqActive) allNotesOff();
        buildTest (req - 100);
        seq = &test; seqIndex = 0; seqTime = 0; seqActive = ! test.empty();
    }

    merged.clear();
    merged.addEvents (midi, 0, num, 0);
    if (seqActive && seq != nullptr)
    {
        const double end = seqTime + num / sr;
        while (seqIndex < seq->size() && (*seq)[seqIndex].t < end)
        {
            const auto& e = (*seq)[seqIndex++];
            const int off = juce::jlimit (0, num - 1, (int) ((e.t - seqTime) * sr));
            merged.addEvent (e.on ? juce::MidiMessage::noteOn (e.ch + 1, e.note, (juce::uint8) e.vel)
                                  : juce::MidiMessage::noteOff (e.ch + 1, e.note), off);
        }
        seqTime = end;
        if (seqIndex >= seq->size()) { seqActive = false; seq = nullptr; }
    }

    int pos = 0;
    for (const auto meta : merged)
    {
        const int at = juce::jlimit (0, num, meta.samplePosition);
        render (pos, at - pos);
        pos = juce::jmax (pos, at);
        handle (meta.getMessage());
    }
    render (pos, num - pos);

    // mix the parts: volume, seating (pan + width), reverb send
    bool anySolo = false;
    for (auto& p : parts) anySolo |= p.set.solo;
    wet.clear (0, num);
    auto* dl = out.getWritePointer (0);
    auto* dr = out.getNumChannels() > 1 ? out.getWritePointer (1) : nullptr;
    auto* wl = wet.getWritePointer (0);
    auto* wr = wet.getWritePointer (1);
    int voicesNow = 0;
    for (auto& v : voices) voicesNow += v.active ? 1 : 0;
    activeCount.store (voicesNow);

    for (int pi = 0; pi < kParts; ++pi)
    {
        auto& P = parts[(size_t) pi];
        const bool audible = ! P.set.mute && (! anySolo || P.set.solo);
        P.gainPrev = P.gainNow;
        P.gainNow = audible ? juce::Decibels::decibelsToGain (P.set.volumeDb, -80.0f) * P.cc7 * P.cc11 : 0.0f;
        if (! P.used) { meters[(size_t) pi].store (meters[(size_t) pi].load() * 0.8f); continue; }
        const float pan = juce::jlimit (-1.0f, 1.0f, P.set.pan);
        const float ang = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float gl = std::cos (ang) * juce::MathConstants<float>::sqrt2, gr = std::sin (ang) * juce::MathConstants<float>::sqrt2;
        const float w = juce::jlimit (0.0f, 1.0f, P.set.width);
        const float a = gl * (0.5f + 0.5f * w), b = gl * (0.5f - 0.5f * w);
        const float c = gr * (0.5f - 0.5f * w), d = gr * (0.5f + 0.5f * w);
        const float send = juce::jlimit (0.0f, 1.0f, P.set.reverb);
        const auto* sl = P.buf.getReadPointer (0);
        const auto* sr2 = P.buf.getReadPointer (1);
        float peak = 0;
        for (int n = 0; n < num; ++n)
        {
            const float g = P.gainPrev + (P.gainNow - P.gainPrev) * ((float) n / (float) num);
            const float L = (a * sl[n] + b * sr2[n]) * g, R = (c * sl[n] + d * sr2[n]) * g;
            dl[n] += L;
            if (dr) dr[n] += R;
            wl[n] += L * send;
            wr[n] += R * send;
            peak = juce::jmax (peak, std::abs (L), std::abs (R));
        }
        meters[(size_t) pi].store (juce::jmax (peak, meters[(size_t) pi].load() * 0.8f));
    }

    juce::dsp::AudioBlock<float> wb (wet.getArrayOfWritePointers(), 2, (size_t) num);
    hall.process (juce::dsp::ProcessContextReplacing<float> (wb));

    const float master = juce::Decibels::decibelsToGain (masterDb, -80.0f);
    const float hallGain = hallLevel * 1.6f;
    const float rel = (float) std::exp (-1.0 / (0.15 * sr));
    for (int n = 0; n < num; ++n)
    {
        float L = (dl[n] + wl[n] * hallGain) * master;
        float R = ((dr ? dr[n] : dl[n]) + wr[n] * hallGain) * master;
        // safety limiter: instant down, slow back up, never over -0.3 dBFS
        const float pk = juce::jmax (std::abs (L), std::abs (R));
        const float want = pk > 0.966f ? 0.966f / pk : 1.0f;
        limGain = want < limGain ? want : want - (want - limGain) * rel;
        L *= limGain; R *= limGain;
        dl[n] = L;
        if (dr) dr[n] = R;
    }
}

// ---------------------------------------------------------------- built-in demo (what Overture's parts sound like together)
void Engine::buildDemo()
{
    demo.clear();
    const double beat = 60.0 / 76.0;
    // D minor: i  VI  III  VII  i  iv  V  i
    const int roots[8] = { 2, 10, 5, 0, 2, 7, 9, 2 };
    const int third[8] = { 3, 4, 4, 4, 3, 3, 4, 3 };
    const int mel[8][4] = { { 69, 65, 74, 69 }, { 70, 74, 77, 74 }, { 72, 69, 65, 69 }, { 67, 64, 72, 76 },
                            { 77, 77, 76, 74 }, { 74, 74, 70, 67 }, { 69, 73, 76, 79 }, { 74, 74, 74, 74 } };
    auto add = [&] (double t, int ch, int note, int vel, double dur)
    {
        demo.push_back ({ t, (uint8_t) ch, (uint8_t) note, (uint8_t) vel, true });
        demo.push_back ({ t + dur, (uint8_t) ch, (uint8_t) note, 0, false });
    };
    auto near = [] (int pc, int lo) { int n = lo; while (((n % 12) + 12) % 12 != pc) ++n; return n; };
    for (int b = 0; b < 8; ++b)
    {
        const bool last = b == 7, big = b >= 4;
        const double t0 = b * 4 * beat, bar = last ? 8 * beat : 4 * beat;
        const int r = roots[b], t3 = (r + third[b]) % 12, f5 = (r + 7) % 12;
        const int vel = big ? 92 : 70;
        // ch1 piano melody
        if (b < 4 || b == 7)
        {
            if (! last) for (int q = 0; q < 4; ++q) add (t0 + q * beat, 0, mel[b][q], vel - 4 + (q == 0 ? 8 : 0), beat * 0.92);
            else add (t0, 0, 74, 84, bar * 0.95);
        }
        // ch2 piano accompaniment: flowing eighth-note arpeggios
        const int a0 = near (r, 50), a1 = near (t3, a0 + 1), a2 = near (f5, a1 + 1), a3 = a0 + 12;
        const int pat[8] = { a0, a2, a3, a1 + 12 <= 76 ? a1 + 12 : a1, a3, a2, a1, a2 };
        if (! last) for (int e = 0; e < 8; ++e) add (t0 + e * beat * 0.5, 1, pat[e], vel - 16 + (e % 4 == 0 ? 8 : 0), beat * 0.9);
        else { const int roll[4] = { a0, a1, a2, a3 }; for (int i = 0; i < 4; ++i) add (t0 + i * 0.05, 1, roll[i], 72, bar * 0.95); }
        // ch3 piano bass
        add (t0, 2, near (r, 31), vel, bar * 0.98);
        // ch4 strings lead: soft chord pad, then the melody
        if (! big) { for (int n : { near (t3, 60), near (f5, 64), near (r, 69) }) add (t0, 3, n, 58, bar * 0.99); }
        else if (! last) for (int q = 0; q < 4; ++q) add (t0 + q * beat, 3, mel[b][q], 96, beat * 0.98);
        else add (t0, 3, 74, 100, bar * 0.98);
        // ch5 strings bass
        add (t0, 4, near (r, 38), big ? 96 : 72, bar * 1.0);
        // ch6 brass lead + ch7 brass bass come in for the second half
        if (big)
        {
            for (int n : { near (r, 57), near (t3, 60) }) add (t0, 5, n, last ? 100 : 84, bar * 0.98);
            add (t0, 6, near (r, 33), last ? 100 : 86, bar * 0.98);
        }
        // ch8 flute doubles the melody an octave up in the second half
        if (big)
        {
            if (! last) for (int q = 0; q < 4; ++q) add (t0 + q * beat, 7, mel[b][q] + 12, 82, beat * 0.97);
            else add (t0, 7, 86, 88, bar * 0.95);
        }
        // ch9 bassoon: the chord's fifth (third on the last bar)
        add (t0, 8, near (last ? t3 : f5, 43), big ? 84 : 66, bar * 0.98);
    }
    std::stable_sort (demo.begin(), demo.end(), [] (const SeqEvent& a, const SeqEvent& b) { return a.t < b.t; });
    demoLength = demo.empty() ? 0 : demo.back().t + 3.0;
}
} // namespace oo
