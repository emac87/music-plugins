import Foundation

// MARK: - Core types

public enum Role: String, Codable, CaseIterable, Identifiable {
    case drums, melody, bass
    public var id: String { rawValue }
    public var title: String {
        switch self {
        case .drums: return "Drums"
        case .melody: return "Melody"
        case .bass: return "Bass"
        }
    }
}

public enum Scale: String, Codable, CaseIterable, Identifiable {
    case major, minor, dorian, phrygian, lydian, mixolydian, locrian
    case harmonicMinor, melodicMinor, phrygianDominant, hungarianMinor, doubleHarmonic
    case minorPentatonic, majorPentatonic, blues, bebopDominant
    case wholeTone, diminished, hirajoshi, inSen, egyptian
    public var id: String { rawValue }
    public var title: String {
        switch self {
        case .major: return "Major"
        case .minor: return "Minor"
        case .dorian: return "Dorian"
        case .phrygian: return "Phrygian"
        case .lydian: return "Lydian"
        case .mixolydian: return "Mixolydian"
        case .locrian: return "Locrian"
        case .harmonicMinor: return "Harmonic Minor"
        case .melodicMinor: return "Melodic Minor"
        case .phrygianDominant: return "Phrygian Dominant"
        case .hungarianMinor: return "Hungarian Minor"
        case .doubleHarmonic: return "Double Harmonic"
        case .minorPentatonic: return "Minor Pent."
        case .majorPentatonic: return "Major Pent."
        case .blues: return "Blues"
        case .bebopDominant: return "Bebop Dominant"
        case .wholeTone: return "Whole Tone"
        case .diminished: return "Diminished"
        case .hirajoshi: return "Hirajoshi"
        case .inSen: return "In Sen"
        case .egyptian: return "Egyptian"
        }
    }
    /// Menu groups.
    public var group: String {
        switch self {
        case .major, .minor, .dorian, .phrygian, .lydian, .mixolydian, .locrian: return "Modes"
        case .harmonicMinor, .melodicMinor, .phrygianDominant, .hungarianMinor, .doubleHarmonic: return "Minor & exotic"
        case .minorPentatonic, .majorPentatonic, .blues, .bebopDominant: return "Pentatonic & blues"
        case .wholeTone, .diminished, .hirajoshi, .inSen, .egyptian: return "Symmetric & world"
        }
    }
    public static let groups = ["Modes", "Minor & exotic", "Pentatonic & blues", "Symmetric & world"]

    /// Semitone offsets from the root.
    public var intervals: [Int] {
        switch self {
        case .major: return [0, 2, 4, 5, 7, 9, 11]
        case .minor: return [0, 2, 3, 5, 7, 8, 10]
        case .dorian: return [0, 2, 3, 5, 7, 9, 10]
        case .phrygian: return [0, 1, 3, 5, 7, 8, 10]
        case .lydian: return [0, 2, 4, 6, 7, 9, 11]
        case .mixolydian: return [0, 2, 4, 5, 7, 9, 10]
        case .locrian: return [0, 1, 3, 5, 6, 8, 10]
        case .harmonicMinor: return [0, 2, 3, 5, 7, 8, 11]
        case .melodicMinor: return [0, 2, 3, 5, 7, 9, 11]
        case .phrygianDominant: return [0, 1, 4, 5, 7, 8, 10]
        case .hungarianMinor: return [0, 2, 3, 6, 7, 8, 11]
        case .doubleHarmonic: return [0, 1, 4, 5, 7, 8, 11]
        case .minorPentatonic: return [0, 3, 5, 7, 10]
        case .majorPentatonic: return [0, 2, 4, 7, 9]
        case .blues: return [0, 3, 5, 6, 7, 10]
        case .bebopDominant: return [0, 2, 4, 5, 7, 9, 10, 11]
        case .wholeTone: return [0, 2, 4, 6, 8, 10]
        case .diminished: return [0, 2, 3, 5, 6, 8, 9, 11]
        case .hirajoshi: return [0, 2, 3, 7, 8]
        case .inSen: return [0, 1, 5, 7, 10]
        case .egyptian: return [0, 2, 5, 7, 10]
        }
    }
    /// Seven-note parent scale used for chords (non-7-note scales borrow one).
    public var harmonyIntervals: [Int] {
        if intervals.count == 7 { return intervals }
        switch self {
        case .minorPentatonic, .blues, .hirajoshi: return Scale.minor.intervals
        case .majorPentatonic: return Scale.major.intervals
        case .bebopDominant: return Scale.mixolydian.intervals
        case .wholeTone: return Scale.lydian.intervals
        case .diminished: return Scale.harmonicMinor.intervals
        case .inSen: return Scale.phrygian.intervals
        case .egyptian: return Scale.dorian.intervals
        default: return Scale.minor.intervals
        }
    }
}

