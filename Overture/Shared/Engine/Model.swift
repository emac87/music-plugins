import Foundation

// MARK: - Random numbers (deterministic per seed)

public struct RNG {
    private var state: UInt64
    public init(_ seed: UInt64) { state = seed &+ 0x9E3779B97F4A7C15 }
    public mutating func next() -> UInt64 {
        state &+= 0x9E3779B97F4A7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58476D1CE4E5B9
        z = (z ^ (z >> 27)) &* 0x94D049BB133111EB
        return z ^ (z >> 31)
    }
    /// 0 ..< 1
    public mutating func unit() -> Double { Double(next() >> 11) / Double(1 << 53) }
    public mutating func int(_ n: Int) -> Int { n <= 1 ? 0 : Int(next() % UInt64(n)) }
    public mutating func chance(_ p: Double) -> Bool { unit() < p }
    public mutating func pick<T>(_ a: [T]) -> T { a[int(a.count)] }
    /// Pick an index by weight.
    public mutating func weighted(_ w: [Double]) -> Int {
        let total = w.reduce(0, +)
        guard total > 0 else { return int(w.count) }
        var r = unit() * total
        for (i, x) in w.enumerated() { r -= x; if r < 0 { return i } }
        return w.count - 1
    }
    public static func seed() -> UInt64 { UInt64.random(in: 1...(UInt64.max / 2)) }
}

// MARK: - Parts

public enum Family: String, Codable, CaseIterable {
    case piano, strings, brass, winds
    public var title: String {
        switch self { case .piano: return "Piano"; case .strings: return "Strings"; case .brass: return "Brass"; case .winds: return "Woodwinds" }
    }
}

public enum PartID: String, Codable, CaseIterable, Identifiable {
    case pianoMelody, pianoAccomp, pianoBass
    case stringsLead, stringsBass
    case brassLead, brassBass
    case windsLead, windsBass

    public var id: String { rawValue }

    public var family: Family {
        switch self {
        case .pianoMelody, .pianoAccomp, .pianoBass: return .piano
        case .stringsLead, .stringsBass: return .strings
        case .brassLead, .brassBass: return .brass
        case .windsLead, .windsBass: return .winds
        }
    }

    public var shortName: String {
        switch self {
        case .pianoMelody: return "Melody"
        case .pianoAccomp: return "Accomp"
        case .pianoBass, .stringsBass, .brassBass, .windsBass: return "Bass"
        case .stringsLead, .brassLead, .windsLead: return "Lead"
        }
    }

    public var title: String { "\(family.title) \(shortName)" }

    public var isBass: Bool { self == .pianoBass || self == .stringsBass || self == .brassBass || self == .windsBass }
    public var isLead: Bool { self == .pianoMelody || self == .stringsLead || self == .brassLead || self == .windsLead }

    /// Comfortable playing range (MIDI notes).
    public var range: ClosedRange<Int> {
        switch self {
        case .pianoMelody: return 60...88
        case .pianoAccomp: return 48...76
        case .pianoBass: return 28...55
        case .stringsLead: return 55...91
        case .stringsBass: return 28...57
        case .brassLead: return 53...79
        case .brassBass: return 33...58
        case .windsLead: return 62...93
        case .windsBass: return 36...65
        }
    }

    /// General MIDI program, used for the preview sound and written into exported MIDI files.
    public var gmProgram: UInt8 {
        switch self {
        case .pianoMelody, .pianoAccomp, .pianoBass: return 0     // Acoustic Grand
        case .stringsLead: return 48                              // String Ensemble 1
        case .stringsBass: return 42                              // Cello
        case .brassLead: return 60                                // French Horn
        case .brassBass: return 57                                // Trombone
        case .windsLead: return 73                                // Flute
        case .windsBass: return 70                                // Bassoon
        }
    }

    public var defaultChannel: Int { (PartID.allCases.firstIndex(of: self) ?? 0) + 1 }
    public var index: Int { PartID.allCases.firstIndex(of: self) ?? 0 }
}

/// What a part does in one section of the piece.
public enum Role: String, Codable, CaseIterable {
    case rest, melody, counter, double, pad, accomp, ostinato, bass, pedal
    public var title: String {
        switch self {
        case .rest: return "Rest"; case .melody: return "Melody"; case .counter: return "Counter"
        case .double: return "Doubling"; case .pad: return "Chords"; case .accomp: return "Accomp"
        case .ostinato: return "Ostinato"; case .bass: return "Bass"; case .pedal: return "Pedal"
        }
    }
    public var short: String {
        switch self {
        case .rest: return ""; case .melody: return "MEL"; case .counter: return "CTR"
        case .double: return "DBL"; case .pad: return "CHD"; case .accomp: return "ACC"
        case .ostinato: return "OST"; case .bass: return "BAS"; case .pedal: return "PED"
        }
    }
}

