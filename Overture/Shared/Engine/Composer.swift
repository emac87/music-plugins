import Foundation

/// Writes a whole piece from the settings: form → harmony → themes → orchestration → every part.
/// Everything comes from the seeds, so the same settings always give the same piece.
public enum Composer {

    // MARK: Entry point

    public static func compose(_ s: Settings) -> Piece {
        let bpb = max(2, min(4, s.beatsPerBar))
        let P = s.phraseBars == 8 ? 8 : 4
        var orng = RNG(s.orchestraSeed)
        let form = makeForm(s, rng: &orng)

        var piece = Piece(beatsPerBar: bpb, bars: form.count * P)
        var harmonyByLetter: [String: [ChordSlot]] = [:]
        var themeByLetter: [String: [Note]] = [:]
        var prevOwner: PartID? = nil

        for (i, f) in form.enumerated() {
            let startBar = i * P
            let isLast = i == form.count - 1
            // Harmony (shared by sections with the same letter; the last section always ends home).
            let hKey = f.letter + (isLast ? "!" : "")
            if harmonyByLetter[hKey] == nil {
                var hr = RNG(s.harmonySeed ^ hash(hKey))
                harmonyByLetter[hKey] = makeHarmony(s, bars: P, bpb: bpb, letter: f.letter, final: isLast || f.letter == "A", rng: &hr)
            }
            let offset = Double(startBar * bpb)
            let slots = harmonyByLetter[hKey]!.map { var c = $0; c.start += offset; return c }
            piece.chords += slots

            if themeByLetter[hKey] == nil {
                var tr = RNG(s.themeSeed ^ hash(f.letter))
                themeByLetter[hKey] = makeTheme(s, slots: harmonyByLetter[hKey]!, bars: P, bpb: bpb, final: isLast, rng: &tr)
            }
            let roles = orchestrate(s, level: f.level, index: i, count: form.count, prevOwner: prevOwner, rng: &orng)
            prevOwner = roles.first(where: { $0.value == .melody })?.key ?? prevOwner
            piece.sections.append(Section(letter: f.letter, startBar: startBar, bars: P, level: f.level, roles: roles))
            let theme = themeByLetter[hKey]!.map { var n = $0; n.start += offset; return n }

            let sec = piece.sections[i]
            for id in PartID.allCases {
                let role = sec.roles[id] ?? .rest
                if role == .rest { continue }
                var prng = RNG(s.part(id).seed ^ (UInt64(i + 1) &* 0x9E3779B97F4A7C15) ^ UInt64((Role.allCases.firstIndex(of: role) ?? 0) &* 7919))
                let n = realize(role, part: id, s: s, section: sec, slots: slots, theme: theme, bpb: bpb, rng: &prng)
                piece.notes[id, default: []] += n
            }
        }
        for id in PartID.allCases { piece.notes[id] = tidy(piece.notes[id] ?? [], end: piece.lengthBeats) }
        return piece
    }

    static func hash(_ s: String) -> UInt64 {
        var h: UInt64 = 1469598103934665603
        for b in s.utf8 { h = (h ^ UInt64(b)) &* 1099511628211 }
        return h
    }

    // MARK: Form

    struct FormSection { var letter: String; var level: Int }

    static func makeForm(_ s: Settings, rng: inout RNG) -> [FormSection] {
        let letters: [String], levels: [Int]
        switch s.style {
        case .baroque:    letters = ["A", "A", "B", "A", "C", "A", "B", "A"]; levels = [1, 2, 2, 2, 3, 2, 2, 2]
        case .classical:  letters = ["A", "A", "B", "A", "C", "A", "B", "A"]; levels = [1, 1, 2, 2, 2, 1, 2, 2]
        case .romantic:   letters = ["A", "B", "A", "C", "A", "B", "C", "A"]; levels = [1, 2, 1, 3, 2, 2, 3, 1]
        case .film:       letters = ["A", "A", "B", "C", "A", "C", "B", "A"]; levels = [0, 1, 2, 3, 3, 2, 3, 1]
        case .minimalist: letters = ["A", "A", "A", "B", "B", "A", "C", "A"]; levels = [0, 1, 2, 2, 3, 2, 3, 1]
        }
        let n = max(2, min(8, s.sectionCount))
        let shift = s.intensity < 0.3 ? -1 : (s.intensity > 0.8 ? 1 : 0)
        var out: [FormSection] = (0..<n).map { FormSection(letter: letters[$0], level: max(0, min(3, levels[$0] + shift))) }
        if n >= 3 { out[n - 1].letter = "A" }
        // Short pieces still get a peak.
        if n <= 3, let m = out.indices.dropFirst().first { out[m].level = max(out[m].level, min(3, 2 + max(0, shift))) }
        _ = rng.next()
        return out
    }

    // MARK: Harmony

