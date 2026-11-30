// Shatterbeat — shared DSP core implementation.
#include "Shatterbeat.h"
#include <algorithm>
#include <cmath>

namespace sb {

namespace {
constexpr double kPi = 3.14159265358979323846;

inline float envAt(const std::vector<EnvPoint>& pts, float u) {
    if (pts.empty()) return 0.f;
    if (u <= pts.front().t) return pts.front().v;
    for (size_t i = 1; i < pts.size(); ++i) {
        if (u <= pts[i].t) {
            const auto& a = pts[i - 1]; const auto& b = pts[i];
            float span = b.t - a.t;
            float f = span > 1e-6f ? (u - a.t) / span : 1.f;
            return a.v + (b.v - a.v) * f;
        }
    }
    return pts.back().v;
}

inline float hermite(float xm1, float x0, float x1, float x2, float t) {
    float c = (x1 - xm1) * 0.5f;
    float v = x0 - x1;
    float w = c + v;
    float a = w + v + (x2 - x0) * 0.5f;
    float b = w + a;
    return ((((a * t) - b) * t + c) * t + x0);
}

// Topology-preserving SVF (Simper).
struct SVF {
    float ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    float process(float x, FilterType type, float g, float k) {
        float a1 = 1.f / (1.f + g * (g + k));
        float a2 = g * a1;
        float a3 = g * a2;
        float v3 = x - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        switch (type) {
            case FilterType::LowPass:  return v2;
            case FilterType::HighPass: return x - k * v1 - v2;
            case FilterType::BandPass: return v1;
            default: return x;
        }
    }
};

inline uint32_t xorshift(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
} // namespace

// ================================================================ Voice
class Voice {
public:
    void prepare(double sr, int histLen) {
        sr_ = sr;
        size_ = histLen;
        hl_.assign((size_t)histLen, 0.f);
        hr_.assign((size_t)histLen, 0.f);
        xfadeLen_ = std::max(16, (int)(sr * 0.004));
        reset();
    }
    void reset() {
        std::fill(hl_.begin(), hl_.end(), 0.f);
        std::fill(hr_.begin(), hr_.end(), 0.f);
        written_ = 0; preset_ = nullptr; pad_ = -1; state_ = Idle;
        filtL_.reset(); filtR_.reset(); rfL_.reset(); rfR_.reset();
    }

    bool idle() const { return state_ == Idle; }
    bool stopping() const { return state_ == Stopping; }
    int  pad() const { return pad_; }
    long long startAbs() const { return startAbs_; }

    void start(const Preset* p, int pad, long long absNow, double bpm) {
        preset_ = p; pad_ = pad; state_ = Running;
        startAbs_ = absNow;
        mix_ = 0.f;
        spb_ = sr_ * 60.0 / bpm;
        repeatIdx_ = 0; posInRepeat_ = 0; readPhase_ = 0;
        lastPos_ = -1; nTails_ = 0;
        gateSmooth_ = 1.f; holdL_ = holdR_ = 0.f; holdCount_ = 0;
        filtL_.reset(); filtR_.reset(); rfL_.reset(); rfR_.reset();
        ringPhase_ = 0;
        rng_ = p->slice.seed ? p->slice.seed : 1;
        lastLoop_ = -1;
        const auto& st = p->stutter;
        const auto& rs = p->riser;
        if (p->time == TimeMode::Stutter) {
            capLen_ = std::max(64.0, st.division * spb_);
            anchor_ = (st.capture == Capture::Past) ? (double)absNow - capLen_ : (double)absNow;
            curD_ = capLen_;
            reverse_ = false;
        } else if (p->time == TimeMode::Riser) {
            capLen_ = std::max(64.0, rs.divisionStart * spb_);
            anchor_ = (double)absNow - capLen_;      // riser always repeats the slice just played
            curD_ = riserDivision(0.f) * spb_;
        }
        buildSlicePattern();
    }
    void stop() { if (state_ == Running) state_ = Stopping; }

