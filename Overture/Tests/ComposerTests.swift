import XCTest

/// Composes many pieces across every style / mode / meter / ensemble and checks they are playable and musical.
final class ComposerTests: XCTestCase {
    func testManyPieces() {
        var report: [String] = []
        var chordToneHits = 0, strongNotes = 0, bassRootHits = 0, bassDownbeats = 0, pieces = 0
        for style in Style.allCases {
            for mode in [Mode.major, .minor, .dorian] {
                for meter in [3, 4] {
                    for phrase in [4, 8] {
                        for ens in Ensemble.allCases {
                            for seed in 0..<3 {
                                var s = Settings()
                                s.style = style; s.mode = mode; s.beatsPerBar = meter; s.phraseBars = phrase; s.ensemble = ens
                                s.tonic = (seed * 5) % 12; s.complexity = [0.2, 0.5, 0.9][seed]; s.sectionCount = 2 + seed * 3
                                var r = RNG(UInt64(seed * 1000 + meter * 10 + phrase) &+ UInt64(style.rawValue.count))
                                s.harmonySeed = r.next(); s.themeSeed = r.next(); s.orchestraSeed = r.next()
                                for i in s.parts.indices { s.parts[i].seed = r.next() }
                                let p = Composer.compose(s)
                                pieces += 1
                                let L = p.lengthBeats
                                XCTAssertEqual(p.sections.count, max(2, min(8, s.sectionCount)))
                                var total = 0
                                for id in PartID.allCases {
                                    let notes = p.notes[id] ?? []
                                    if !ens.families.contains(id.family) { XCTAssertTrue(notes.isEmpty, "\(id) plays outside ensemble") }
                                    total += notes.count
                                    var lastEnd: [Int: Double] = [:]
                                    for n in notes {
                                        XCTAssertTrue(n.start >= 0 && n.start + n.length <= L + 0.001, "\(id) note outside piece")
                                        XCTAssertTrue(id.range.contains(n.pitch), "\(id) pitch \(n.pitch) out of range \(style) \(mode)")
                                        XCTAssertTrue((1...127).contains(n.velocity))
                                        if let e = lastEnd[n.pitch] { XCTAssertTrue(n.start >= e - 0.001, "\(id) overlapping \(n.pitch)") }
                                        lastEnd[n.pitch] = n.start + n.length
                                    }
                                }
                                XCTAssertGreaterThan(total, 0)
                                // Melody: notes starting a chord slot should be chord tones.
                                for sec in p.sections {
                                    guard let owner = sec.roles.first(where: { $0.value == .melody })?.key else { continue }
                                    let a = Double(sec.startBar * p.beatsPerBar), b = a + Double(sec.bars * p.beatsPerBar)
                                    for n in (p.notes[owner] ?? []) where n.start >= a && n.start < b {
                                        guard let sl = p.chords.last(where: { $0.start <= n.start + 0.001 }), abs(sl.start - n.start) < 0.001 else { continue }
                                        strongNotes += 1
                                        if sl.tones.contains(n.pitch % 12) { chordToneHits += 1 }
                                    }
                                    for bid in [PartID.pianoBass, .stringsBass] where sec.roles[bid] == .bass {
                                        for sl in p.chords where sl.start >= a && sl.start < b {
                                            if let n = (p.notes[bid] ?? []).first(where: { abs($0.start - sl.start) < 0.001 }) {
                                                bassDownbeats += 1
                                                if n.pitch % 12 == sl.tones[0] { bassRootHits += 1 }
                                            }
                                        }
                                    }
                                }
                                let ev = EventCompiler.compileAll(p, settings: s)
                                XCTAssertLessThan(ev.count, 65_536)
                                let d = MIDIFileWriter.data(p, settings: s, tempo: s.tempo)
                                XCTAssertEqual(String(bytes: d.prefix(4), encoding: .ascii), "MThd")
                                if seed == 1 && ens == .orchestra && phrase == 4 {
                                    let roles = p.sections.map { sec in sec.letter + ":" + PartID.allCases.compactMap { id in sec.roles[id].flatMap { $0 == .rest ? nil : "\(id.rawValue)=\($0.short)" } }.joined(separator: ",") }
                                    report.append("\(style) \(mode) \(meter)/4 bars=\(p.bars) notes=\(total) events=\(ev.count) | " + roles.joined(separator: " | "))
                                }
                            }
                        }
                    }
                }
            }
        }
        let ct = Double(chordToneHits) / Double(max(1, strongNotes)), br = Double(bassRootHits) / Double(max(1, bassDownbeats))
        report.append("pieces=\(pieces) melody chord-tone rate=\(String(format: "%.2f", ct)) (\(strongNotes)) bass root rate=\(String(format: "%.2f", br)) (\(bassDownbeats))")
        print("OVERTURE_REPORT_BEGIN\n" + report.joined(separator: "\n") + "\nOVERTURE_REPORT_END")
        XCTAssertGreaterThan(ct, 0.85)
        XCTAssertGreaterThan(br, 0.9)
    }

    func testDeterministic() {
        var s = Settings(); s.style = .romantic
        XCTAssertEqual(Composer.compose(s), Composer.compose(s))
    }

    func testStateRoundTrip() {
        let e = OvertureEngine(standalone: true)
        e.setLocked(.stringsLead, true)
        let notes = e.piece.notes[.stringsLead]
        e.newPiece()
        XCTAssertEqual(e.piece.notes[.stringsLead]?.count, notes?.count)
        let d = e.stateData()!
        let e2 = OvertureEngine(standalone: true)
        e2.load(stateData: d)
        XCTAssertEqual(e2.settings, e.settings)
        XCTAssertEqual(e2.piece.notes[.stringsLead], e.piece.notes[.stringsLead])
    }
}