    static func templates(_ style: Style) -> [[Int]] {
        switch style {
        case .baroque:    return [[0, 3, 6, 2, 5, 1, 4, 0], [0, 4, 5, 2, 3, 0, 3, 4], [0, 5, 1, 4, 0, 5, 1, 4], [0, 3, 1, 4, 2, 5, 4, 0], [0, 6, 0, 3, 1, 4, 4, 0]]
        case .classical:  return [[0, 3, 4, 0], [0, 1, 4, 0], [0, 5, 1, 4], [0, 3, 1, 4], [0, 4, 4, 0], [0, 5, 3, 4]]
        case .romantic:   return [[0, 5, 3, 4], [0, 2, 3, 4], [5, 3, 0, 4], [0, 3, 3, 4], [0, 5, 1, 4], [0, 4, 5, 2]]
        case .film:       return [[0, 5, 2, 6], [0, 6, 5, 6], [0, 2, 6, 3], [5, 3, 0, 6], [0, 3, 5, 4], [0, 5, 3, 3]]
        case .minimalist: return [[0, 5, 2, 6], [0, 3, 5, 4], [5, 3, 0, 4], [0, 4, 5, 3], [0, 0, 5, 5]]
        }
    }

    static func chordsPerBar(_ style: Style, bpb: Int) -> Int {
        switch style {
        case .baroque: return bpb == 3 ? 1 : 2
        default: return 1
        }
    }

    static func makeHarmony(_ s: Settings, bars: Int, bpb: Int, letter: String, final: Bool, rng: inout RNG) -> [ChordSlot] {
        let perBar = chordsPerBar(s.style, bpb: bpb)
        let per4 = 4 * perBar
        var degrees: [Int] = []
        let t = templates(s.style).map { tpl -> [Int] in
            // Fit an 8-chord template to 1 chord per bar (and back) when needed.
            if tpl.count == per4 { return tpl }
            if tpl.count > per4 { return stride(from: 0, to: tpl.count, by: tpl.count / per4).map { tpl[$0] } }
            return tpl.flatMap { Array(repeating: $0, count: per4 / tpl.count) }
        }
        // B and C sections start away from home for contrast.
        let pool = letter == "A" ? t : t.map { tpl in tpl.first == 0 ? Array([5] + tpl.dropFirst()) : tpl }
        let phrases = bars / 4
        for p in 0..<phrases {
            var d = rng.pick(pool)
            let lastPhrase = p == phrases - 1
            let cadential = s.style == .baroque || s.style == .classical || s.style == .romantic
            if cadential {
                if lastPhrase && final { d[d.count - 2] = 4; d[d.count - 1] = 0 }
                else if !lastPhrase || !final { d[d.count - 1] = 4 }       // half cadence
            } else if lastPhrase && final {
                d[d.count - 1] = 0
            }
            degrees += d
        }
        let lens: [Double] = perBar == 1 ? [Double(bpb)] : (bpb == 3 ? [2, 1] : [Double(bpb) / 2, Double(bpb) / 2])
        var slots: [ChordSlot] = []
        var beat = 0.0
        for (i, deg) in degrees.enumerated() {
            var c = Chord(deg)
            switch s.style {
            case .baroque: c.seventh = (deg == 4 && rng.chance(0.5)) || (deg == 1 && rng.chance(0.3))
            case .romantic: c.seventh = (deg == 4 && rng.chance(0.6)) || (deg == 1 && rng.chance(0.5)) || (deg == 5 && rng.chance(0.2))
                if (s.mode == .major || s.mode == .lydian || s.mode == .mixolydian) && deg == 3 && rng.chance(0.4) { c.borrowed = true }
            case .classical: c.seventh = deg == 4 && i % (per4) == per4 - 2 && rng.chance(0.5)
            case .film, .minimalist: c.seventh = false
            }
            let len = lens[i % lens.count]
            slots.append(ChordSlot(start: beat, length: len, chord: c, tones: tones(c, s)))
            beat += len
        }
        return slots
    }

    static func scaleSteps(_ c: Chord, _ s: Settings) -> [Int] {
        var steps = c.borrowed ? Mode.minor.steps : s.mode.steps
        if s.mode.raisesLeadingTone && !c.borrowed && (c.degree == 4 || c.degree == 6) { steps[6] = 11 }
        return steps
    }

    static func tones(_ c: Chord, _ s: Settings) -> [Int] {
        let steps = scaleSteps(c, s)
        var idx = [c.degree, c.degree + 2, c.degree + 4]
        if c.seventh { idx.append(c.degree + 6) }
        return idx.map { (s.tonic + steps[$0 % 7]) % 12 }
    }

    static func localScale(_ slot: ChordSlot, _ s: Settings) -> [Int] {
        scaleSteps(slot.chord, s).map { (s.tonic + $0) % 12 }
    }

    static func slot(at beat: Double, _ slots: [ChordSlot]) -> ChordSlot {
        slots.last(where: { $0.start <= beat + 0.0001 }) ?? slots[0]
    }

    // MARK: Pitch helpers