    // In-place stereo. pedal = per-sample smoothed pedal values.
    void process(float* L, float* R, int n, long long absStart, double ppqStart, double bpm, const float* pedal) {
        const double bps = bpm / (60.0 * sr_);  // beats per sample
        spb_ = sr_ * 60.0 / bpm;
        for (int i = 0; i < n; ++i) {
            const long long abs = absStart + i;
            // record input
            int w = (int)(written_ % size_);
            hl_[(size_t)w] = L[i]; hr_[(size_t)w] = R[i];
            ++written_;
            if (state_ == Idle || !preset_) continue;

            const Preset& p = *preset_;
            float targetMix = (state_ == Running) ? 1.f : 0.f;
            mix_ += (targetMix - mix_) * mixCoef();
            if (state_ == Stopping && mix_ < 1e-4f) { state_ = Idle; preset_ = nullptr; pad_ = -1; continue; }

            float eL = L[i], eR = R[i];
            computeTime(p, abs, ppqStart + i * bps, pedal ? pedal[i] : 0.f, eL, eR);

            // gate (host-grid locked)
            if (p.gate.enabled && p.gate.lengthBeats > 0) {
                double ppq = ppqStart + i * bps;
                double u = std::fmod(ppq, p.gate.lengthBeats) / p.gate.lengthBeats;
                if (u < 0) u += 1.0;
                float g = envAt(p.gate.points, (float)u);
                g = 1.f - p.gate.depth * (1.f - g);
                gateSmooth_ += (g - gateSmooth_) * gateCoef();
                eL *= gateSmooth_; eR *= gateSmooth_;
            }
            colour(p.colour, eL, eR);
            eL *= p.outGain; eR *= p.outGain;

            float m = mix_ * p.wet;
            L[i] = L[i] * (1.f - m) + eL * m;
            R[i] = R[i] * (1.f - m) + eR * m;
        }
    }

private:
    enum State { Idle, Running, Stopping };

    float mixCoef()  const { return (float)(1.0 - std::exp(-1.0 / (0.002 * sr_))); }
    float gateCoef() const { return (float)(1.0 - std::exp(-1.0 / (0.0015 * sr_))); }

    // Read interpolated sample at absolute (fractional) position, clamped to valid history.
    void readAt(double pos, float& l, float& r) const {
        const double newest = (double)written_ - 2.0;            // keep x2 in range
        const double oldest = (double)written_ - (double)size_ + 4.0;
        if (pos > newest) pos = newest;
        if (pos < oldest) pos = oldest;
        long long ip = (long long)std::floor(pos);
        float t = (float)(pos - (double)ip);
        auto idx = [&](long long k) { long long m = k % size_; if (m < 0) m += size_; return (size_t)m; };
        size_t a = idx(ip - 1), b = idx(ip), c = idx(ip + 1), d = idx(ip + 2);
        l = hermite(hl_[a], hl_[b], hl_[c], hl_[d], t);
        r = hermite(hr_[a], hr_[b], hr_[c], hr_[d], t);
    }

    // Read with automatic crossfade whenever the read pointer jumps. Overlapping jumps each leave a
    // fading "tail"; tail weights fade linearly and the main pointer gets the remainder, so the output
    // stays continuous however close together the jumps are.
    struct Tail { double pos, inc; float w, dw; };
    void readSmooth(double pos, double inc, float& l, float& r) {
        if (lastPos_ >= 0 && std::abs(pos - (lastPos_ + lastInc_)) > 2.0) {
            float used = 0.f;
            for (int t = 0; t < nTails_; ++t) used += tails_[t].w;
            float w = std::max(0.f, 1.f - used);
            if (nTails_ == kMaxTails) {                      // drop the weakest tail
                int weakest = 0;
                for (int t = 1; t < nTails_; ++t) if (tails_[t].w < tails_[weakest].w) weakest = t;
                tails_[weakest] = tails_[--nTails_];
            }
            if (w > 1e-4f) tails_[nTails_++] = Tail{ lastPos_ + lastInc_, lastInc_, w, w / (float)xfadeLen_ };
        }
        readAt(pos, l, r);
        if (nTails_ > 0) {
            float used = 0.f, tl = 0.f, tr = 0.f;
            for (int t = 0; t < nTails_;) {
                Tail& tt = tails_[t];
                float a, b; readAt(tt.pos, a, b);
                tl += a * tt.w; tr += b * tt.w; used += tt.w;
                tt.pos += tt.inc; tt.w -= tt.dw;
                if (tt.w <= 0.f) tails_[t] = tails_[--nTails_]; else ++t;
            }
            float main = std::max(0.f, 1.f - used);
            l = l * main + tl; r = r * main + tr;
        }
        lastPos_ = pos; lastInc_ = inc;
    }

