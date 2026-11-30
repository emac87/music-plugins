import Foundation

/// Small deterministic RNG so a seed always rebuilds the same pattern.
public struct SeededRNG: RandomNumberGenerator {
    private var state: UInt64
    public init(seed: UInt64) { state = seed &+ 0x9E37_79B9_7F4A_7C15 }
    public mutating func next() -> UInt64 {
        state &+= 0x9E37_79B9_7F4A_7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58_476D_1CE4_E5B9
        z = (z ^ (z >> 27)) &* 0x94D0_49BB_1331_11EB
        return z ^ (z >> 31)
    }
    public mutating func unit() -> Double { Double(next() >> 11) / Double(1 << 53) }
    public mutating func chance(_ p: Double) -> Bool { unit() < p }
    public mutating func int(_ range: ClosedRange<Int>) -> Int { Int.random(in: range, using: &self) }
}

@inline(__always) func clamp(_ x: Double, _ lo: Double = 0, _ hi: Double = 1) -> Double { min(hi, max(lo, x)) }
@inline(__always) func vel(_ x: Double) -> UInt8 { UInt8(max(1, min(127, Int(x.rounded())))) }

/// How strong each 16th of a 4/4 bar is.
let metric: [Double] = [1.0, 0.2, 0.45, 0.25, 0.8, 0.2, 0.45, 0.25, 0.9, 0.2, 0.45, 0.25, 0.8, 0.2, 0.45, 0.25]

public enum Generator {

    // MARK: Public entry points

    /// Builds a full pattern, honouring the drum/melody locks against `previous`.
    public static func generate(_ s: Settings, previous: Pattern?) -> Pattern {
        let prof = s.style.profile
        var p = Pattern()
        p.bars = s.bars

        var progRNG = SeededRNG(seed: s.melodySeed &* 31 &+ 7)
        let prog = prof.progressions[progRNG.int(0...(prof.progressions.count - 1))]
        p.chordDegrees = (0..<s.bars).map { prog[$0 % prog.count] }

        let keepDrums = s.lockDrums && previous != nil && previous!.bars == s.bars
        let keepMelody = s.lockMelody && previous != nil && previous!.bars == s.bars
        let keepBass = s.lockBass && previous != nil && previous!.bars == s.bars && !(previous!.bass.isEmpty)

        if keepDrums {
            p.drums = previous!.drums
        } else {
            var rng = SeededRNG(seed: s.drumSeed)
            var hintSteps = Set<Int>()
            if keepMelody { hintSteps.formUnion(previous!.melody.map { $0.step }) }
            if keepBass { hintSteps.formUnion(previous!.bass.map { $0.step }) }
            let hint: Set<Int>? = hintSteps.isEmpty ? nil : hintSteps
            p.drums = drums(s, prof, &rng, melodyHint: hint)
        }

        if keepMelody {
            p.melody = previous!.melody
            p.chordDegrees = previous!.chordDegrees
        } else {
            var rng = SeededRNG(seed: s.melodySeed)
            p.melody = melody(s, prof, &rng, drums: p.drums, chords: p.chordDegrees)
        }

        if keepBass {
            p.bass = previous!.bass
        } else {
            var rng = SeededRNG(seed: s.bassSeed)
            p.bass = bass(s, prof, &rng, drums: p.drums, chords: p.chordDegrees, melody: p.melody)
        }
        return p
    }