    /// All MIDI pitches (in range) whose pitch class is in `pcs`, ascending.
    static func pitches(_ pcs: [Int], in r: ClosedRange<Int>) -> [Int] {
        let set = Set(pcs.map { (($0 % 12) + 12) % 12 })
        return r.filter { set.contains($0 % 12) }
    }

    static func nearest(_ p: Int, _ cands: [Int]) -> Int {
        cands.min(by: { abs($0 - p) < abs($1 - p) }) ?? p
    }

    static func fold(_ p: Int, _ r: ClosedRange<Int>) -> Int {
        var p = p
        while p < r.lowerBound { p += 12 }
        while p > r.upperBound { p -= 12 }
        return max(r.lowerBound, min(r.upperBound, p))
    }

    /// Nudge a scale tone so it fits the chord's local scale (raised leading tone, borrowed chords).
    static func adjust(_ p: Int, _ scale: [Int]) -> Int {
        let pc = p % 12
        if scale.contains(pc) { return p }
        if scale.contains((pc + 1) % 12) { return p + 1 }
        if scale.contains((pc + 11) % 12) { return p - 1 }
        return p
    }

    /// Move a pitch by scale steps.
    static func diatonic(_ p: Int, _ steps: Int, _ scale: [Int]) -> Int {
        let all = pitches(scale, in: 0...127)
        guard let i = all.firstIndex(of: nearest(p, all)) else { return p }
        return all[max(0, min(all.count - 1, i + steps))]
    }

    // MARK: Rhythm

    static func palette(_ style: Style, _ c: Double, counter: Bool = false) -> ([Double], [Double]) {
        if counter {
            switch style {
            case .baroque: return ([0.5, 1, 2], [0.6 + c, 1.2, 0.4])
            case .minimalist: return ([1, 2, 4], [1, 1, 0.5])
            default: return ([1, 2, 3, 4], [0.6 + c, 1.2, 0.4, 0.6])
            }
        }
        switch style {
        case .baroque:    return ([0.25, 0.5, 1, 1.5], [0.2 + 1.2 * c, 1.2, 0.5, 0.15])
        case .classical:  return ([0.25, 0.5, 1, 1.5, 2], [0.05 + 0.4 * c, 0.6 + 0.6 * c, 1.1, 0.35, 0.3])
        case .romantic:   return ([0.5, 1, 1.5, 2, 3], [0.3 + 0.6 * c, 1.0, 0.5, 0.6, 0.3])
        case .film:       return ([0.5, 1, 1.5, 2, 3, 4], [0.1 + 0.5 * c, 0.9, 0.4, 0.8, 0.3, 0.3])
        case .minimalist: return ([0.5, 1, 2], [0.8 + c, 0.8, 0.3])
        }
    }

    /// Note lengths filling `beats`, keeping long notes on the beat.
    static func rhythm(_ beats: Double, _ pal: ([Double], [Double]), rng: inout RNG) -> [Double] {
        var out: [Double] = []
        var pos = 0.0
        while pos < beats - 0.001 {
            let left = beats - pos
            let frac = pos - pos.rounded(.down)
            var w = pal.1
            for (i, d) in pal.0.enumerated() {
                if d > left + 0.001 { w[i] = 0 }
                // Off the beat: only short values that get back onto it.
                if frac > 0.001 && d >= 1 { w[i] = 0 }
                if frac > 0.001 && abs(frac - 0.5) < 0.01 && d == 0.25 { w[i] *= 0.5 }
            }
            var d: Double
            if w.reduce(0, +) <= 0 { d = min(left, frac > 0.001 ? (1 - frac) : left) }
            else { d = pal.0[rng.weighted(w)] }
            // Keep 0.25 in pairs so the line returns to the 8th grid.
            if d == 0.25 && abs((pos / 0.5) - (pos / 0.5).rounded()) < 0.001 && left >= 0.5 && rng.chance(0.7) {
                out += [0.25, 0.25]; pos += 0.5; continue
            }
            out.append(d); pos += d
        }
        return out
    }

    // MARK: Themes