    double riserAmount(const Preset& p, long long abs, float pedal) const {
        double a;
        if (p.macro == MacroSource::AutoRamp) {
            double beats = (double)(abs - startAbs_) / spb_;
            a = p.riser.autoRampBeats > 0 ? std::min(1.0, beats / p.riser.autoRampBeats) : 1.0;
        } else {
            a = pedal;
        }
        a = std::clamp(a, 0.0, 1.0);
        return std::pow(a, (double)std::max(0.05f, p.riser.amountCurve));
    }
    double riserDivision(float a) const {
        const auto& rs = preset_->riser;
        double l0 = std::log2(rs.divisionStart), l1 = std::log2(rs.divisionEnd);
        double l = l0 + (l1 - l0) * a;
        if (rs.stepped) l = std::round(l);
        return std::pow(2.0, l);
    }

    void computeTime(const Preset& p, long long abs, double ppq, float pedal, float& eL, float& eR) {
        (void)ppq;
        const double elapsed = (double)(abs - startAbs_);
        switch (p.time) {
        case TimeMode::None: break;

        case TimeMode::Stutter: {
            const auto& st = p.stutter;
            if (st.capture == Capture::Live && elapsed < capLen_) {
                lastPos_ = (double)abs; lastInc_ = 1.0;      // pass-through while capturing
                break;
            }
            if (st.capture == Capture::Live && repeatIdx_ == 0) { repeatIdx_ = 1; posInRepeat_ = 0; readPhase_ = 0; newRepeat(st); }
            else if (posInRepeat_ >= curD_) { ++repeatIdx_; posInRepeat_ -= curD_; readPhase_ = 0; newRepeat(st); }
            double beats = elapsed / spb_;
            double rate = st.rateStart;
            if (st.rampBeats > 0) {
                double f = std::min(1.0, beats / st.rampBeats);
                rate = st.rateStart + (st.rateEnd - st.rateStart) * std::pow(f, (double)st.rampCurve);
            }
            int ri = std::min(repeatIdx_, 48);
            rate *= std::pow(2.0, st.pitchStep * ri / 12.0);
            double off = std::fmod(readPhase_, capLen_);
            double pos = reverse_ ? anchor_ + capLen_ - 1.0 - off : anchor_ + off;
            readSmooth(pos, reverse_ ? -rate : rate, eL, eR);
            readPhase_ += rate; posInRepeat_ += 1.0;
            float g = repGain_;
            if (st.gate < 0.999f) {
                double open = st.gate * curD_;
                double fade = std::min(xfadeLen_ * 1.0, open * 0.5);
                if (posInRepeat_ > open) g = 0.f;
                else if (posInRepeat_ > open - fade) g *= (float)((open - posInRepeat_) / fade);
            }
            eL *= g; eR *= g;
            if (st.filterStepOct != 0.f) {
                float hz = std::clamp(20000.f * std::pow(2.f, -std::abs(st.filterStepOct) * ri) , 40.f, 20000.f);
                if (st.filterStepOct > 0) hz = std::clamp(40.f * std::pow(2.f, st.filterStepOct * ri), 40.f, 20000.f);
                FilterType ft = st.filterStepOct > 0 ? FilterType::HighPass : FilterType::LowPass;
                float gg = (float)std::tan(kPi * std::min(hz, (float)(sr_ * 0.45)) / sr_);
                eL = rfL_.process(eL, ft, gg, 1.2f); eR = rfR_.process(eR, ft, gg, 1.2f);
            }
            break;
        }

        case TimeMode::Riser: {
            const auto& rs = p.riser;
            float a = (float)riserAmount(p, abs, pedal);
            if (posInRepeat_ >= curD_) {
                posInRepeat_ -= curD_; readPhase_ = 0; ++repeatIdx_;
                double dBeats = riserDivision(a);
                double cur = curD_ / spb_;
                double posBeats = elapsed / spb_;
                // growing divisions must land on their own grid, else keep the current length
                if (dBeats > cur + 1e-9) {
                    double m = std::fmod(posBeats + 1e-6, dBeats);
                    if (m > 2e-6 && dBeats - m > 2e-6) dBeats = cur;
                }
                curD_ = dBeats * spb_;
            }
            double rate = rs.rateStart * std::pow((double)rs.rateEnd / rs.rateStart, (double)a);
            double off = std::fmod(readPhase_, capLen_);
            readSmooth(anchor_ + off, rate, eL, eR);
            readPhase_ += rate; posInRepeat_ += 1.0;
            if (rs.filter != FilterType::Off) {
                float hz = rs.cutoffStartHz * std::pow(rs.cutoffEndHz / rs.cutoffStartHz, a);
                float gg = (float)std::tan(kPi * std::clamp(hz, 20.f, (float)(sr_ * 0.45)) / sr_);
                eL = rfL_.process(eL, rs.filter, gg, 1.0f); eR = rfR_.process(eR, rs.filter, gg, 1.0f);
            }
            break;
        }

        case TimeMode::TimeEnvelope: {
            const auto& te = p.timeEnv;
            double lenS = std::max(1.0, te.lengthBeats * spb_);
            double u;
            if (te.loop) u = std::fmod(elapsed, lenS) / lenS;
            else u = std::min(1.0, elapsed / lenS);
            double delay = std::max(0.0, (double)envAt(te.points, (float)u)) * spb_;
            double pos = (double)abs - delay;
            double inc = lastPos_ >= 0 ? pos - lastPos_ : 1.0;
            readSmooth(pos, inc, eL, eR);
            if (!te.loop && te.muteAfter) {
                float g = elapsed >= lenS ? 0.f : 1.f;
                tapeGate_ += (g - tapeGate_) * gateCoef();
                eL *= tapeGate_; eR *= tapeGate_;
            } else tapeGate_ = 1.f;
            break;
        }

        case TimeMode::SliceShuffle: {
            const auto& sp = p.slice;
            const int n = std::clamp(sp.slices, 1, 32);
            const double loopS = std::max(1.0, sp.lengthBeats * spb_);
            const double sliceS = loopS / n;
            long long loopIdx = (long long)std::floor(elapsed / loopS);
            if (loopIdx != lastLoop_) { lastLoop_ = loopIdx; if (sp.randomise && loopIdx > 0) buildSlicePattern(); }
            double inLoop = elapsed - loopIdx * loopS;
            int i = std::min(n - 1, (int)(inLoop / sliceS));
            double k = inLoop - i * sliceS;
            const SliceStep& s = pattern_[(size_t)i];
            double loopStart = (double)startAbs_ + loopIdx * loopS;
            int src = std::clamp((int)s.source, 0, n - 1);
            bool needPrev = s.reverse ? (src >= i) : (src > i);
            double base = loopStart + src * sliceS - (needPrev ? loopS : 0.0);
            double pos = s.reverse ? base + sliceS - 1.0 - k : base + k;
            readSmooth(pos, s.reverse ? -1.0 : 1.0, eL, eR);
            float g = s.mute ? 0.f : 1.f;
            tapeGate_ += (g - tapeGate_) * gateCoef();
            eL *= tapeGate_; eR *= tapeGate_;
            break;
        }
        }
    }