public let noteNames = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

/// General MIDI drum voices (channel 10).
public enum DrumVoice: Int, Codable, CaseIterable, Identifiable {
    case kick, snare, clap, rim, closedHat, openHat, lowTom, midTom, highTom, crash, ride, shaker
    public var id: Int { rawValue }
    public var gmNote: UInt8 {
        switch self {
        case .kick: return 36
        case .snare: return 38
        case .clap: return 39
        case .rim: return 37
        case .closedHat: return 42
        case .openHat: return 46
        case .lowTom: return 45
        case .midTom: return 47
        case .highTom: return 50
        case .crash: return 49
        case .ride: return 51
        case .shaker: return 70
        }
    }
    public var short: String {
        switch self {
        case .kick: return "Kick"
        case .snare: return "Snare"
        case .clap: return "Clap"
        case .rim: return "Rim"
        case .closedHat: return "Hat"
        case .openHat: return "Open"
        case .lowTom: return "Tom L"
        case .midTom: return "Tom M"
        case .highTom: return "Tom H"
        case .crash: return "Crash"
        case .ride: return "Ride"
        case .shaker: return "Shkr"
        }
    }
}

public struct DrumHit: Codable, Hashable {
    public var step: Int          // absolute 16th step in the pattern
    public var voice: DrumVoice
    public var velocity: UInt8
    public var micro: Double = 0  // fraction of a 16th (trap rolls: 0, 0.33, 0.66 …)
}

/// A pitched note (melody or bass).
public struct MelodyNote: Codable, Hashable {
    public var step: Int          // absolute 16th step
    public var length: Int        // in 16ths
    public var pitch: UInt8
    public var velocity: UInt8
}

public struct Pattern: Codable, Equatable {
    public var bars: Int = 2
    public var drums: [DrumHit] = []
    public var melody: [MelodyNote] = []
    public var bass: [MelodyNote] = []
    /// Chord root (scale degree, 0-based) per bar, shown in the UI.
    public var chordDegrees: [Int] = []
    public var stepsPerBar: Int { 16 }
    public var totalSteps: Int { bars * 16 }
    public init() {}
}

/// Everything the user sets. Shared by the linked parts.
public struct Settings: Codable, Equatable {
    public var style: Style = .hipHop
    public var root: Int = 9            // A
    public var scale: Scale = .minor
    public var bars: Int = 2
    public var complexity: Double = 0.5 // 0…1
    public var density: Double = 0.5    // 0…1
    public var swing: Double = 0.15     // 0…0.6 (applied at playback)
    public var variation: Double = 0.4  // how much bars differ from each other
    public var interplay: Double = 0.5  // 0 = melody locks to the kick, 1 = melody answers in the gaps
    public var octave: Int = 4          // melody base octave (C4 = 60)
    public var bassOctave: Int = 2      // bass base octave (C2 = 36)
    public var drumSeed: UInt64 = 1
    public var melodySeed: UInt64 = 1
    public var bassSeed: UInt64 = 1
    public var lockDrums = false
    public var lockMelody = false
    public var lockBass = false
    public var drumChannel: Int = 10    // 1…16
    public var melodyChannel: Int = 1   // 1…16
    public var bassChannel: Int = 2     // 1…16
    /// Output note for each drum voice (indexed by DrumVoice.rawValue). Starts as General MIDI.
    public var drumMap: [Int] = DrumMap.generalMIDI.notes
    public var drumMapName: String = DrumMap.generalMIDI.name
    // Per-part feel (0…1, 0.5 = as generated).
    public var drumLength: Double = 0.5
    public var drumVelocity: Double = 0.5
    public var melodyLength: Double = 0.5
    public var melodyVelocity: Double = 0.5
    public var bassLength: Double = 0.5
    public var bassVelocity: Double = 0.5