// MARK: - Styles, modes, ensembles

public enum Style: String, Codable, CaseIterable, Identifiable {
    case baroque, classical, romantic, film, minimalist
    public var id: String { rawValue }
    public var title: String {
        switch self {
        case .baroque: return "Baroque"; case .classical: return "Classical"; case .romantic: return "Romantic"
        case .film: return "Film / Epic"; case .minimalist: return "Minimalist"
        }
    }
    public var blurb: String {
        switch self {
        case .baroque: return "Bach & Vivaldi: running lines, walking bass, counterpoint"
        case .classical: return "Mozart & Haydn: clear tunes, Alberti bass, tidy cadences"
        case .romantic: return "Chopin & Tchaikovsky: singing lines, rich chords, big swells"
        case .film: return "Cinematic: ostinatos, pedal tones, layers building to a climax"
        case .minimalist: return "Glass & Einaudi: repeating patterns that shift and add up"
        }
    }
    public var tempoHint: Double {
        switch self { case .baroque: return 104; case .classical: return 116; case .romantic: return 76; case .film: return 92; case .minimalist: return 126 }
    }
    public var defaultMode: Mode {
        switch self { case .baroque, .classical: return .major; case .romantic, .film, .minimalist: return .minor }
    }
    public var defaultMeter: Int { self == .romantic ? 3 : 4 }
}

public enum Mode: String, Codable, CaseIterable, Identifiable {
    case major, minor, harmonicMinor, dorian, mixolydian, lydian, phrygian
    public var id: String { rawValue }
    public var title: String {
        switch self {
        case .major: return "Major"; case .minor: return "Minor"; case .harmonicMinor: return "Harmonic minor"
        case .dorian: return "Dorian"; case .mixolydian: return "Mixolydian"; case .lydian: return "Lydian"; case .phrygian: return "Phrygian"
        }
    }
    public var steps: [Int] {
        switch self {
        case .major: return [0, 2, 4, 5, 7, 9, 11]
        case .minor: return [0, 2, 3, 5, 7, 8, 10]
        case .harmonicMinor: return [0, 2, 3, 5, 7, 8, 11]
        case .dorian: return [0, 2, 3, 5, 7, 9, 10]
        case .mixolydian: return [0, 2, 4, 5, 7, 9, 10]
        case .lydian: return [0, 2, 4, 6, 7, 9, 11]
        case .phrygian: return [0, 1, 3, 5, 7, 8, 10]
        }
    }
    /// Minor-type modes get a major V chord (raised leading tone) at cadences.
    public var raisesLeadingTone: Bool { self == .minor || self == .harmonicMinor || self == .dorian }
}

public enum Ensemble: String, Codable, CaseIterable, Identifiable {
    case piano, pianoStrings, chamber, orchestra
    public var id: String { rawValue }
    public var title: String {
        switch self {
        case .piano: return "Solo piano"; case .pianoStrings: return "Piano + strings"
        case .chamber: return "Chamber (no brass)"; case .orchestra: return "Full orchestra"
        }
    }
    public var families: Set<Family> {
        switch self {
        case .piano: return [.piano]
        case .pianoStrings: return [.piano, .strings]
        case .chamber: return [.piano, .strings, .winds]
        case .orchestra: return [.piano, .strings, .brass, .winds]
        }
    }
}

public let noteNames = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]

// MARK: - Settings

public struct PartSettings: Codable, Equatable, Identifiable {
    public var id: PartID
    public var channel: Int
    public var muted = false
    public var solo = false
    public var locked = false
    public var seed: UInt64
    /// Velocity knob 0…1 (0.5 = as written).
    public var level: Double = 0.5
    /// Octave shift −2…+2.
    public var octave: Int = 0

    public init(id: PartID) {
        self.id = id
        channel = id.defaultChannel
        seed = RNG.seed()
    }

    enum CodingKeys: String, CodingKey { case id, channel, muted, solo, locked, seed, level, octave }
    public init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        id = try c.decode(PartID.self, forKey: .id)
        channel = (try? c.decode(Int.self, forKey: .channel)) ?? id.defaultChannel
        muted = (try? c.decode(Bool.self, forKey: .muted)) ?? false
        solo = (try? c.decode(Bool.self, forKey: .solo)) ?? false
        locked = (try? c.decode(Bool.self, forKey: .locked)) ?? false
        seed = (try? c.decode(UInt64.self, forKey: .seed)) ?? RNG.seed()
        level = (try? c.decode(Double.self, forKey: .level)) ?? 0.5
        octave = (try? c.decode(Int.self, forKey: .octave)) ?? 0
    }
}