    static func makeTheme(_ s: Settings, slots: [ChordSlot], bars P: Int, bpb: Int, final: Bool, rng: inout RNG) -> [Note] {
        let B = Double(bpb)
        let pal = palette(s.style, s.complexity)
        let reg = 60...86
        let global = s.mode.steps.map { (s.tonic + $0) % 12 }
        let scaleP = pitches(global, in: reg)
        var idx = scaleP.firstIndex(of: nearest(70, pitches(slots[0].tones, in: reg).isEmpty ? scaleP : pitches(slots[0].tones, in: reg))) ?? scaleP.count / 2

        func stepChoice() -> Int {
            switch s.style {
            case .baroque:    return [1, -1, 1, -1, 2, -2, 1, -1, 3, -3][rng.int(10)]
            case .classical:  return [1, -1, 1, -1, 2, -2, 0, 4, -1, 1][rng.int(10)]
            case .romantic:   return [1, -1, -1, 2, -2, 3, 4, -1, 5, -1][rng.int(10)]
            case .film:       return [1, -1, 2, -2, 4, -1, 0, 1, 3, -3][rng.int(10)]
            case .minimalist: return [2, -2, 1, -1, 0, 2, -2, 4, -4, 1][rng.int(10)]
            }
        }

        struct Motif { var rhythm: [Double]; var steps: [Int] }
        func newMotif() -> Motif {
            let r = rhythm(B, pal, rng: &rng)
            return Motif(rhythm: r, steps: r.indices.map { _ in stepChoice() })
        }
        let a = newMotif()
        var b = newMotif()
        if rng.chance(0.4) { b.rhythm = a.rhythm; b.steps = a.rhythm.indices.map { _ in stepChoice() } }

        var notes: [Note] = []
        var lastDir = 1

        func place(_ m: Motif, bar: Int, snapFirst: Bool, transpose: Int = 0) {
            var t = Double(bar) * B
            for (k, d) in m.rhythm.enumerated() {
                var st = (k == 0 ? transpose : m.steps[k])
                if k == 0 && !snapFirst { st = m.steps[0] }
                var ni = idx + st
                // Stay in a singable span; turn around at the edges.
                if ni < 4 || ni > scaleP.count - 5 { ni = idx - st; lastDir = -lastDir }
                ni = max(0, min(scaleP.count - 1, ni))
                if st != 0 { lastDir = st > 0 ? 1 : -1 }
                var p = scaleP[ni]
                let sl = slot(at: t, slots)
                let strong = abs(t - sl.start) < 0.001 || (abs(t - t.rounded()) < 0.001 && d >= 1)
                if strong || (k == 0 && snapFirst) {
                    p = nearest(p, pitches(sl.tones, in: reg))
                    ni = scaleP.firstIndex(of: nearest(p, scaleP)) ?? ni
                }
                p = adjust(p, localScale(sl, s))
                idx = ni
                notes.append(Note(start: t, length: d, pitch: p, velocity: 0))
                t += d
            }
        }

        func cadence(bar: Int, home: Bool) {
            let t0 = Double(bar) * B
            // A short pickup, then a long note on a chord tone (the tonic at a full close).
            let pickup = rhythm(B / 2, pal, rng: &rng)
            var t = t0
            for d in pickup {
                let st = [1, -1, -1, 1, -2][rng.int(5)]
                idx = max(4, min(scaleP.count - 5, idx + st))
                let sl = slot(at: t, slots)
                var p = scaleP[idx]
                if abs(t - sl.start) < 0.001 {
                    p = nearest(p, pitches(sl.tones, in: reg))
                    idx = scaleP.firstIndex(of: nearest(p, scaleP)) ?? idx
                }
                notes.append(Note(start: t, length: d, pitch: adjust(p, localScale(sl, s)), velocity: 0))
                t += d
            }
            let sl = slot(at: t0 + B - 0.01, slots)
            let target = home ? [s.tonic] : sl.tones
            let p = nearest(scaleP[idx], pitches(target, in: reg))
            idx = scaleP.firstIndex(of: nearest(p, scaleP)) ?? idx
            notes.append(Note(start: t, length: t0 + B - t, pitch: p, velocity: 0))
        }

        for bar in 0..<P {
            let inPhrase = bar % 4
            let lastOfPhrase = inPhrase == 3
            if lastOfPhrase {
                let isEnd = bar == P - 1
                cadence(bar: bar, home: isEnd && (final || s.style == .classical || s.style == .baroque))
                continue
            }
            switch inPhrase {
            case 0: place(a, bar: bar, snapFirst: true)
            case 1:
                // Sequence: same shape, restarted on the new chord.
                var m = a
                if rng.chance(0.3) { m.steps[m.steps.count - 1] = stepChoice() }
                place(m, bar: bar, snapFirst: true, transpose: rng.pick([-1, 1, 2, -2]))
            default:
                if rng.chance(0.35) {
                    // Fragment of the opening idea, repeated.
                    let half = Motif(rhythm: Array(a.rhythm.prefix(max(1, a.rhythm.count / 2))), steps: Array(a.steps.prefix(max(1, a.steps.count / 2))))
                    let fill = rhythm(B - half.rhythm.reduce(0, +), pal, rng: &rng)
                    place(Motif(rhythm: half.rhythm + fill, steps: half.steps + fill.map { _ in stepChoice() }), bar: bar, snapFirst: true)
                } else {
                    place(b, bar: bar, snapFirst: true)
                }
            }
        }

        // Phrase shape: louder toward the third bar, softer at the close, accents on downbeats.
        for i in notes.indices {
            let t = notes[i].start
            let inBar = t.truncatingRemainder(dividingBy: B)
            let barInPhrase = Int(t / B) % 4
            let arc = [0, 6, 10, 2][barInPhrase]
            let accent = inBar < 0.001 ? 8 : (abs(inBar - inBar.rounded()) < 0.001 ? 3 : 0)
            notes[i].velocity = 74 + arc + accent
        }
        return notes
    }