    /// Keeps most of `old` and swaps in a share of a fresh take (unlocked parts only).
    public static func mutate(_ old: Pattern, settings s: Settings, amount: Double = 0.3) -> Pattern {
        var fresh = generate(s, previous: old)
        var rng = SeededRNG(seed: s.drumSeed ^ s.melodySeed ^ 0xA5A5)
        if !s.lockDrums {
            // Per bar-step-voice: keep old with probability 1-amount.
            var merged: [DrumHit] = []
            let oldKeys = Dictionary(grouping: old.drums, by: { $0.step * 16 + $0.voice.rawValue })
            let newKeys = Dictionary(grouping: fresh.drums, by: { $0.step * 16 + $0.voice.rawValue })
            for key in Set(oldKeys.keys).union(newKeys.keys) {
                // Never drop the downbeat kick or the backbeat.
                let pick: [DrumHit]?
                if rng.chance(amount) { pick = newKeys[key] } else { pick = oldKeys[key] }
                if let pick { merged += pick }
            }
            fresh.drums = merged.sorted { ($0.step, $0.micro) < ($1.step, $1.micro) }
            if !s.lockMelody {
                // Re-fit the melody to the merged drums, then blend with the old melody.
                var mrng = SeededRNG(seed: s.melodySeed)
                fresh.melody = melody(s, s.style.profile, &mrng, drums: fresh.drums, chords: fresh.chordDegrees)
            }
        }
        if !s.lockMelody {
            let oldByStep = Dictionary(old.melody.map { ($0.step, $0) }, uniquingKeysWith: { a, _ in a })
            var out: [MelodyNote] = []
            for n in fresh.melody {
                if let o = oldByStep[n.step], !rng.chance(amount) { out.append(MelodyNote(step: n.step, length: n.length, pitch: o.pitch, velocity: o.velocity)) }
                else { out.append(n) }
            }
            fresh.melody = out
        }
        if !s.lockBass {
            // Bass re-fits to whatever the drums became; keep a share of the old notes' pitches.
            let oldByStep = Dictionary(old.bass.map { ($0.step, $0) }, uniquingKeysWith: { a, _ in a })
            fresh.bass = fresh.bass.map { n in
                if let o = oldByStep[n.step], !rng.chance(amount) { return MelodyNote(step: n.step, length: n.length, pitch: o.pitch, velocity: o.velocity) }
                return n
            }
        }
        return fresh
    }

    // MARK: Drums

    static func drums(_ s: Settings, _ prof: StyleProfile, _ rng: inout SeededRNG, melodyHint: Set<Int>?) -> [DrumHit] {
        var hits: [DrumHit] = []
        let dens = s.density, cx = s.complexity

        func barKickSnare(_ rng: inout SeededRNG, bar: Int) -> (kick: [Bool], snare: [Bool]) {
            var k = [Bool](repeating: false, count: 16), sn = k
            for i in 0..<16 {
                var pk = prof.kick[i]
                if pk < 1 {
                    pk = pk * (0.35 + 1.3 * dens) + (pk == 0 && i % 2 == 0 ? cx * 0.04 : 0)
                    if let hint = melodyHint, hint.contains(bar * 16 + i) { pk += 0.3 * (1 - s.interplay) }
                }
                k[i] = rng.chance(clamp(pk))
                let ps = prof.snare[i]
                sn[i] = ps >= 1 || rng.chance(clamp(ps * (0.6 + 0.6 * dens)))
            }
            if prof.kick[0] > 0 { k[0] = true }
            if prof.doubleKick {
                // Metal: whole beats of 16th double-kick.
                let run = 0.15 + 0.75 * cx * dens
                for beat in 0..<4 where rng.chance(run) { for i in (beat * 4)..<(beat * 4 + 4) { k[i] = true } }
            }
            for i in 0..<16 where sn[i] && k[i] && prof.kick[i] < 1 && !prof.doubleKick { k[i] = false } // keep backbeats clean
            return (k, sn)
        }

        var rngA = rng
        let base = barKickSnare(&rngA, bar: 0)
        rng = rngA
        let fillChance = s.bars >= 2 ? 0.25 + 0.6 * cx : 0.15 * cx

        for bar in 0..<s.bars {
            let o = bar * 16
            var ks = base
            if bar > 0 && rng.chance(s.variation * (bar % 2 == 1 ? 0.8 : 0.5)) {
                // Variation bar: re-roll a few kick steps.
                let alt = barKickSnare(&rng, bar: bar)
                for i in 1..<16 where rng.chance(0.25 + 0.5 * s.variation) { ks.kick[i] = alt.kick[i] }
            }
            let isFillBar = bar == s.bars - 1 && rng.chance(fillChance)
            let fillStart = isFillBar ? (cx > 0.6 && rng.chance(0.5) ? 8 : 12) : 16

            for i in 0..<fillStart {
                if ks.kick[i] { hits.append(DrumHit(step: o + i, voice: .kick, velocity: vel(100 + 20 * metric[i] + rng.unit() * 6))) }
                if ks.snare[i] { hits.append(DrumHit(step: o + i, voice: prof.snareVoice, velocity: vel(104 + rng.unit() * 12))) }
                else if !ks.kick[i] && i % 4 != 0 && rng.chance(prof.ghost * (0.4 + 1.2 * cx)) {
                    hits.append(DrumHit(step: o + i, voice: prof.snareVoice == .rim ? .rim : .snare, velocity: vel(34 + rng.unit() * 16)))
                }
            }
            hats(prof, s, &rng, bar: bar, upTo: fillStart, into: &hits)

            if let perc = prof.perc, perc != .crash {
                for i in 0..<fillStart where i % 2 == 1 || perc == .shaker {
                    if rng.chance(prof.percChance * (0.3 + cx) * (perc == .shaker ? 0.6 : 0.35)) {
                        hits.append(DrumHit(step: o + i, voice: perc, velocity: vel(55 + rng.unit() * 30)))
                    }
                }
            }
            if bar == 0 && prof.crashOnOne {
                hits.append(DrumHit(step: 0, voice: .crash, velocity: 100))
            }
            if isFillBar { fill(prof, s, &rng, from: o + fillStart, to: o + 16, into: &hits) }
        }
        return hits.sorted { ($0.step, $0.micro) < ($1.step, $1.micro) }
    }