    void newRepeat(const StutterParams& st) {
        curD_ = std::max(32.0, st.division * spb_);
        repGain_ = std::pow(std::max(0.f, st.repeatDecay), (float)std::min(repeatIdx_, 64));
        reverse_ = st.reverseAlternate && (repeatIdx_ % 2 == 1);
    }

    void buildSlicePattern() {
        if (!preset_) return;
        const auto& sp = preset_->slice;
        const int n = std::clamp(sp.slices, 1, 32);
        for (int i = 0; i < 32; ++i) pattern_[(size_t)i] = SliceStep{ (int8_t)(i % n), false, false };
        if (sp.randomise) {
            for (int i = 0; i < n; ++i) {
                uint32_t r = xorshift(rng_);
                int choice = (int)(r % 100);
                SliceStep s { (int8_t)i, false, false };
                if (choice < 35)      s.source = (int8_t)(xorshift(rng_) % (uint32_t)n);
                else if (choice < 50) s.source = (int8_t)std::max(0, i - 1);      // repeat previous
                else if (choice < 58) s.reverse = true;
                else if (choice < 62) s.mute = true;
                pattern_[(size_t)i] = s;
            }
            pattern_[0] = SliceStep{ 0, false, false };   // keep the downbeat
        } else if (!sp.pattern.empty()) {
            for (int i = 0; i < n && i < (int)sp.pattern.size(); ++i) pattern_[(size_t)i] = sp.pattern[(size_t)i];
        }
    }

