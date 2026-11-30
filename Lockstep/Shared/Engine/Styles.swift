import Foundation

public enum Style: String, Codable, CaseIterable, Identifiable {
    case hipHop, trap, lofi, drill
    case house, techno, trance, dnb, dubstep, ukGarage, synthwave
    case rock, pop, funk, jazz
    case metal, industrial
    case reggaeton, afrobeats, reggae
    case ambient, cinematic
    public var id: String { rawValue }
    public var title: String {
        switch self {
        case .hipHop: return "Boom Bap"
        case .trap: return "Trap"
        case .lofi: return "Lo-fi"
        case .drill: return "Drill"
        case .house: return "House"
        case .techno: return "Techno"
        case .trance: return "Trance"
        case .dnb: return "Drum & Bass"
        case .dubstep: return "Dubstep"
        case .ukGarage: return "UK Garage"
        case .synthwave: return "Synthwave"
        case .rock: return "Rock"
        case .pop: return "Pop"
        case .funk: return "Funk"
        case .jazz: return "Jazz"
        case .metal: return "Metal"
        case .industrial: return "Industrial"
        case .reggaeton: return "Reggaeton"
        case .afrobeats: return "Afrobeats"
        case .reggae: return "Reggae"
        case .ambient: return "Ambient"
        case .cinematic: return "Cinematic"
        }
    }
    public var family: String {
        switch self {
        case .hipHop, .trap, .lofi, .drill: return "Hip-hop"
        case .house, .techno, .trance, .dnb, .dubstep, .ukGarage, .synthwave: return "Electronic"
        case .rock, .pop, .funk, .jazz: return "Band"
        case .metal, .industrial: return "Heavy"
        case .reggaeton, .afrobeats, .reggae: return "World"
        case .ambient, .cinematic: return "Score"
        }
    }
    public static let families = ["Hip-hop", "Electronic", "Band", "Heavy", "World", "Score"]
    public var profile: StyleProfile { StyleProfile.of(self) }
}

public enum HatMode { case eighths, sixteenths, trapRolls, offbeatOpen, sparse, ride }

/// How the bass moves.
public enum BassMode {
    case root        // root notes on the kicks
    case chug        // metal: tight palm-muted 8ths/16ths, double-kick locked
    case pulse16     // industrial/techno: mechanical 16ths
    case walking     // jazz: quarter-note walk towards the next chord
    case offbeat     // house/trance: off-beat 8ths
    case sub808      // trap/drill: long sub notes on kicks with octave jumps
    case syncopated  // funk/garage/afro/reggae: kick-locked plus syncopated root-fifth fills
    case octaves     // synthwave/disco: 8th notes alternating root/octave
    case sustained   // ambient/cinematic/dnb: long chord roots
}

/// Per-style probability templates over one bar of 16 steps (1 = always, 0 = never).
public struct StyleProfile {
    public var kick: [Double]
    public var snare: [Double]          // backbeat voice
    public var snareVoice: DrumVoice
    public var ghost: Double            // chance of ghost snares on weak 16ths
    public var hats: HatMode
    public var perc: DrumVoice?         // extra colour voice
    public var percChance: Double
    public var defaultScale: Scale
    public var defaultSwing: Double
    public var melodyOctave: Int
    public var progressions: [[Int]]    // scale degrees, one per bar (cycled)
    public var melodyDensity: Double    // base onsets per bar factor
    public var legato: Double           // 0 = staccato, 1 = notes hold to the next onset
    public var leapiness: Double        // how often the melody jumps instead of stepping
    public var tempoHint: Int
    public var bassMode: BassMode = .root
    public var bassDensity: Double = 0.5
    public var bassOctave: Int = 2
    public var doubleKick = false       // metal: 16th double-kick runs
    public var crashOnOne = false