    static func hats(_ prof: StyleProfile, _ s: Settings, _ rng: inout SeededRNG, bar: Int, upTo end: Int, into hits: inout [DrumHit]) {
        let o = bar * 16, dens = s.density, cx = s.complexity
        for i in 0..<end {
            let onBeat8 = i % 2 == 0
            switch prof.hats {
            case .eighths:
                if onBeat8 { hits.append(DrumHit(step: o + i, voice: .closedHat, velocity: vel((i % 4 == 0 ? 82 : 64) + rng.unit() * 10))) }
                else if rng.chance(clamp((dens - 0.55) * 1.2)) { hits.append(DrumHit(step: o + i, voice: .closedHat, velocity: vel(45 + rng.unit() * 12))) }
                if i == 14 && rng.chance(cx * 0.35) { hits.removeLast(); hits.append(DrumHit(step: o + i, voice: .openHat, velocity: 75)) }
            case .sixteenths:
                let v = i % 4 == 0 ? 85.0 : (onBeat8 ? 68 : 50)
                if onBeat8 || rng.chance(0.55 + 0.45 * dens) { hits.append(DrumHit(step: o + i, voice: .closedHat, velocity: vel(v + rng.unit() * 10))) }
            case .trapRolls:
                guard onBeat8 else { continue }
                if i % 4 == 2 && rng.chance(0.15 + 0.55 * cx) {
                    // Roll: 16ths or 32nd-triplet bursts over this 8th.
                    let triplet = rng.chance(0.5)
                    let parts = triplet ? 6 : (rng.chance(0.5) ? 4 : 2)
                    for k in 0..<parts {
                        let pos = Double(k) * 2.0 / Double(parts)
                        let st = i + Int(pos)
                        hits.append(DrumHit(step: o + st, voice: .closedHat, velocity: vel(55 + Double(k) * 6 + rng.unit() * 8), micro: pos - Double(Int(pos))))
                    }
                } else {
                    hits.append(DrumHit(step: o + i, voice: .closedHat, velocity: vel((i % 4 == 0 ? 80 : 66) + rng.unit() * 10)))
                }
            case .offbeatOpen:
                if i % 4 == 2 { hits.append(DrumHit(step: o + i, voice: .openHat, velocity: vel(80 + rng.unit() * 10))) }
                else if rng.chance(0.25 + 0.6 * dens) { hits.append(DrumHit(step: o + i, voice: .closedHat, velocity: vel(48 + rng.unit() * 18))) }
            case .sparse:
                if i % 4 == 0 && rng.chance(0.3 + 0.5 * dens) { hits.append(DrumHit(step: o + i, voice: .closedHat, velocity: vel(50 + rng.unit() * 15))) }
            case .ride:
                if i % 4 == 0 || (onBeat8 && rng.chance(dens)) { hits.append(DrumHit(step: o + i, voice: .ride, velocity: vel((i % 4 == 0 ? 80 : 60) + rng.unit() * 10))) }
            }
        }
    }