    // MARK: Orchestration

    static func orchestrate(_ s: Settings, level: Int, index: Int, count: Int, prevOwner: PartID?, rng: inout RNG) -> [PartID: Role] {
        let fam = s.ensemble.families
        func has(_ p: PartID) -> Bool { fam.contains(p.family) }
        var roles: [PartID: Role] = [:]
        for p in PartID.allCases { roles[p] = .rest }

        // Who carries the tune.
        var w: [(PartID, Double)]
        switch s.style {
        case .baroque:    w = [(.stringsLead, 3), (.windsLead, 2), (.pianoMelody, 2), (.brassLead, level >= 3 ? 1 : 0.1)]
        case .classical:  w = [(.pianoMelody, 3), (.stringsLead, 2.2), (.windsLead, 1.8), (.brassLead, 0.2)]
        case .romantic:   w = [(.pianoMelody, 3), (.stringsLead, 3), (.windsLead, 1), (.brassLead, level >= 3 ? 2 : 0.1)]
        case .film:       w = [(.stringsLead, 3), (.brassLead, level >= 3 ? 4 : 0.4), (.windsLead, level <= 1 ? 2 : 0.5), (.pianoMelody, level <= 1 ? 2.5 : 0.4)]
        case .minimalist: w = [(.pianoMelody, 3), (.windsLead, 2), (.stringsLead, 2), (.brassLead, 0.2)]
        }
        w = w.filter { has($0.0) }.map { ($0.0, $0.1 * ($0.0 == prevOwner && index > 0 ? 0.45 : 1)) }
        var owner: PartID? = w.isEmpty ? nil : w[rng.weighted(w.map { $0.1 })].0
        // Quiet openings in film / minimal music are just the pattern.
        if level == 0 && (s.style == .minimalist || (s.style == .film && rng.chance(0.5))) { owner = nil }
        if index == 0, has(.pianoMelody), s.ensemble == .piano { owner = .pianoMelody }
        if let o = owner { roles[o] = .melody }

        // Bass.
        let pianoBassFirst = s.style == .classical || s.style == .romantic || owner == .pianoMelody || level <= 1
        if has(.pianoBass) && (pianoBassFirst || !has(.stringsBass)) { roles[.pianoBass] = .bass }
        if has(.stringsBass) && (roles[.pianoBass] != .bass || level >= 2) { roles[.stringsBass] = .bass }
        if has(.brassBass) {
            if level >= 3 { roles[.brassBass] = s.style == .film ? .pedal : .bass }
            else if level == 2 && s.style == .film { roles[.brassBass] = .pedal }
        }
        if has(.windsBass) && level >= 2 {
            roles[.windsBass] = (s.style == .baroque || s.style == .classical) ? .counter : .pad
        }

        // Accompaniment.
        if has(.pianoAccomp) { roles[.pianoAccomp] = .accomp }
        if has(.pianoMelody) && owner != .pianoMelody {
            if owner == nil { roles[.pianoMelody] = s.style == .minimalist ? .ostinato : .rest }
            else if level >= 3 || (level >= 2 && s.style == .romantic) { roles[.pianoMelody] = .double }
            else if level >= 2 && s.style == .baroque { roles[.pianoMelody] = .counter }
        }

        // The other lead voices.
        var counters = roles.values.filter { $0 == .counter }.count
        func give(_ p: PartID, _ r: Role) {
            guard has(p), roles[p] == .rest else { return }
            if r == .counter { if counters >= 2 { roles[p] = .pad; return }; counters += 1 }
            roles[p] = r
        }
        if owner != .stringsLead && level >= 1 {
            switch s.style {
            case .film, .minimalist: give(.stringsLead, .ostinato)
            case .baroque: give(.stringsLead, .counter)
            case .classical, .romantic: give(.stringsLead, level >= 2 && rng.chance(0.5) ? .counter : .pad)
            }
        }
        if owner != .windsLead {
            if level >= 3 { give(.windsLead, .double) }
            else if level == 2 { give(.windsLead, rng.chance(0.55) ? .counter : .double) }
            else if level == 1 && rng.chance(s.style == .baroque ? 0.5 : 0.25) { give(.windsLead, .counter) }
            else if level == 0 && s.style == .minimalist { give(.windsLead, .ostinato) }
        }
        if owner != .brassLead {
            if level >= 3 { give(.brassLead, s.style == .film && rng.chance(0.5) ? .double : .pad) }
            else if level == 2 && (s.style == .film || s.style == .romantic) { give(.brassLead, .pad) }
        }
        // Film and minimal openings: a held pedal underneath.
        if level == 0 && s.style == .film && has(.stringsBass) { roles[.stringsBass] = .pedal }
        return roles
    }

    // MARK: Realising a role