    static func of(_ s: Style) -> StyleProfile {
        var p = base(s)
        switch s {
        case .hipHop: p.bassMode = .root; p.bassDensity = 0.5
        case .trap: p.bassMode = .sub808; p.bassDensity = 0.5; p.bassOctave = 1
        case .lofi: p.bassMode = .root; p.bassDensity = 0.4
        case .drill: p.bassMode = .sub808; p.bassDensity = 0.6; p.bassOctave = 1
        case .house: p.bassMode = .offbeat; p.bassDensity = 0.6
        case .techno: p.bassMode = .pulse16; p.bassDensity = 0.5; p.bassOctave = 1
        case .trance: p.bassMode = .offbeat; p.bassDensity = 0.8
        case .dnb: p.bassMode = .sustained; p.bassDensity = 0.5; p.bassOctave = 1
        case .dubstep: p.bassMode = .syncopated; p.bassDensity = 0.7; p.bassOctave = 1
        case .ukGarage: p.bassMode = .syncopated; p.bassDensity = 0.5
        case .synthwave: p.bassMode = .octaves; p.bassDensity = 0.8
        case .rock: p.bassMode = .root; p.bassDensity = 0.7; p.crashOnOne = true
        case .pop: p.bassMode = .root; p.bassDensity = 0.6
        case .funk: p.bassMode = .syncopated; p.bassDensity = 0.8
        case .jazz: p.bassMode = .walking; p.bassDensity = 0.5
        case .metal: p.bassMode = .chug; p.bassDensity = 0.8; p.bassOctave = 1; p.doubleKick = true; p.crashOnOne = true
        case .industrial: p.bassMode = .pulse16; p.bassDensity = 0.7; p.bassOctave = 1
        case .reggaeton: p.bassMode = .root; p.bassDensity = 0.6
        case .afrobeats: p.bassMode = .syncopated; p.bassDensity = 0.5
        case .reggae: p.bassMode = .syncopated; p.bassDensity = 0.45
        case .ambient: p.bassMode = .sustained; p.bassDensity = 0.3
        case .cinematic: p.bassMode = .sustained; p.bassDensity = 0.4; p.bassOctave = 1; p.crashOnOne = true
        }
        return p
    }