public struct Settings: Codable, Equatable {
    public var style: Style = .classical
    public var tonic: Int = 0
    public var mode: Mode = .major
    public var beatsPerBar: Int = 4
    public var phraseBars: Int = 4
    public var sectionCount: Int = 4
    public var ensemble: Ensemble = .orchestra
    /// 0…1: how busy the rhythms are.
    public var complexity: Double = 0.5
    /// 0…1: overall loudness / how much of the orchestra joins in.
    public var intensity: Double = 0.6
    public var tempo: Double = 116
    public var harmonySeed: UInt64 = RNG.seed()
    public var themeSeed: UInt64 = RNG.seed()
    public var orchestraSeed: UInt64 = RNG.seed()
    public var parts: [PartSettings] = PartID.allCases.map { PartSettings(id: $0) }

    public init() {}

    enum CodingKeys: String, CodingKey {
        case style, tonic, mode, beatsPerBar, phraseBars, sectionCount, ensemble, complexity, intensity, tempo
        case harmonySeed, themeSeed, orchestraSeed, parts
    }
    public init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        style = (try? c.decode(Style.self, forKey: .style)) ?? .classical
        tonic = (try? c.decode(Int.self, forKey: .tonic)) ?? 0
        mode = (try? c.decode(Mode.self, forKey: .mode)) ?? .major
        beatsPerBar = (try? c.decode(Int.self, forKey: .beatsPerBar)) ?? 4
        phraseBars = (try? c.decode(Int.self, forKey: .phraseBars)) ?? 4
        sectionCount = (try? c.decode(Int.self, forKey: .sectionCount)) ?? 4
        ensemble = (try? c.decode(Ensemble.self, forKey: .ensemble)) ?? .orchestra
        complexity = (try? c.decode(Double.self, forKey: .complexity)) ?? 0.5
        intensity = (try? c.decode(Double.self, forKey: .intensity)) ?? 0.6
        tempo = (try? c.decode(Double.self, forKey: .tempo)) ?? 116
        harmonySeed = (try? c.decode(UInt64.self, forKey: .harmonySeed)) ?? RNG.seed()
        themeSeed = (try? c.decode(UInt64.self, forKey: .themeSeed)) ?? RNG.seed()
        orchestraSeed = (try? c.decode(UInt64.self, forKey: .orchestraSeed)) ?? RNG.seed()
        var p = (try? c.decode([PartSettings].self, forKey: .parts)) ?? []
        for id in PartID.allCases where !p.contains(where: { $0.id == id }) { p.append(PartSettings(id: id)) }
        parts = PartID.allCases.compactMap { id in p.first { $0.id == id } }
    }

    public func part(_ id: PartID) -> PartSettings { parts.first { $0.id == id } ?? PartSettings(id: id) }
    public mutating func edit(_ id: PartID, _ change: (inout PartSettings) -> Void) {
        if let i = parts.firstIndex(where: { $0.id == id }) { change(&parts[i]) }
    }
    public var anySolo: Bool { parts.contains { $0.solo } }
    /// True when this part's notes should be sent.
    public func audible(_ id: PartID) -> Bool {
        let p = part(id)
        if p.muted || !ensemble.families.contains(id.family) { return false }
        return anySolo ? p.solo : true
    }
    public var keyName: String { "\(noteNames[tonic]) \(mode.title.lowercased())" }

    public mutating func applyStyleDefaults() {
        mode = style.defaultMode
        beatsPerBar = style.defaultMeter
        tempo = style.tempoHint
    }
}

// MARK: - The generated piece

public struct Note: Codable, Equatable {
    public var start: Double      // beats from the piece start
    public var length: Double     // beats
    public var pitch: Int
    public var velocity: Int
}

public struct Chord: Codable, Equatable {
    public var degree: Int        // 0…6 in the mode
    public var seventh = false
    /// Built from the parallel minor (romantic colour), e.g. iv in a major key.
    public var borrowed = false
    public init(_ degree: Int, seventh: Bool = false, borrowed: Bool = false) {
        self.degree = degree; self.seventh = seventh; self.borrowed = borrowed
    }
}

public struct ChordSlot: Codable, Equatable {
    public var start: Double
    public var length: Double
    public var chord: Chord
    /// Pitch classes, root first.
    public var tones: [Int]
}

public struct Section: Codable, Equatable {
    public var letter: String
    public var startBar: Int
    public var bars: Int
    /// 0…3
    public var level: Int
    public var roles: [PartID: Role]
}

public struct Piece: Codable, Equatable {
    public var beatsPerBar: Int
    public var bars: Int
    public var sections: [Section] = []
    public var chords: [ChordSlot] = []
    public var notes: [PartID: [Note]] = [:]
    public var lengthBeats: Double { Double(bars * beatsPerBar) }
    public static let empty = Piece(beatsPerBar: 4, bars: 4)
}