    static func realize(_ role: Role, part: PartID, s: Settings, section sec: Section, slots: [ChordSlot],
                        theme: [Note], bpb: Int, rng: inout RNG) -> [Note] {
        let r = part.range
        let lvl = sec.level
        let dyn = (lvl - 1) * 7 + Int((s.intensity - 0.5) * 16)
        let secStart = Double(sec.startBar * bpb)
        let secEnd = secStart + Double(sec.bars * bpb)
        let global = s.mode.steps.map { (s.tonic + $0) % 12 }

        func vel(_ v: Int) -> Int { max(20, min(124, v + dyn)) }
        func fitTheme(_ notes: [Note], center: Int) -> [Note] {
            guard !notes.isEmpty else { return [] }
            let sorted = notes.map { $0.pitch }.sorted()
            let med = sorted[sorted.count / 2]
            let shift = Int((Double(center - med) / 12).rounded()) * 12
            return notes.map { var n = $0; n.pitch = fold(n.pitch + shift, r); return n }
        }
        let center = (r.lowerBound + r.upperBound) / 2 + (part.isLead ? 3 : 0)

        switch role {
        case .rest:
            return []

        case .melody:
            var out = fitTheme(theme, center: center).map { n -> Note in
                var n = n; n.velocity = vel(n.velocity + (part == .brassLead ? 4 : 0)); return n
            }
            if lvl >= 3 && part == .stringsLead {
                out += out.compactMap { n in r.contains(n.pitch - 12) ? Note(start: n.start, length: n.length, pitch: n.pitch - 12, velocity: n.velocity - 6) : nil }
            }
            return out

        case .double:
            let third = (s.style == .classical || s.style == .romantic) && rng.chance(0.5) && part != .windsLead
            var base = fitTheme(theme, center: center + (part == .windsLead ? 6 : -4))
            if third {
                base = base.map { n in
                    var n = n
                    let sl = slot(at: n.start, slots)
                    n.pitch = fold(adjust(diatonic(n.pitch, -2, global), localScale(sl, s)), r)
                    return n
                }
            }
            return base.map { var n = $0; n.velocity = vel(n.velocity - 10); return n }

        case .counter:
            let pal = palette(s.style, s.complexity, counter: true)
            let lo = r.lowerBound + 3, hi = r.upperBound - 5
            var out: [Note] = []
            var prev: Int? = nil
            var bar = 0
            while bar < sec.bars {
                let t0 = secStart + Double(bar * bpb)
                var t = t0
                for d in rhythm(Double(bpb), pal, rng: &rng) {
                    let sl = slot(at: t, slots)
                    let m = theme.last(where: { $0.start <= t + 0.001 && $0.start + $0.length > t })?.pitch
                    let mNext = theme.first(where: { $0.start > t + 0.001 })?.pitch
                    let strong = abs(t - sl.start) < 0.001
                    let pool = strong ? pitches(sl.tones, in: lo...hi) : pitches(localScale(sl, s), in: lo...hi)
                    var best = pool.first ?? lo, bestScore = -1e9
                    for c in pool {
                        var sc = 0.0
                        if let p = prev { sc -= Double(abs(c - p)) * 0.6; if c == p { sc -= 1.5 } }
                        if let m {
                            let iv = ((m - c) % 12 + 12) % 12
                            if [3, 4, 8, 9].contains(iv) { sc += 4 }
                            if iv == 0 || iv == 7 { sc -= 4 }
                            if iv == 1 || iv == 2 || iv == 11 || iv == 10 { sc -= 2 }
                            if let p = prev, let mn = mNext { if (c - p) * (mn - m) < 0 { sc += 2 } }   // contrary motion
                        }
                        if !strong && !sl.tones.contains(c % 12) { sc -= 1 }
                        sc += rng.unit() * 1.5
                        if sc > bestScore { bestScore = sc; best = c }
                    }
                    out.append(Note(start: t, length: d * 0.98, pitch: best, velocity: vel(64 + (strong ? 6 : 0))))
                    prev = best
                    t += d
                }
                bar += 1
            }
            return out

        case .pad:
            var out: [Note] = []
            let n = part.isBass ? 2 : (part.isLead ? 3 : 4)
            let lo = part.isLead ? max(r.lowerBound, center - 9) : r.lowerBound + 5
            var voicing: [Int] = []
            for sl in slots {
                let cand = pitches(sl.tones, in: lo...r.upperBound)
                if voicing.isEmpty {
                    var v: [Int] = []
                    var p = nearest(lo + 5, pitches([sl.tones[0]], in: lo...r.upperBound))
                    v.append(p)
                    for _ in 1..<n { p = cand.first(where: { $0 > p }) ?? p; v.append(p) }
                    voicing = v
                } else {
                    // Smooth voice leading: each voice to the nearest chord tone, then make sure the chord is complete.
                    var v = voicing.map { nearest($0, cand) }
                    let missing = sl.tones.prefix(3).filter { t in !v.contains(where: { $0 % 12 == t }) }
                    for t in missing {
                        let counts = Dictionary(grouping: v, by: { $0 % 12 })
                        if let dupIdx = v.indices.last(where: { (counts[v[$0] % 12]?.count ?? 0) > 1 }) {
                            v[dupIdx] = nearest(v[dupIdx], pitches([t], in: lo...r.upperBound))
                        }
                    }
                    voicing = v.sorted()
                }
                let accent = abs(sl.start.truncatingRemainder(dividingBy: Double(bpb))) < 0.001 ? 4 : 0
                for p in unique(voicing) {
                    out.append(Note(start: sl.start, length: sl.length - 0.04, pitch: p, velocity: vel(56 + accent)))
                }
            }
            return out

        case .accomp, .ostinato:
            var out: [Note] = []
            let lo = role == .ostinato ? max(r.lowerBound, center - 7) : r.lowerBound
            var prevV: [Int] = []
            let c = s.complexity
            // Pattern (indices into the voicing), note value and how long each note rings.
            var pat: [Int], u: Double, ring: Double
            switch (s.style, role) {
            case (.classical, .accomp): pat = [0, 2, 1, 2]; u = c > 0.65 ? 0.25 : 0.5; ring = 0.9
            case (.baroque, .accomp):   pat = rng.pick([[0, 1, 2, 1], [0, 1, 2, 3, 2, 1], [0, 2, 1, 2]]); u = c > 0.55 ? 0.25 : 0.5; ring = 0.85
            case (.romantic, .accomp):  pat = bpb == 3 ? [-1] : [0, 1, 2, 3, 4, 3, 2, 1]; u = bpb == 3 ? 1 : (c > 0.6 ? 1.0 / 3 : 0.5); ring = 2.2
            case (.film, .accomp):      pat = rng.pick([[0, 1, 2, 1], [0, 2, 3, 2], [0, 1, 3, 2]]); u = 0.5; ring = 1.6
            case (.minimalist, .accomp): pat = rng.pick([[0, 1, 2], [0, 2, 1, 3, 2], [0, 1, 2, 3]]); u = 0.5; ring = 1.0
            case (.film, _):            pat = rng.pick([[0, 0, 1, 0], [0, 1, 2, 1], [0, 2, 1, 2]]); u = c > 0.45 ? 0.25 : 0.5; ring = 0.55
            case (.minimalist, _):      pat = rng.pick([[0, 1, 2, 1, 0, 1], [0, 2, 1], [0, 1, 2, 3]]); u = 0.5; ring = 0.8
            default:                    pat = [0, 1, 2, 1]; u = 0.5; ring = 0.6
            }
            var step = 0
            for sl in slots {
                // Voicing: close position, wide (romantic arpeggio) or root-fifth-octave (ostinato).
                var v: [Int]
                let cand = pitches(sl.tones, in: lo...r.upperBound)
                let rootP = nearest(prevV.first ?? (lo + 7), pitches([sl.tones[0]], in: lo...(lo + 14)))
                if s.style == .romantic && role == .accomp && bpb != 3 {
                    let fifth = sl.tones.count > 2 ? sl.tones[2] : sl.tones[0]
                    v = [rootP, nearest(rootP + 7, pitches([fifth], in: r)), rootP + 12,
                         nearest(rootP + 16, pitches([sl.tones[1]], in: r)), nearest(rootP + 19, pitches([fifth], in: r))]
                } else {
                    v = [rootP] + Array(cand.filter { $0 > rootP }.prefix(3))
                }
                v = v.map { fold($0, r) }
                prevV = v
                if pat == [-1] {
                    // Waltz: chords on beats 2 and 3 of each bar.
                    var t = sl.start + 1
                    while t < sl.start + sl.length - 0.001 {
                        for p in unique(Array(v.dropFirst())) { out.append(Note(start: t, length: 0.8, pitch: p, velocity: vel(52))) }
                        t += 1
                    }
                    continue
                }
                var t = sl.start
                while t < sl.start + sl.length - 0.001 {
                    let k = pat[step % pat.count]
                    let p = v[min(v.count - 1, max(0, k))]
                    let onBeat = abs(t - t.rounded()) < 0.001
                    let len = min(u * ring, sl.start + sl.length - t)
                    out.append(Note(start: t, length: max(0.05, len), pitch: p, velocity: vel((role == .ostinato ? 58 : 54) + (onBeat ? 6 : 0))))
                    step += 1
                    t += u
                }
                if s.style != .minimalist { step = 0 }      // minimal patterns keep rolling across chords
            }
            return out

        case .bass:
            var out: [Note] = []
            let anchor = r.lowerBound + 9
            var prevRoot: Int? = nil
            let c = s.complexity
            for (si, sl) in slots.enumerated() {
                let root = nearest(prevRoot ?? anchor, pitches([sl.tones[0]], in: r.lowerBound...(r.lowerBound + 19)))
                prevRoot = root
                let fifth = nearest(root + 7, pitches([sl.tones.count > 2 ? sl.tones[2] : sl.tones[0]], in: r))
                let next = si + 1 < slots.count ? slots[si + 1] : nil
                let nextRoot = next.map { nearest(root, pitches([$0.tones[0]], in: r.lowerBound...(r.lowerBound + 19))) } ?? root
                let end = sl.start + sl.length
                func add(_ t: Double, _ len: Double, _ p: Int, _ v: Int) {
                    guard t < end - 0.001 else { return }
                    out.append(Note(start: t, length: min(len, end - t) * 0.95, pitch: fold(p, r), velocity: vel(v)))
                }
                switch s.style {
                case .baroque:
                    let u = c > 0.35 ? 0.5 : 1.0
                    let n = Int((sl.length / u).rounded())
                    var p = root
                    let scale = pitches(localScale(sl, s), in: r)
                    for i in 0..<n {
                        add(sl.start + Double(i) * u, u, p, i == 0 ? 76 : 66)
                        let remaining = n - i - 1
                        if remaining <= 0 { break }
                        let dist = nextRoot - p
                        if remaining == 1 && abs(dist) > 0 {
                            // Approach the next root by step.
                            p = nearest(nextRoot + (dist > 0 ? -1 : 1) * 2, scale)
                        } else if rng.chance(0.3) {
                            p = rng.chance(0.5) ? nearest(p + 12, pitches([sl.tones[0]], in: r)) : fifth
                        } else {
                            let dir = dist == 0 ? (rng.chance(0.5) ? 1 : -1) : (dist > 0 ? 1 : -1)
                            if let j = scale.firstIndex(of: nearest(p, scale)) { p = scale[max(0, min(scale.count - 1, j + dir))] }
                        }
                    }
                case .classical:
                    if c < 0.35 { add(sl.start, sl.length, root, 74) }
                    else {
                        var t = sl.start; var k = 0
                        let u = c > 0.7 ? 1.0 : 2.0
                        while t < end - 0.001 { add(t, u, k % 2 == 0 ? root : (u == 1 ? root : fifth), k == 0 ? 76 : 66); t += u; k += 1 }
                    }
                case .romantic:
                    add(sl.start, sl.length, root, 76)
                    if bpb == 4 && c > 0.5 { add(sl.start + 2, 2, root + 12 <= r.upperBound ? root + 12 : fifth, 62) }
                    if let nr = next.map({ _ in nextRoot }), rng.chance(0.3), sl.length >= 2 {
                        add(end - 0.5, 0.5, nr + (nr > root ? -1 : 1), 58)      // chromatic approach
                    }
                case .film:
                    if lvl >= 2 {
                        let u = 0.5
                        var t = sl.start; var k = 0
                        let shape = [0, 0, 12, 0, 0, 0, 12, 0]
                        while t < end - 0.001 {
                            let p = root + shape[k % 8]
                            add(t, u * 0.9, r.contains(p) ? p : root, k % 4 == 0 ? 80 : 64); t += u; k += 1
                        }
                    } else { add(sl.start, sl.length, root, 66) }
                case .minimalist:
                    let alt = Int(sl.start / Double(bpb)) % 2 == 1
                    var t = sl.start; var k = 0
                    while t < end - 0.001 { add(t, 0.45, alt && k % 2 == 1 ? fifth : root, k % 2 == 0 ? 70 : 58); t += 0.5; k += 1 }
                }
            }
            return out

        case .pedal:
            var out: [Note] = []
            let tonic = pitches([s.tonic], in: r).first ?? r.lowerBound
            var t = secStart
            let span = Double(bpb * 2)
            while t < secEnd - 0.001 {
                out.append(Note(start: t, length: min(span, secEnd - t) - 0.05, pitch: tonic, velocity: vel(58)))
                t += span
            }
            return out
        }
    }

    // MARK: Clean-up

    /// Distinct values, in order (Sets iterate in a random order, which would make pieces differ run to run).
    static func unique(_ a: [Int]) -> [Int] {
        var seen = Set<Int>(); return a.filter { seen.insert($0).inserted }
    }

    /// Sorted, inside the piece, and no overlapping notes of the same pitch (they would cut each other off).
    static func tidy(_ notes: [Note], end: Double) -> [Note] {
        var out = notes.filter { $0.start < end - 0.001 && $0.length > 0.01 }.sorted { $0.start != $1.start ? $0.start < $1.start : $0.pitch < $1.pitch }
        var lastIndex: [Int: Int] = [:]
        for i in out.indices {
            out[i].pitch = max(0, min(127, out[i].pitch))
            if out[i].start + out[i].length > end { out[i].length = end - out[i].start - 0.001 }
            if let j = lastIndex[out[i].pitch] {
                if abs(out[j].start - out[i].start) < 0.001 { out[i].length = -1; continue }
                if out[j].start + out[j].length > out[i].start - 0.01 { out[j].length = max(0.02, out[i].start - out[j].start - 0.02) }
            }
            lastIndex[out[i].pitch] = i
        }
        return out.filter { $0.length > 0 }
    }
}