    public init() {}

    /// Adopt the style's own key feel, swing and octaves.
    public mutating func applyStyleDefaults() {
        let p = style.profile
        scale = p.defaultScale
        swing = p.defaultSwing
        octave = p.melodyOctave
        bassOctave = p.bassOctave
    }

    public func length(_ r: Role) -> Double { r == .drums ? drumLength : r == .melody ? melodyLength : bassLength }
    public func velocity(_ r: Role) -> Double { r == .drums ? drumVelocity : r == .melody ? melodyVelocity : bassVelocity }
    public func channel(_ r: Role) -> Int { r == .drums ? drumChannel : r == .melody ? melodyChannel : bassChannel }
    public func locked(_ r: Role) -> Bool { r == .drums ? lockDrums : r == .melody ? lockMelody : lockBass }
    public mutating func setLocked(_ r: Role, _ v: Bool) {
        switch r { case .drums: lockDrums = v; case .melody: lockMelody = v; case .bass: lockBass = v }
    }
    public mutating func setChannel(_ r: Role, _ v: Int) {
        let c = max(1, min(16, v))
        switch r { case .drums: drumChannel = c; case .melody: melodyChannel = c; case .bass: bassChannel = c }
    }
    /// The MIDI note a drum voice plays with the current map.
    public func note(for v: DrumVoice) -> UInt8 {
        let i = v.rawValue
        return UInt8(max(0, min(127, i < drumMap.count ? drumMap[i] : Int(v.gmNote))))
    }
    public mutating func setLength(_ r: Role, _ v: Double) {
        switch r { case .drums: drumLength = v; case .melody: melodyLength = v; case .bass: bassLength = v }
    }
    public mutating func setVelocity(_ r: Role, _ v: Double) {
        switch r { case .drums: drumVelocity = v; case .melody: melodyVelocity = v; case .bass: bassVelocity = v }
    }
}

/// A named drum map: one output note per DrumVoice (in DrumVoice order).
public struct DrumMap: Codable, Equatable, Identifiable {
    public var name: String
    public var notes: [Int]
    public var id: String { name }
    public init(name: String, notes: [Int]) { self.name = name; self.notes = notes }

    public static let generalMIDI = DrumMap(name: "General MIDI", notes: DrumVoice.allCases.map { Int($0.gmNote) })
    /// Pads laid out in a row from C1 (36): kick, snare, clap, rim, hats, toms, cymbals, shaker.
    public static let chromaticC1 = DrumMap(name: "Pads from C1 (36)", notes: Array(36..<48))
    /// Same row starting at C3 (60), common in iOS drum apps and samplers.
    public static let chromaticC3 = DrumMap(name: "Pads from C3 (60)", notes: Array(60..<72))
    public static let builtIn = [generalMIDI, chromaticC1, chromaticC3]
}

/// Logic-style note name (C1 = 36, middle C = C3).
public func drumNoteName(_ n: Int) -> String { noteNames[((n % 12) + 12) % 12] + "\(n / 12 - 2)" }

/// What the linked parts share: settings + the generated pattern + an edit counter.
public struct SharedState: Codable, Equatable {
    public var settings = Settings()
    public var pattern = Pattern()
    public var revision: Int = 0
    public init() {}
}

// MARK: - Forward-compatible decoding

/// Decodes `T` from JSON, filling any keys the data lacks (older saves) from `defaults`.
public func tolerantDecode<T: Codable>(_ type: T.Type, from data: Data, defaults: T) -> T? {
    if let v = try? JSONDecoder().decode(T.self, from: data) { return v }
    guard let base = try? JSONSerialization.jsonObject(with: JSONEncoder().encode(defaults)),
          let saved = try? JSONSerialization.jsonObject(with: data) else { return nil }
    func merge(_ a: Any, _ b: Any) -> Any {
        guard let da = a as? [String: Any], let db = b as? [String: Any] else { return b }
        var out = da
        for (k, v) in db { out[k] = da[k].map { merge($0, v) } ?? v }
        return out
    }
    guard let merged = try? JSONSerialization.data(withJSONObject: merge(base, saved)) else { return nil }
    return try? JSONDecoder().decode(T.self, from: merged)
}