    void colour(const ColourParams& c, float& l, float& r) {
        if (c.downsample > 1) {
            if (holdCount_ <= 0) { holdL_ = l; holdR_ = r; holdCount_ = c.downsample; }
            --holdCount_;
            l = holdL_; r = holdR_;
        }
        if (c.bits > 0.5f && c.bits < 24.f) {
            float q = std::pow(2.f, c.bits - 1.f);
            l = std::round(l * q) / q; r = std::round(r * q) / q;
        }
        if (c.filter != FilterType::Off) {
            float g = (float)std::tan(kPi * std::clamp(c.cutoffHz, 20.f, (float)(sr_ * 0.45)) / sr_);
            float k = 2.f - 1.9f * std::clamp(c.resonance, 0.f, 1.f);
            l = filtL_.process(l, c.filter, g, k); r = filtR_.process(r, c.filter, g, k);
        }
        if (c.ringHz > 0.f && c.ringMix > 0.f) {
            float m = (float)std::sin(ringPhase_);
            ringPhase_ += 2.0 * kPi * c.ringHz / sr_;
            if (ringPhase_ > 2.0 * kPi) ringPhase_ -= 2.0 * kPi;
            l = l * (1.f - c.ringMix) + l * m * c.ringMix;
            r = r * (1.f - c.ringMix) + r * m * c.ringMix;
        }
    }