    static func fill(_ prof: StyleProfile, _ s: Settings, _ rng: inout SeededRNG, from: Int, to: Int, into hits: inout [DrumHit]) {
        let n = to - from
        let electronic = s.style == .house || s.style == .techno
        let trap = s.style == .trap
        let toms: [DrumVoice] = [.highTom, .midTom, .lowTom]
        for k in 0..<n {
            let step = from + k
            let ramp = Double(k) / Double(max(1, n - 1))
            if trap {
                let parts = k >= n - 4 ? 3 : 1
                for j in 0..<parts {
                    hits.append(DrumHit(step: step, voice: .snare, velocity: vel(60 + 50 * ramp), micro: Double(j) / Double(parts)))
                }
            } else if electronic {
                if k % 2 == 0 || k >= n - 4 { hits.append(DrumHit(step: step, voice: prof.snareVoice, velocity: vel(60 + 55 * ramp))) }
                if (step % 16) % 4 == 0 { hits.append(DrumHit(step: step, voice: .kick, velocity: 110)) }
            } else {
                if k % (s.complexity > 0.5 ? 1 : 2) == 0 {
                    let useTom = rng.chance(0.4 + 0.4 * ramp)
                    let v: DrumVoice = useTom ? toms[min(2, Int(ramp * 3))] : .snare
                    hits.append(DrumHit(step: step, voice: v, velocity: vel(78 + 40 * ramp)))
                }
                if k == 0 { hits.append(DrumHit(step: step, voice: .kick, velocity: 105)) }
            }
        }
    }

    // MARK: Melody