    private static func base(_ s: Style) -> StyleProfile {
        func t(_ a: [Double]) -> [Double] { a }
        let backbeat = t([0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0])
        let fourFloor = t([1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0])
        switch s {
        case .hipHop:
            return StyleProfile(
                kick: t([1, 0, 0.15, 0.1, 0, 0, 0.2, 0.1, 0.05, 0.55, 0.6, 0, 0, 0.15, 0.25, 0.1]),
                snare: backbeat, snareVoice: .snare, ghost: 0.12, hats: .eighths, perc: .rim, percChance: 0.15,
                defaultScale: .minor, defaultSwing: 0.22, melodyOctave: 4,
                progressions: [[0, 5, 3, 4], [0, 3, 5, 4], [0, 6, 5, 6], [0, 0, 3, 4]],
                melodyDensity: 0.45, legato: 0.6, leapiness: 0.3, tempoHint: 90)
        case .trap:
            return StyleProfile(
                kick: t([1, 0, 0, 0.2, 0, 0, 0.35, 0.15, 0, 0.25, 0.5, 0.2, 0, 0, 0.35, 0.2]),
                snare: t([0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0]),
                snareVoice: .clap, ghost: 0.04, hats: .trapRolls, perc: .openHat, percChance: 0.1,
                defaultScale: .harmonicMinor, defaultSwing: 0.0, melodyOctave: 5,
                progressions: [[0, 0, 5, 4], [0, 5, 6, 4], [0, 3, 0, 4]],
                melodyDensity: 0.5, legato: 0.35, leapiness: 0.25, tempoHint: 140)
        case .lofi:
            return StyleProfile(
                kick: t([1, 0, 0, 0.1, 0, 0, 0, 0.3, 0.2, 0.3, 0.5, 0, 0, 0, 0.15, 0]),
                snare: backbeat, snareVoice: .rim, ghost: 0.18, hats: .eighths, perc: .shaker, percChance: 0.25,
                defaultScale: .dorian, defaultSwing: 0.3, melodyOctave: 4,
                progressions: [[1, 4, 0, 0], [3, 2, 1, 4], [0, 5, 1, 4]],
                melodyDensity: 0.35, legato: 0.8, leapiness: 0.35, tempoHint: 80)
        case .drill:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0.4, 0, 0, 0.6, 0, 0, 0.35, 0, 0.2]),
                snare: t([0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0]),
                snareVoice: .snare, ghost: 0.15, hats: .trapRolls, perc: .rim, percChance: 0.2,
                defaultScale: .harmonicMinor, defaultSwing: 0.0, melodyOctave: 5,
                progressions: [[0, 5, 0, 4], [0, 1, 0, 6], [0, 5, 3, 4]],
                melodyDensity: 0.45, legato: 0.45, leapiness: 0.35, tempoHint: 142)
        case .house:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0.05]),
                snare: backbeat, snareVoice: .clap, ghost: 0.0, hats: .offbeatOpen, perc: .shaker, percChance: 0.4,
                defaultScale: .minor, defaultSwing: 0.1, melodyOctave: 4,
                progressions: [[0, 5, 2, 6], [0, 3, 4, 0], [0, 6, 5, 6]],
                melodyDensity: 0.55, legato: 0.3, leapiness: 0.4, tempoHint: 124)
        case .techno:
            return StyleProfile(
                kick: fourFloor,
                snare: t([0, 0, 0, 0, 0.3, 0, 0, 0, 0, 0, 0, 0, 0.6, 0, 0, 0]),
                snareVoice: .clap, ghost: 0.0, hats: .sixteenths, perc: .rim, percChance: 0.3,
                defaultScale: .phrygian, defaultSwing: 0.0, melodyOctave: 3,
                progressions: [[0, 0, 0, 0], [0, 0, 1, 0], [0, 6, 0, 6]],
                melodyDensity: 0.6, legato: 0.15, leapiness: 0.5, tempoHint: 130)
        case .trance:
            return StyleProfile(
                kick: fourFloor, snare: backbeat, snareVoice: .clap, ghost: 0.0, hats: .offbeatOpen,
                perc: .ride, percChance: 0.2, defaultScale: .minor, defaultSwing: 0.0, melodyOctave: 5,
                progressions: [[0, 5, 2, 6], [5, 3, 0, 6], [0, 3, 5, 4]],
                melodyDensity: 0.75, legato: 0.35, leapiness: 0.45, tempoHint: 138)
        case .dnb:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.15]),
                snare: backbeat, snareVoice: .snare, ghost: 0.25, hats: .sixteenths, perc: .ride, percChance: 0.2,
                defaultScale: .minor, defaultSwing: 0.0, melodyOctave: 5,
                progressions: [[0, 5, 3, 4], [0, 6, 5, 6], [0, 3, 0, 5]],
                melodyDensity: 0.4, legato: 0.7, leapiness: 0.35, tempoHint: 174)
        case .dubstep:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.35, 0, 0, 0, 0.25, 0]),
                snare: t([0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0]),
                snareVoice: .snare, ghost: 0.05, hats: .eighths, perc: .clap, percChance: 0.1,
                defaultScale: .phrygian, defaultSwing: 0.0, melodyOctave: 4,
                progressions: [[0, 0, 5, 6], [0, 1, 0, 6], [0, 0, 3, 4]],
                melodyDensity: 0.4, legato: 0.4, leapiness: 0.4, tempoHint: 140)
        case .ukGarage:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0.3, 0, 0, 1, 0, 0, 0, 0, 0]),
                snare: backbeat, snareVoice: .clap, ghost: 0.15, hats: .sixteenths, perc: .rim, percChance: 0.35,
                defaultScale: .minor, defaultSwing: 0.35, melodyOctave: 4,
                progressions: [[0, 3, 5, 4], [5, 3, 0, 6], [1, 4, 0, 5]],
                melodyDensity: 0.5, legato: 0.4, leapiness: 0.35, tempoHint: 132)
        case .synthwave:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0.2, 0, 0, 0, 0, 0]),
                snare: backbeat, snareVoice: .snare, ghost: 0.0, hats: .eighths, perc: .clap, percChance: 0.0,
                defaultScale: .minor, defaultSwing: 0.0, melodyOctave: 4,
                progressions: [[0, 5, 2, 6], [0, 3, 5, 6], [5, 3, 0, 4]],
                melodyDensity: 0.45, legato: 0.75, leapiness: 0.3, tempoHint: 100)
        case .rock:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0.3, 1, 0, 0.4, 0, 0, 0, 0.1, 0]),
                snare: backbeat, snareVoice: .snare, ghost: 0.05, hats: .eighths, perc: nil, percChance: 0.0,
                defaultScale: .mixolydian, defaultSwing: 0.0, melodyOctave: 4,
                progressions: [[0, 6, 3, 0], [0, 4, 5, 3], [0, 3, 4, 4]],
                melodyDensity: 0.5, legato: 0.5, leapiness: 0.3, tempoHint: 120)
        case .pop:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0.2, 0, 1, 0, 0.35, 0, 0, 0, 0.1, 0]),
                snare: backbeat, snareVoice: .clap, ghost: 0.03, hats: .eighths, perc: .shaker, percChance: 0.3,
                defaultScale: .major, defaultSwing: 0.0, melodyOctave: 4,
                progressions: [[0, 4, 5, 3], [5, 3, 0, 4], [0, 5, 3, 4], [3, 4, 0, 0]],
                melodyDensity: 0.5, legato: 0.6, leapiness: 0.3, tempoHint: 110)
        case .funk:
            return StyleProfile(
                kick: t([1, 0, 0.3, 0.2, 0, 0, 0.4, 0.3, 0, 0.4, 0.5, 0, 0, 0.3, 0.2, 0]),
                snare: backbeat, snareVoice: .snare, ghost: 0.3, hats: .sixteenths, perc: .openHat, percChance: 0.15,
                defaultScale: .dorian, defaultSwing: 0.12, melodyOctave: 3,
                progressions: [[0, 0, 3, 3], [0, 3, 0, 4], [0, 0, 0, 6]],
                melodyDensity: 0.7, legato: 0.2, leapiness: 0.45, tempoHint: 104)
        case .jazz:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.2, 0, 0, 0, 0, 0]),
                snare: t([0, 0, 0, 0, 0, 0, 0.3, 0, 0, 0, 0, 0, 0.35, 0, 0, 0.25]),
                snareVoice: .snare, ghost: 0.25, hats: .ride, perc: .closedHat, percChance: 0.15,
                defaultScale: .dorian, defaultSwing: 0.45, melodyOctave: 4,
                progressions: [[1, 4, 0, 0], [1, 4, 0, 5], [5, 1, 4, 0]],
                melodyDensity: 0.55, legato: 0.6, leapiness: 0.5, tempoHint: 130)
        case .metal:
            return StyleProfile(
                kick: t([1, 0, 1, 0, 0, 0, 1, 0, 1, 0, 1, 0, 0, 0, 1, 0]),
                snare: backbeat, snareVoice: .snare, ghost: 0.0, hats: .ride, perc: .crash, percChance: 0.0,
                defaultScale: .phrygian, defaultSwing: 0.0, melodyOctave: 4,
                progressions: [[0, 0, 1, 0], [0, 5, 6, 0], [0, 1, 0, 6], [0, 0, 5, 4]],
                melodyDensity: 0.55, legato: 0.45, leapiness: 0.3, tempoHint: 160)
        case .industrial:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 1, 0, 0, 0.5, 1, 0, 0, 0, 1, 0, 0.3, 0]),
                snare: backbeat, snareVoice: .clap, ghost: 0.0, hats: .sixteenths, perc: .rim, percChance: 0.45,
                defaultScale: .phrygian, defaultSwing: 0.0, melodyOctave: 3,
                progressions: [[0, 0, 0, 1], [0, 6, 0, 5], [0, 0, 1, 1]],
                melodyDensity: 0.55, legato: 0.2, leapiness: 0.4, tempoHint: 125)
        case .reggaeton:
            return StyleProfile(
                kick: fourFloor,
                snare: t([0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1, 0]),
                snareVoice: .snare, ghost: 0.0, hats: .eighths, perc: .rim, percChance: 0.2,
                defaultScale: .minor, defaultSwing: 0.0, melodyOctave: 4,
                progressions: [[0, 5, 2, 6], [0, 3, 6, 5], [5, 6, 0, 0]],
                melodyDensity: 0.5, legato: 0.5, leapiness: 0.3, tempoHint: 95)
        case .afrobeats:
            return StyleProfile(
                kick: t([1, 0, 0, 0.3, 0, 0, 0.5, 0, 1, 0, 0, 0.3, 0, 0, 0.4, 0]),
                snare: t([0, 0, 0, 0.6, 0, 0, 0.7, 0, 0, 0, 0, 0.6, 1, 0, 0, 0]),
                snareVoice: .rim, ghost: 0.1, hats: .sixteenths, perc: .shaker, percChance: 0.5,
                defaultScale: .major, defaultSwing: 0.15, melodyOctave: 4,
                progressions: [[0, 3, 4, 3], [5, 3, 0, 4], [0, 4, 5, 3]],
                melodyDensity: 0.55, legato: 0.45, leapiness: 0.3, tempoHint: 105)
        case .reggae:
            return StyleProfile(
                kick: t([0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0]),
                snare: t([0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0]),
                snareVoice: .rim, ghost: 0.12, hats: .eighths, perc: .openHat, percChance: 0.1,
                defaultScale: .major, defaultSwing: 0.2, melodyOctave: 4,
                progressions: [[0, 3, 0, 4], [0, 5, 3, 4], [5, 3, 0, 4]],
                melodyDensity: 0.4, legato: 0.5, leapiness: 0.3, tempoHint: 75)
        case .ambient:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0, 0, 0.2, 0, 0, 0, 0, 0, 0, 0]),
                snare: t([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.6, 0, 0, 0]),
                snareVoice: .rim, ghost: 0.0, hats: .sparse, perc: .shaker, percChance: 0.2,
                defaultScale: .majorPentatonic, defaultSwing: 0.0, melodyOctave: 5,
                progressions: [[0, 3, 5, 3], [0, 4, 3, 0], [5, 3, 0, 4]],
                melodyDensity: 0.2, legato: 1.0, leapiness: 0.45, tempoHint: 75)
        case .cinematic:
            return StyleProfile(
                kick: t([1, 0, 0, 0, 0, 0, 0.3, 0, 0.5, 0, 0.6, 0, 0, 0, 0.3, 0]),
                snare: t([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0]),
                snareVoice: .snare, ghost: 0.0, hats: .ride, perc: .lowTom, percChance: 0.35,
                defaultScale: .harmonicMinor, defaultSwing: 0.0, melodyOctave: 4,
                progressions: [[0, 5, 3, 4], [0, 6, 5, 4], [0, 3, 5, 4]],
                melodyDensity: 0.3, legato: 0.9, leapiness: 0.35, tempoHint: 96)
        }
    }
}