    double sr_ = 48000.0, spb_ = 24000.0;
    int size_ = 1;
    std::vector<float> hl_, hr_;
    long long written_ = 0;
    const Preset* preset_ = nullptr;
    int pad_ = -1;
    State state_ = Idle;
    long long startAbs_ = 0;
    float mix_ = 0.f;
    // time engines
    double anchor_ = 0, capLen_ = 1, curD_ = 1, posInRepeat_ = 0, readPhase_ = 0;
    int repeatIdx_ = 0; float repGain_ = 1.f; bool reverse_ = false;
    static constexpr int kMaxTails = 6;
    double lastPos_ = -1, lastInc_ = 1; int xfadeLen_ = 128;
    std::array<Tail, kMaxTails> tails_ {}; int nTails_ = 0;
    std::array<SliceStep, 32> pattern_ {};
    long long lastLoop_ = -1; uint32_t rng_ = 1;
    float gateSmooth_ = 1.f, tapeGate_ = 1.f;
    // colour
    float holdL_ = 0, holdR_ = 0; int holdCount_ = 0;
    SVF filtL_, filtR_, rfL_, rfR_;
    double ringPhase_ = 0;
};

// ================================================================ Engine
Engine::Engine() {
    for (int i = 0; i < kVoices; ++i) voices_.push_back(new Voice());
    pending_.reserve(64);
}
Engine::~Engine() { for (auto* v : voices_) delete v; }

void Engine::prepare(double sampleRate, int maxBlock) {
    sr_ = sampleRate; maxBlock_ = maxBlock;
    int hist = (int)(kHistorySeconds * sampleRate);
    for (auto* v : voices_) v->prepare(sampleRate, hist);
    dryL_.assign((size_t)maxBlock, 0.f); dryR_.assign((size_t)maxBlock, 0.f);
    pedalBuf_.assign((size_t)maxBlock, 0.f);
    reset();
}

void Engine::reset() {
    for (auto* v : voices_) v->reset();
    held_.fill(false); active_.fill(false); pending_.clear();
    abs_ = 0; ppq_ = 0; pedalEngaged_ = false;
}

void Engine::setBank(int b) { bank_ = std::clamp(b, 0, kBanks - 1); }

double Engine::nextGrid(double q) const {
    if (q <= 0) return -1.0;
    double g = std::ceil(ppq_ / q - 1e-9) * q;
    return g;
}

void Engine::request(int id, bool on, double q) {
    double at = nextGrid(q);
    if (!on) {
        // a release never lands before its own quantized start: a quick tap still plays one grid step
        for (auto& pe : pending_) if (pe.id == id && pe.on) at = std::max(at, pe.at + std::max(q, 0.0));
    }
    if (pending_.size() < pending_.capacity()) pending_.push_back({ id, on, at });
}

void Engine::padDown(int pad) {
    if (pad < 0 || pad >= kPads) return;
    const int id = bank_ * kPads + pad;
    const Preset& p = presetById(id);
    held_[id] = true;
    switch (p.trigger) {
    case TriggerMode::Momentary: request(id, true, p.quantize); break;
    case TriggerMode::Toggle:    request(id, !active_[id], p.quantize); break;
    case TriggerMode::Latch:
        if (active_[id]) { request(id, false, p.quantize); break; }
        for (int o = 0; o < kPads * kBanks; ++o)   // latch pads form one group: starting one ends the others
            if (o != id && active_[o] && presetById(o).trigger == TriggerMode::Latch) request(o, false, p.quantize);
        request(id, true, p.quantize);
        break;
    }
}

void Engine::padUp(int pad) {
    if (pad < 0 || pad >= kPads) return;
    // release whichever bank's copy of this pad is held (the bank may have changed while holding)
    for (int b = 0; b < kBanks; ++b) {
        const int id = b * kPads + pad;
        if (!held_[id]) continue;
        held_[id] = false;
        const Preset& p = presetById(id);
        if (p.trigger == TriggerMode::Momentary) request(id, false, p.quantizeRelease ? p.quantize : 0.0);
    }
}

void Engine::releaseAll() {
    for (int i = 0; i < kPads * kBanks; ++i) if (active_[i]) request(i, false, 0.0);
}

bool Engine::isPadActive(int pad) const { return pad >= 0 && pad < kPads && active_[bank_ * kPads + pad]; }

void Engine::setPedal(float v) { pedalTarget_ = std::clamp(v, 0.f, 1.f); }

Voice* Engine::findVoice(int id) {
    for (auto* v : voices_) if (!v->idle() && !v->stopping() && v->pad() == id) return v;
    return nullptr;
}

void Engine::activate(int id, long long absSample) {
    if (findVoice(id)) return;
    Voice* chosen = nullptr;
    for (auto* v : voices_) if (v->idle()) { chosen = v; break; }
    if (!chosen) {   // steal the oldest
        for (auto* v : voices_) if (!chosen || v->startAbs() < chosen->startAbs()) chosen = v;
        if (chosen->pad() >= 0) active_[chosen->pad()] = false;
    }
    chosen->start(&presetById(id), id, absSample, lastBpm_);
    active_[id] = true;
}

void Engine::deactivate(int id) {
    if (auto* v = findVoice(id)) v->stop();
    active_[id] = false;
}

void Engine::process(float* left, float* right, int numSamples, const Transport& t) {
    lastBpm_ = std::clamp(t.bpm, 20.0, 400.0);
    const double bps = lastBpm_ / (60.0 * sr_);
    if (t.hostProvidesPpq && t.playing) ppq_ = t.ppq;

    int done = 0;
    while (done < numSamples) {
        int n = std::min(numSamples - done, maxBlock_);
        float* L = left + done; float* R = right + done;

        // pedal smoothing (~15 ms) and pedal-pad engage
        const float pc = (float)(1.0 - std::exp(-1.0 / (0.015 * sr_)));
        for (int i = 0; i < n; ++i) { pedalSmooth_ += (pedalTarget_ - pedalSmooth_) * pc; pedalBuf_[(size_t)i] = pedalSmooth_; }
        if (pedalId_ >= 0) {
            const Preset& pp = presetById(pedalId_);
            float th = pp.riser.engageThreshold;
            if (!pedalEngaged_ && pedalTarget_ > th) { pedalEngaged_ = true; request(pedalId_, true, pp.quantize); }
            else if (pedalEngaged_ && pedalTarget_ < th * 0.5f) { pedalEngaged_ = false; request(pedalId_, false, 0.0); }
        }

        if (globalWet_ < 0.999f) { std::copy(L, L + n, dryL_.begin()); std::copy(R, R + n, dryR_.begin()); }

        // split the block at quantized trigger points
        int pos = 0;
        while (pos < n) {
            int seg = n - pos;
            double segPpq = ppq_ + pos * bps;
            // apply everything due now
            for (size_t k = 0; k < pending_.size();) {
                if (pending_[k].at < 0 || pending_[k].at <= segPpq + 1e-9) {
                    if (pending_[k].on) activate(pending_[k].id, abs_ + pos);
                    else deactivate(pending_[k].id);
                    pending_.erase(pending_.begin() + (long)k);
                } else ++k;
            }
            for (const auto& pe : pending_) {
                int off = (int)std::ceil((pe.at - segPpq) / bps - 1e-9);
                if (off > 0 && off < seg) seg = off;
            }
            for (auto* v : voices_) v->process(L + pos, R + pos, seg, abs_ + pos, segPpq, lastBpm_, pedalBuf_.data() + pos);
            pos += seg;
        }

        if (globalWet_ < 0.999f) {
            const float w = std::max(0.f, globalWet_);
            for (int i = 0; i < n; ++i) {
                L[i] = dryL_[(size_t)i] * (1.f - w) + L[i] * w;
                R[i] = dryR_[(size_t)i] * (1.f - w) + R[i] * w;
            }
        }
        abs_ += n;
        ppq_ += n * bps;
        done += n;
    }
}

} // namespace sb