    static func melody(_ s: Settings, _ prof: StyleProfile, _ rng: inout SeededRNG, drums: [DrumHit], chords: [Int]) -> [MelodyNote] {
        let bars = s.bars
        var kick = Set<Int>(), snare = Set<Int>(), any = Set<Int>()
        for h in drums where h.micro == 0 {
            if h.voice == .kick { kick.insert(h.step) }
            if h.voice == .snare || h.voice == .clap || h.voice == .rim { if h.velocity > 70 { snare.insert(h.step) } }
            if h.voice == .kick || h.voice == .snare || h.voice == .clap { any.insert(h.step) }
        }
        let inter = s.interplay

        /// How good step `i` of `bar` is for a melody onset, given the drums.
        func score(_ bar: Int, _ i: Int) -> Double {
            let a = bar * 16 + i
            var sc = metric[i] * 0.6
            if kick.contains(a) { sc += (1 - inter) * 1.1 }
            if snare.contains(a) { sc += 0.25 * (1 - inter) - 0.6 * inter }
            if !any.contains(a) {
                sc += inter * 0.8
                if any.contains(a - 1) || any.contains(a + 1) { sc += inter * 0.35 } // answer right after a hit
            }
            if i % 2 == 1 { sc += s.complexity * 0.45 - 0.3 }
            return sc
        }

        let perBar = Int((1.5 + 16 * prof.melodyDensity * s.density * (0.55 + 0.45 * s.complexity)).rounded())
        let count = max(1, min(14, perBar))

        // Phrase plan: which bars restate the motif ("A"), vary it, or answer ("B").
        func role(_ bar: Int) -> Character {
            switch bar % 4 {
            case 0: return "A"
            case 1: return "a"
            case 2: return bars >= 4 ? "A" : "a"
            default: return "B"
            }
        }

        var motif: [Int] = []          // onset positions inside a bar
        var motifPitches: [Int] = []   // semitone offsets from that bar's chord root
        var notes: [MelodyNote] = []

        let scaleIv = s.scale.intervals
        let harm = s.scale.harmonyIntervals
        let base = 12 * (s.octave + 1) + s.root      // MIDI note of the root
        let lo = base - 3, hi = base + 17

        // Pitch helpers in absolute MIDI notes.
        func inScale(_ n: Int) -> Bool { scaleIv.contains(((n - s.root) % 12 + 12) % 12) }
        func snap(_ n: Int) -> Int {
            for d in 0...6 { if inScale(n + d) { return n + d }; if inScale(n - d) { return n - d } }
            return n
        }
        func stepScale(_ n: Int, _ by: Int) -> Int {
            var x = n, left = abs(by)
            while left > 0 { x += by > 0 ? 1 : -1; if inScale(x) { left -= 1 } }
            return x
        }
        func chordTones(_ deg: Int) -> [Int] {
            // Triad on scale degree `deg` of the 7-note parent scale, as pitch classes.
            [0, 2, 4].map { k -> Int in
                let d = deg + k
                return (s.root + harm[d % 7] + 12 * (d / 7)) % 12
            }
        }
        func chordRootPC(_ deg: Int) -> Int { (s.root + harm[deg % 7]) % 12 }
        func nearestTone(_ from: Int, _ pcs: [Int], avoidSame: Bool) -> Int {
            var best = from, bestD = 99
            for n in (from - 7)...(from + 7) where pcs.contains((n % 12 + 12) % 12) {
                let d = abs(n - from)
                if avoidSame && d == 0 { continue }
                if d < bestD && n >= lo && n <= hi { best = n; bestD = d }
            }
            return best
        }

        var cur = snap(base + (rng.chance(0.5) ? 7 : 0))
        var dir = rng.chance(0.5) ? 1 : -1

        for bar in 0..<bars {
            let r = role(bar)
            let deg = chords.isEmpty ? 0 : chords[bar % chords.count]
            let tones = chordTones(deg)
            let rootPC = chordRootPC(deg)

            // 1) Rhythm.
            var scores = (0..<16).map { score(bar, $0) + rng.unit() * 0.35 }
            if !motif.isEmpty && r != "B" {
                let keep = r == "A" ? 1.6 * (1 - s.variation * 0.6) : 0.9 * (1 - s.variation * 0.5)
                for m in motif { scores[m] += keep }
            }
            if r == "B" && !motif.isEmpty { for m in motif { scores[m] -= 0.2 } }
            var onsets = Array((0..<16).sorted { scores[$0] > scores[$1] }.prefix(count)).sorted()
            // Phrase ending: let the last bar breathe a little.
            if bar == bars - 1 && onsets.count > 2 && rng.chance(0.5) { onsets.removeLast() }
            if motif.isEmpty { motif = onsets }

            // 2) Pitch.
            let reuse = !motifPitches.isEmpty && r != "B" && rng.chance(1 - s.variation * 0.7)
            var barPitches: [Int] = []
            let rootNear = { (n: Int) -> Int in
                var x = n; while ((x % 12) + 12) % 12 != rootPC { x -= 1 }; return x
            }
            for (j, i) in onsets.enumerated() {
                var n: Int
                if reuse && j < motifPitches.count {
                    // Sequence: same shape transposed onto this bar's chord, kept in key.
                    n = snap(rootNear(cur + 6) + motifPitches[j])
                    if n > hi { n -= 12 }; if n < lo { n += 12 }
                } else if metric[i] >= 0.8 || j == 0 {
                    n = nearestTone(cur, tones, avoidSame: rng.chance(0.6))
                    if rng.chance(prof.leapiness * 0.5) { n = nearestTone(n + dir * 5, tones, avoidSame: true) }
                } else {
                    let leap = rng.chance(prof.leapiness * (0.5 + s.complexity))
                    n = stepScale(cur, dir * (leap ? rng.int(2...3) : 1))
                    if rng.chance(0.2) { dir = -dir }
                }
                if n >= hi - 2 { dir = -1 }
                if n <= lo + 2 { dir = 1 }
                n = min(hi, max(lo, n))
                barPitches.append(n - rootNear(n + 0) + 0)
                cur = n
                notes.append(MelodyNote(step: bar * 16 + i, length: 1, pitch: UInt8(n), velocity: 0))
            }
            if motifPitches.isEmpty || r == "A" && !reuse { motifPitches = barPitches }
        }

        // Land the phrase on the tonic.
        if var last = notes.last {
            let pc = ((Int(last.pitch) - s.root) % 12 + 12) % 12
            if pc != 0 {
                let down = Int(last.pitch) - pc, up = down + 12
                let target = abs(up - Int(last.pitch)) < abs(Int(last.pitch) - down) && up <= hi ? up : down
                last.pitch = UInt8(max(lo, target)); notes[notes.count - 1] = last
            }
        }

        // 3) Lengths and velocities.
        let total = bars * 16
        for k in 0..<notes.count {
            let next = k + 1 < notes.count ? notes[k + 1].step : total + (notes.first?.step ?? 0)
            let gap = max(1, next - notes[k].step)
            let len = prof.legato >= 0.95 ? gap : max(1, Int((Double(gap) * prof.legato).rounded()))
            notes[k].length = min(16, len)
            let i = notes[k].step % 16
            let onKick = kick.contains(notes[k].step)
            notes[k].velocity = vel(72 + 30 * metric[i] + (onKick ? 8 : 0) + rng.unit() * 10)
        }
        return notes
    }
}


