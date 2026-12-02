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

    /// Builds a full pattern, honouring each part's lock against `previous`.
    /// The first part of each kind plays the main role; extra parts complement it.
    public static func generate(_ s: Settings, previous: Pattern?) -> Pattern {
        let prof = s.style.profile
        var p = Pattern()
        p.bars = s.bars
        let same = previous != nil && previous!.bars == s.bars
        func kept(_ part: Part) -> Lane? {
            guard part.locked, same, let l = previous!.lanes[part.id] else { return nil }
            return l
        }
        let mainDrums = s.mainPart(.drums), mainMel = s.mainPart(.melody)

        var progRNG = SeededRNG(seed: (mainMel?.seed ?? s.melodySeed) &* 31 &+ 7)
        let prog = prof.progressions[progRNG.int(0...(prof.progressions.count - 1))]
        p.chordDegrees = (0..<s.bars).map { prog[$0 % prog.count] }
        if let m = mainMel, kept(m) != nil, let prev = previous, prev.chordDegrees.count == s.bars { p.chordDegrees = prev.chordDegrees }

        // 1) The groove every part locks to: the main drum part (or a silent one if there is none).
        let groove: [DrumHit]
        if let d = mainDrums, let k = kept(d) {
            groove = k.hits
        } else {
            var rng = SeededRNG(seed: mainDrums?.seed ?? s.drumSeed)
            var hint = Set<Int>()
            for part in s.parts where part.kind != .drums { if let k = kept(part) { hint.formUnion(k.notes.map { $0.step }) } }
            groove = drums(s, prof, &rng, melodyHint: hint.isEmpty ? nil : hint)
        }
        if let d = mainDrums { p.lanes[d.id] = Lane(hits: groove) }

        // 2) Extra drum parts: percussion layers in the gaps.
        for part in s.parts where part.kind == .drums && part.id != mainDrums?.id {
            if let k = kept(part) { p.lanes[part.id] = k; continue }
            var rng = SeededRNG(seed: part.seed)
            p.lanes[part.id] = Lane(hits: percLayer(s, prof, &rng, main: groove, layer: s.layer(of: part.id)))
        }

        // 3) Melodies: the first fits the drums, each extra one answers the ones before it.
        var earlier: [MelodyNote] = []
        var mainMelody: [MelodyNote] = []
        for part in s.parts where part.kind == .melody {
            let layer = s.layer(of: part.id)
            let notes: [MelodyNote]
            if let k = kept(part) {
                notes = k.notes
            } else {
                var ps = s; ps.octave = part.octave
                var rng = SeededRNG(seed: part.seed)
                notes = layer == 0
                    ? melody(ps, prof, &rng, drums: groove, chords: p.chordDegrees)
                    : counterMelody(ps, prof, &rng, drums: groove, chords: p.chordDegrees, others: earlier, layer: layer)
            }
            if layer == 0 { mainMelody = notes }
            earlier += notes
            p.lanes[part.id] = Lane(notes: notes)
        }

        // 4) Bass parts: locked to the kick and the chords; extras use a different pattern.
        for part in s.parts where part.kind == .bass {
            if let k = kept(part) { p.lanes[part.id] = k; continue }
            let layer = s.layer(of: part.id)
            var ps = s; ps.bassOctave = part.octave
            var pr = prof
            if layer > 0 { pr.bassMode = altBassMode(prof.bassMode, layer: layer) }
            var rng = SeededRNG(seed: part.seed)
            p.lanes[part.id] = Lane(notes: bass(ps, pr, &rng, drums: groove, chords: p.chordDegrees, melody: mainMelody))
        }
        return p
    }

    /// Keeps most of `old` and swaps in a share of a fresh take (unlocked parts only).
    public static func mutate(_ old: Pattern, settings s: Settings, amount: Double = 0.3) -> Pattern {
        var fresh = generate(s, previous: old)
        var rng = SeededRNG(seed: s.parts.reduce(s.drumSeed) { $0 ^ $1.seed } ^ 0xA5A5)
        for part in s.parts where !part.locked {
            switch part.kind {
            case .drums:
                // Per step-voice: keep old with probability 1-amount.
                var merged: [DrumHit] = []
                let oldKeys = Dictionary(grouping: old.hits(part.id), by: { $0.step * 16 + $0.voice.rawValue })
                let newKeys = Dictionary(grouping: fresh.hits(part.id), by: { $0.step * 16 + $0.voice.rawValue })
                for key in Set(oldKeys.keys).union(newKeys.keys).sorted() {
                    if let pick = rng.chance(amount) ? newKeys[key] : oldKeys[key] { merged += pick }
                }
                fresh.lanes[part.id] = Lane(hits: merged.sorted { ($0.step, $0.micro) < ($1.step, $1.micro) })
            case .melody, .bass:
                let oldByStep = Dictionary(old.notes(part.id).map { ($0.step, $0) }, uniquingKeysWith: { a, _ in a })
                let blended = fresh.notes(part.id).map { n -> MelodyNote in
                    if let o = oldByStep[n.step], !rng.chance(amount) { return MelodyNote(step: n.step, length: n.length, pitch: o.pitch, velocity: o.velocity) }
                    return n
                }
                fresh.lanes[part.id] = Lane(notes: blended)
            }
        }
        return fresh
    }

    // MARK: Extra parts

    /// A second (third …) melody: fewer notes, placed in the gaps of the drums and the earlier melodies.
    static func counterMelody(_ s: Settings, _ prof: StyleProfile, _ rng: inout SeededRNG, drums: [DrumHit], chords: [Int],
                              others: [MelodyNote], layer: Int) -> [MelodyNote] {
        var cs = s
        cs.interplay = max(0.8, s.interplay)
        cs.density = s.density * (layer == 1 ? 0.7 : 0.55)
        // The other melodies' onsets count as loud hits, so this line answers them instead of doubling.
        var busy = drums
        for n in others { busy.append(DrumHit(step: n.step, voice: .clap, velocity: 100)) }
        return melody(cs, prof, &rng, drums: busy, chords: chords)
    }

    /// An extra drum part: a pulse voice plus accents that stay out of the kick/snare's way.
    static func percLayer(_ s: Settings, _ prof: StyleProfile, _ rng: inout SeededRNG, main: [DrumHit], layer: Int) -> [DrumHit] {
        let total = s.bars * 16, dens = s.density, cx = s.complexity
        let core = Set(main.filter { $0.micro == 0 && [.kick, .snare, .clap].contains($0.voice) }.map { $0.step })
        let sets: [[DrumVoice]] = [[.shaker, .rim, .highTom, .midTom], [.ride, .lowTom, .midTom, .clap], [.closedHat, .openHat, .rim, .highTom]]
        let vs = sets[(max(1, layer) - 1) % sets.count]
        var hits: [DrumHit] = []
        func add(_ st: Int, _ v: DrumVoice, _ vel: UInt8) {
            guard st >= 0, st < total, !hits.contains(where: { $0.step == st && $0.voice == v }) else { return }
            hits.append(DrumHit(step: st, voice: v, velocity: vel))
        }
        // Pulse: 8ths, or 16ths when dense.
        let every = dens > 0.6 ? 1 : 2
        for st in 0..<total where (st % 16) % every == 0 {
            let i = st % 16
            if rng.chance(0.5 + 0.45 * dens) { add(st, vs[0], vel((i % 4 == 0 ? 78 : 54) + rng.unit() * 14)) }
        }
        // A one-bar accent figure in the gaps, repeated with a little variation.
        var figure: [(Int, DrumVoice)] = []
        for i in 0..<16 where !core.contains(i) && i % 4 != 0 {
            if rng.chance(0.12 + 0.3 * cx + 0.1 * dens) { figure.append((i, vs[rng.int(1...(vs.count - 1))])) }
        }
        if figure.isEmpty { figure = [(rng.chance(0.5) ? 6 : 14, vs[1])] }
        for bar in 0..<s.bars {
            for (i, v) in figure {
                let st = bar * 16 + i
                if core.contains(st) || (bar > 0 && rng.chance(s.variation * 0.4)) { continue }
                add(st, v, vel(72 + rng.unit() * 30))
            }
            if bar == s.bars - 1 && rng.chance(0.25 + 0.45 * cx) {
                for (k, v) in [DrumVoice.highTom, .midTom, .lowTom].enumerated() { add(bar * 16 + 13 + k, v, vel(82 + Double(k) * 10)) }
            }
        }
        return hits.sorted { ($0.step, $0.micro) < ($1.step, $1.micro) }
    }

    /// A different bass pattern for an extra bass part.
    static func altBassMode(_ m: BassMode, layer: Int) -> BassMode {
        let alts: [BassMode]
        switch m {
        case .root, .sub808, .syncopated: alts = [.sustained, .octaves]
        case .chug, .walking: alts = [.sustained, .root]
        case .pulse16, .offbeat: alts = [.sustained, .root]
        case .octaves: alts = [.root, .sustained]
        case .sustained: alts = [.syncopated, .octaves]
        }
        return alts[(max(1, layer) - 1) % alts.count]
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