// MARK: - Bass

extension Generator {
    static func bass(_ s: Settings, _ prof: StyleProfile, _ rng: inout SeededRNG, drums: [DrumHit], chords: [Int], melody: [MelodyNote]) -> [MelodyNote] {
        let bars = s.bars, total = bars * 16
        let dens = clamp(s.density * 0.6 + prof.bassDensity * 0.8 - 0.2), cx = s.complexity
        var kick = Set<Int>(), snare = Set<Int>()
        for h in drums where h.micro == 0 {
            if h.voice == .kick { kick.insert(h.step) }
            if (h.voice == .snare || h.voice == .clap) && h.velocity > 70 { snare.insert(h.step) }
        }
        let mel = Set(melody.map { $0.step })
        let harm = s.scale.harmonyIntervals
        let scaleIv = s.scale.intervals
        let base = 12 * (s.bassOctave + 1) + s.root
        func inScale(_ n: Int) -> Bool { scaleIv.contains(((n - s.root) % 12 + 12) % 12) || harm.contains(((n - s.root) % 12 + 12) % 12) }
        /// Chord root for a bar as a MIDI note in the bass register.
        func chordRoot(_ bar: Int) -> Int {
            let deg = chords.isEmpty ? 0 : chords[bar % chords.count]
            var n = s.root + harm[deg % 7] + 12 * (s.bassOctave + 1)
            while n > base + 7 { n -= 12 }
            while n < base - 4 { n += 12 }
            return n
        }
        func fifth(_ bar: Int) -> Int {
            let deg = chords.isEmpty ? 0 : chords[bar % chords.count]
            let iv = (harm[(deg + 4) % 7] - harm[deg % 7] + 12) % 12
            return chordRoot(bar) + iv
        }

        // 1) Onsets + pitch choice per mode.
        var notes: [MelodyNote] = []
        func add(_ step: Int, _ pitch: Int, _ v: Double, len: Int = 0) {
            guard step >= 0, step < total, !notes.contains(where: { $0.step == step }) else { return }
            notes.append(MelodyNote(step: step, length: len, pitch: UInt8(max(12, min(96, pitch))), velocity: vel(v)))
        }
        for bar in 0..<bars {
            let o = bar * 16
            let r = chordRoot(bar), f = fifth(bar), oct = r + 12
            let nextR = chordRoot(bar + 1)
            switch prof.bassMode {
            case .root:
                for i in 0..<16 where kick.contains(o + i) { add(o + i, r, 100 + 15 * metric[i]) }
                if notes.last(where: { $0.step >= o }) == nil { add(o, r, 105) }
                for i in [6, 10, 14] where rng.chance(dens * 0.35 + cx * 0.2) && !mel.contains(o + i) {
                    add(o + i, rng.chance(0.5) ? f : r, 85)
                }
            case .chug:
                // Tight 8ths (16ths with density), locked to every kick; accents on the kick.
                let step16 = dens > 0.65 || cx > 0.7
                for i in 0..<16 where i % (step16 ? 1 : 2) == 0 || kick.contains(o + i) {
                    if snare.contains(o + i) && rng.chance(0.4) { continue }
                    let accent = kick.contains(o + i)
                    let pitch = rng.chance(cx * 0.12) ? r + (rng.chance(0.5) ? 1 : 6) : r   // b2 / tritone stabs
                    add(o + i, pitch, accent ? 118 : 88)
                }
            case .pulse16:
                for i in 0..<16 {
                    let on = kick.contains(o + i)
                    if on || i % 2 == 1 || rng.chance(dens * 0.6) {
                        let n = i % 4 == 3 && rng.chance(cx * 0.5) ? oct : (rng.chance(cx * 0.15) ? r + 1 : r)
                        add(o + i, n, on ? 112 : 84 + 10 * metric[i])
                    }
                }
            case .walking:
                // Quarter notes walking from this chord's root towards the next.
                var cur = r
                for beat in 0..<4 {
                    let i = beat * 4
                    var n: Int
                    if beat == 0 { n = r }
                    else if beat == 3 { n = nextR + (rng.chance(0.5) ? 1 : -1) }   // chromatic approach
                    else {
                        let tones = [r, r + 3, r + 4, f, r + 7, oct - 2].filter(inScale)
                        n = tones.min(by: { abs($0 - (cur + (nextR > cur ? 3 : -3))) < abs($1 - (cur + (nextR > cur ? 3 : -3))) }) ?? f
                    }
                    add(o + i, n, 92 + 12 * metric[i])
                    if rng.chance(cx * 0.3) { add(o + i + 3, n + (rng.chance(0.5) ? 2 : -1), 70) }   // skip note
                    cur = n
                }
            case .offbeat:
                for beat in 0..<4 {
                    add(o + beat * 4 + 2, rng.chance(cx * 0.3) ? oct : r, 104)
                    if dens > 0.7 { add(o + beat * 4 + 3, r, 80) }    // rolling trance bass
                    if dens > 0.85 { add(o + beat * 4 + 1, r, 76) }
                }
            case .sub808:
                for i in 0..<16 where kick.contains(o + i) {
                    let jump = rng.chance(0.15 + cx * 0.35)
                    add(o + i, jump ? oct : (rng.chance(cx * 0.25) ? f : r), 110)
                }
                if notes.last(where: { $0.step >= o }) == nil { add(o, r, 110) }
            case .syncopated:
                for i in 0..<16 where kick.contains(o + i) { add(o + i, r, 108) }
                for i in 0..<16 where !kick.contains(o + i) && !snare.contains(o + i) && i % 2 == 1 || [3, 7, 11].contains(i) {
                    guard !kick.contains(o + i) else { continue }
                    if rng.chance(dens * 0.5 + cx * 0.15) && !mel.contains(o + i) {
                        let pick = rng.unit()
                        add(o + i, pick < 0.45 ? r : (pick < 0.75 ? f : (pick < 0.9 ? oct : r - 2)), 82 + rng.unit() * 14)
                    }
                }
                if notes.last(where: { $0.step >= o }) == nil { add(o, r, 108) }
            case .octaves:
                for i in stride(from: 0, to: 16, by: 2) { add(o + i, (i / 2) % 2 == 0 ? r : oct, 100 + 10 * metric[i]) }
                if dens > 0.8 { for i in stride(from: 1, to: 16, by: 4) where rng.chance(0.4) { add(o + i, r, 78) } }
            case .sustained:
                add(o, r, 100)
                if dens > 0.45 || rng.chance(cx * 0.5) { add(o + 8, rng.chance(0.4) ? f : r, 92) }
                if prof.tempoHint > 160 && rng.chance(dens) { add(o + 10, r, 96) }  // dnb rhythm on the 2nd kick
            }
            // Turnaround into the next bar.
            if bar == bars - 1 || rng.chance(cx * 0.25) {
                if prof.bassMode != .walking && prof.bassMode != .chug && prof.bassMode != .pulse16 && rng.chance(0.3 + cx * 0.5) {
                    add(o + 14, nextR + (rng.chance(0.5) ? 2 : -1), 88)
                }
            }
        }
        notes.sort { $0.step < $1.step }

        // 2) Lengths: hold to the next note per mode, never across the loop end.
        let hold: Double
        switch prof.bassMode {
        case .chug, .pulse16: hold = 0.6
        case .offbeat: hold = 0.7
        case .walking: hold = 0.9
        case .sub808, .sustained: hold = 1.0
        case .octaves: hold = 0.8
        case .root, .syncopated: hold = 0.85
        }
        for k in 0..<notes.count {
            let next = k + 1 < notes.count ? notes[k + 1].step : total
            let gap = max(1, next - notes[k].step)
            notes[k].length = max(1, min(16, Int((Double(gap) * hold).rounded(.down)) == 0 ? 1 : Int((Double(gap) * hold).rounded(.down))))
        }
        return notes
    }
}
